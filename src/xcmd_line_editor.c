#include "xcmd_line_editor.h"
#include "xcmd_term.h"
#include <string.h>

/*============================================================================
 * Output helpers
 *============================================================================*/

static void le_putc(xcmd_line_editor_t *le, uint8_t c) {
    if (le->io) {
        xcmd_io_putc(le->io, c);
    } else if (le->term && le->term->io) {
        xcmd_io_putc(le->term->io, c);
    }
}

static void le_write(xcmd_line_editor_t *le, const char *str) {
    if (le->io) {
        xcmd_io_puts(le->io, str);
    } else if (le->term && le->term->io) {
        xcmd_io_puts(le->term->io, str);
    }
}

static void le_write_bytes(xcmd_line_editor_t *le, const char *buf, size_t len) {
    if (le->io) {
        xcmd_io_write(le->io, buf, len);
    } else if (le->term && le->term->io) {
        xcmd_io_write(le->term->io, buf, len);
    }
}

static uint16_t le_width_range(const char *buf, uint16_t start, uint16_t end) {
#if XCMD_ENABLE_UTF8
    uint16_t width = 0;
    uint16_t i = start;

    while (i < end) {
        uint32_t cp;
        int n = xcmd_utf8_decode(buf + i, &cp);
        if (n > 0 && i + n <= end) {
            width += (uint16_t)xcmd_utf8_width(cp);
            i += (uint16_t)n;
        } else {
            width++;
            i++;
        }
    }
    return width;
#else
    (void)buf;
    return end - start;
#endif
}

static uint16_t le_prev_boundary(xcmd_line_editor_t *le, uint16_t pos) {
#if XCMD_ENABLE_UTF8
    return (uint16_t)xcmd_utf8_prev(le->buffer, pos);
#else
    (void)le;
    return pos > 0 ? pos - 1 : 0;
#endif
}

static uint16_t le_next_boundary(xcmd_line_editor_t *le, uint16_t pos) {
#if XCMD_ENABLE_UTF8
    return (uint16_t)xcmd_utf8_next(le->buffer, le->length, pos);
#else
    return pos < le->length ? pos + 1 : le->length;
#endif
}

static uint32_t le_cp_at(xcmd_line_editor_t *le, uint16_t pos, uint16_t *len) {
    uint32_t cp = 0;
    int n = 0;

#if XCMD_ENABLE_UTF8
    n = xcmd_utf8_decode(le->buffer + pos, &cp);
    if (n <= 0) {
        cp = (uint8_t)le->buffer[pos];
        n = 1;
    }
#else
    cp = (uint8_t)le->buffer[pos];
    n = 1;
#endif
    if (len) *len = (uint16_t)n;
    return cp;
}

static int le_is_word_cp(uint32_t cp) {
    if ((cp >= '0' && cp <= '9') ||
        (cp >= 'A' && cp <= 'Z') ||
        (cp >= 'a' && cp <= 'z')) {
        return 1;
    }
#if XCMD_ENABLE_UTF8
    if (cp >= 0x80) return 1;
#endif
    return 0;
}

void xcmd_le_refresh(xcmd_line_editor_t *le) {
    if (!le || !le->term) return;

    if (le->term->ops && le->term->ops->clear_line) {
        le->term->ops->clear_line(le->term);
    } else {
        /* Dumb terminal: overwrite only what was drawn last time. */
        le_putc(le, '\r');
        for (uint16_t i = 0; i < le->last_render_width; i++) {
            le_putc(le, ' ');
        }
        if (le->last_render_width > 0) {
            le_putc(le, '\r');
        }
    }

    if (le->prompt) {
        le_write(le, le->prompt);
    }

    if (le->length > 0) {
        le_write(le, le->buffer);
    }

    {
        uint16_t width = le_width_range(le->buffer, le->cursor, le->length);
        for (uint16_t i = 0; i < width; i++) {
            le_putc(le, '\b');
        }
    }

    le->last_render_width =
        (uint16_t)(le->prompt_width +
                   le_width_range(le->buffer, 0, le->length));
    le->prompt_drawn = 1;
}

int xcmd_le_init(xcmd_line_editor_t *le, xcmd_term_t *term) {
    if (!le || !term) return -1;

    memset(le, 0, sizeof(xcmd_line_editor_t));
    le->term = term;
    xcmd_key_decoder_init(&le->decoder);

    return 0;
}

void xcmd_le_set_complete_cb(xcmd_line_editor_t *le, xcmd_le_complete_cb cb) {
    if (le) {
        le->complete_cb = cb;
    }
}

void xcmd_le_set_prompt(xcmd_line_editor_t *le, const char *prompt) {
    if (!le) return;
    le->prompt = prompt;
    le->prompt_len = prompt ? (uint16_t)strlen(prompt) : 0;
#if XCMD_ENABLE_UTF8
    le->prompt_width = prompt ? (uint16_t)xcmd_utf8_str_width(prompt, le->prompt_len) : 0;
#else
    le->prompt_width = le->prompt_len;
#endif
    le->prompt_drawn = 0;
}

const char* xcmd_le_get_line(xcmd_line_editor_t *le) {
    return le ? le->buffer : NULL;
}

uint16_t xcmd_le_get_cursor(xcmd_line_editor_t *le) {
    return le ? le->cursor : 0;
}

uint16_t xcmd_le_get_length(xcmd_line_editor_t *le) {
    return le ? le->length : 0;
}

/*============================================================================
 * Completion
 *============================================================================*/

static int le_get_word_at_cursor(xcmd_line_editor_t *le, uint16_t *word_start, uint16_t *word_end) {
    if (!le || !word_start || !word_end) return -1;

    uint16_t cursor = le->cursor;

    *word_end = cursor;
    while (*word_end < le->length && le->buffer[*word_end] != ' ') {
        (*word_end)++;
    }

    *word_start = cursor;
    if (*word_start > 0 && le->buffer[*word_start - 1] == ' ') {
        return -1;
    }

    while (*word_start > 0 && le->buffer[*word_start - 1] != ' ') {
        (*word_start)--;
    }

    if (*word_start == *word_end) {
        return -1;
    }

    return 0;
}

static void le_delete_range(xcmd_line_editor_t *le, uint16_t start, uint16_t end) {
    uint16_t len = le->length;
    uint16_t count;

    if (!le || start >= end || end > len) return;

    count = end - start;
    for (uint16_t i = end; i < len; i++) {
        le->buffer[start + (i - end)] = le->buffer[i];
    }
    le->buffer[start + (len - end)] = '\0';
    le->length = start + (len - end);

    if (le->cursor > end) {
        le->cursor -= count;
    } else if (le->cursor > start) {
        le->cursor = start;
    }
}

static void le_insert_cp(xcmd_line_editor_t *le, uint32_t cp) {
    char tmp[4];
    int n;
    uint16_t width;

    if (!le) return;

    n = xcmd_utf8_encode(cp, tmp, sizeof(tmp));
    if (n <= 0 || le->length + (uint16_t)n > XCMD_LE_LINE_MAX_LEN) {
        return;
    }

    width = (uint16_t)xcmd_utf8_width(cp);

    if (le->cursor == le->length) {
        memcpy(&le->buffer[le->cursor], tmp, (size_t)n);
        le->length += (uint16_t)n;
        le->cursor = le->length;
        le->buffer[le->length] = '\0';
        le_write_bytes(le, tmp, (size_t)n);
    } else {
        memmove(&le->buffer[le->cursor + n],
                &le->buffer[le->cursor],
                le->length - le->cursor);
        memcpy(&le->buffer[le->cursor], tmp, (size_t)n);
        le->length += (uint16_t)n;
        le->cursor += (uint16_t)n;
        le->buffer[le->length] = '\0';

        if (le->term && le->term->ops && le->term->ops->insert_chars && width > 0) {
            le->term->ops->insert_chars(le->term, width);
            le_write_bytes(le, tmp, (size_t)n);
        } else {
            xcmd_le_refresh(le);
        }
    }
}

static void le_insert_str(xcmd_line_editor_t *le, const char *s) {
    if (!s) return;

    while (*s) {
#if XCMD_ENABLE_UTF8
        uint32_t cp;
        int n = xcmd_utf8_decode(s, &cp);
        if (n > 0) {
            le_insert_cp(le, cp);
            s += n;
        } else {
            le_insert_cp(le, (uint8_t)*s);
            s++;
        }
#else
        le_insert_cp(le, (uint8_t)*s);
        s++;
#endif
    }
}

static void le_complete(xcmd_line_editor_t *le) {
    uint16_t word_start, word_end;
    int has_word;
    uint16_t complete_from;
    char word[XCMD_LE_LINE_MAX_LEN + 1] = {0};
    char common[XCMD_LE_LINE_MAX_LEN + 1];
    int word_id = 0;
    int n;

    if (!le || !le->complete_cb) return;

    le->completion.count = 0;
    le->completion.current = 0;

    has_word = (le_get_word_at_cursor(le, &word_start, &word_end) == 0);
    complete_from = has_word ? word_start : le->cursor;

    if (has_word && word_end > word_start) {
        size_t len = word_end - word_start;
        if (len >= sizeof(word)) len = sizeof(word) - 1;
        memcpy(word, le->buffer + word_start, len);
    }

    for (uint16_t i = 0; i < complete_from; i++) {
        if (le->buffer[i] != ' ' && (i == 0 || le->buffer[i - 1] == ' ')) {
            word_id++;
        }
    }

    n = le->complete_cb(le, word, word_id,
                        le->completion.candidates,
                        XCMD_LE_COMPLETION_MAX_NUM);
    if (n <= 0) return;

    le->completion.count = (uint16_t)n;

    if (n == 1) {
        const char *match = le->completion.candidates[0];
        size_t match_len = strlen(match);

        if (has_word) {
            le_delete_range(le, word_start, word_end);
            xcmd_le_refresh(le);
        }
        le_insert_str(le, match);
        /* Shell-friendly: a unique non-directory match gets a trailing space. */
        if (match_len > 0 && match[match_len - 1] != '/' &&
            le->cursor == le->length &&
            le->length < XCMD_LE_LINE_MAX_LEN) {
            le_insert_cp(le, ' ');
        }
        xcmd_le_refresh(le);
        return;
    }

    /* Multiple matches: extend to their longest common prefix first; list
     * only when Tab cannot make further progress (bash-like behavior). */
    {
        size_t lcp_len = strlen(le->completion.candidates[0]);
        size_t word_len = has_word ? strlen(word) : 0;

        for (int i = 1; i < n; i++) {
            const char *cand = le->completion.candidates[i];
            size_t j = 0;
            while (j < lcp_len && cand[j] != '\0' &&
                   cand[j] == le->completion.candidates[0][j]) {
                j++;
            }
            lcp_len = j;
        }
        if (lcp_len > XCMD_LE_LINE_MAX_LEN) {
            lcp_len = XCMD_LE_LINE_MAX_LEN;
        }
#if XCMD_ENABLE_UTF8
        /* Do not split a multi-byte UTF-8 sequence. */
        while (lcp_len > 0 &&
               ((unsigned char)le->completion.candidates[0][lcp_len] &
                0xC0) == 0x80) {
            lcp_len--;
        }
#endif
        if (lcp_len > word_len) {
            memcpy(common, le->completion.candidates[0], lcp_len);
            common[lcp_len] = '\0';
            if (has_word) {
                le_delete_range(le, word_start, word_end);
                xcmd_le_refresh(le);
            }
            le_insert_str(le, common);
            xcmd_le_refresh(le);
            return;
        }
    }

    le_write(le, "\r\n");
    for (int i = 0; i < n; i++) {
        le_write(le, le->completion.candidates[i]);
        le_write(le, "  ");
    }
    le_write(le, "\r\n");
    xcmd_le_refresh(le);
}

/*============================================================================
 * Editing
 *============================================================================*/

void xcmd_le_insert_char(xcmd_line_editor_t *le, char c) {
    le_insert_cp(le, (uint8_t)c);
}

void xcmd_le_delete_char(xcmd_line_editor_t *le) {
    uint16_t prev;
    uint16_t width;

    if (!le || le->cursor == 0) return;

    prev = le_prev_boundary(le, le->cursor);
    width = le_width_range(le->buffer, prev, le->cursor);

    memmove(&le->buffer[prev],
            &le->buffer[le->cursor],
            le->length - le->cursor + 1);
    le->length -= (le->cursor - prev);
    le->cursor = prev;

    if (width > 0 && le->term && le->term->ops &&
        le->term->ops->cursor_left && le->term->ops->delete_chars) {
        le->term->ops->cursor_left(le->term, width);
        le->term->ops->delete_chars(le->term, width);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_delete_char_forward(xcmd_line_editor_t *le) {
    uint16_t next;
    uint16_t width;

    if (!le || le->cursor >= le->length) return;

    next = le_next_boundary(le, le->cursor);
    width = le_width_range(le->buffer, le->cursor, next);

    memmove(&le->buffer[le->cursor],
            &le->buffer[next],
            le->length - next + 1);
    le->length -= (next - le->cursor);

    if (width > 0 && le->term && le->term->ops && le->term->ops->delete_chars) {
        le->term->ops->delete_chars(le->term, width);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_cursor_left(xcmd_line_editor_t *le) {
    uint16_t prev;
    uint16_t width;

    if (!le || le->cursor == 0) return;

    prev = le_prev_boundary(le, le->cursor);
    width = le_width_range(le->buffer, prev, le->cursor);
    le->cursor = prev;

    if (width > 0 && le->term && le->term->ops && le->term->ops->cursor_left) {
        le->term->ops->cursor_left(le->term, width);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_cursor_right(xcmd_line_editor_t *le) {
    uint16_t next;
    uint16_t width;

    if (!le || le->cursor >= le->length) return;

    next = le_next_boundary(le, le->cursor);
    width = le_width_range(le->buffer, le->cursor, next);
    le->cursor = next;

    if (width > 0 && le->term && le->term->ops && le->term->ops->cursor_right) {
        le->term->ops->cursor_right(le->term, width);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_cursor_home(xcmd_line_editor_t *le) {
    uint16_t width;

    if (!le || le->cursor == 0) return;

    width = le_width_range(le->buffer, 0, le->cursor);
    le->cursor = 0;

    if (width > 0 && le->term && le->term->ops && le->term->ops->cursor_left) {
        le->term->ops->cursor_left(le->term, width);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_cursor_end(xcmd_line_editor_t *le) {
    uint16_t width;

    if (!le || le->cursor >= le->length) return;

    width = le_width_range(le->buffer, le->cursor, le->length);
    le->cursor = le->length;

    if (width > 0 && le->term && le->term->ops && le->term->ops->cursor_right) {
        le->term->ops->cursor_right(le->term, width);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_word_left(xcmd_line_editor_t *le) {
    uint16_t pos;
    uint16_t len;
    uint32_t cp;

    if (!le || le->cursor == 0) return;

    pos = le->cursor;
    while (pos > 0) {
        pos = le_prev_boundary(le, pos);
        cp = le_cp_at(le, pos, &len);
        if (!le_is_word_cp(cp)) continue;
        break;
    }
    while (pos > 0) {
        uint16_t prev = le_prev_boundary(le, pos);
        cp = le_cp_at(le, prev, &len);
        if (le_is_word_cp(cp)) {
            pos = prev;
        } else {
            break;
        }
    }

    le->cursor = pos;
    if (le->term && le->term->ops && le->term->ops->cursor_set) {
        le->term->ops->cursor_set(le->term,
            (uint16_t)(le->prompt_width + le_width_range(le->buffer, 0, pos)));
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_word_right(xcmd_line_editor_t *le) {
    uint16_t pos;
    uint16_t len;
    uint32_t cp;

    if (!le || le->cursor >= le->length) return;

    pos = le->cursor;
    while (pos < le->length) {
        cp = le_cp_at(le, pos, &len);
        if (le_is_word_cp(cp)) break;
        pos = le_next_boundary(le, pos);
    }
    while (pos < le->length) {
        cp = le_cp_at(le, pos, &len);
        if (!le_is_word_cp(cp)) break;
        pos = le_next_boundary(le, pos);
    }

    le->cursor = pos;
    if (le->term && le->term->ops && le->term->ops->cursor_set) {
        le->term->ops->cursor_set(le->term,
            (uint16_t)(le->prompt_width + le_width_range(le->buffer, 0, pos)));
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_delete_to_start(xcmd_line_editor_t *le) {
    uint16_t n;

    if (!le || le->cursor == 0) return;

    n = le->cursor;
    memmove(le->buffer, &le->buffer[le->cursor], le->length - le->cursor + 1);
    le->length -= n;
    le->cursor = 0;

    xcmd_le_refresh(le);
}

void xcmd_le_delete_to_end(xcmd_line_editor_t *le) {
    uint16_t width;

    if (!le || le->cursor >= le->length) return;

    width = le_width_range(le->buffer, le->cursor, le->length);
    le->length = le->cursor;
    le->buffer[le->length] = '\0';

    if (width > 0 && le->term && le->term->ops && le->term->ops->clear_to_eol) {
        le->term->ops->clear_to_eol(le->term);
    } else {
        xcmd_le_refresh(le);
    }
}

void xcmd_le_delete_word(xcmd_line_editor_t *le) {
    uint16_t pos;
    uint16_t len;
    uint32_t cp;

    if (!le || le->cursor == 0) return;

    pos = le->cursor;
    while (pos > 0) {
        uint16_t prev = le_prev_boundary(le, pos);
        cp = le_cp_at(le, prev, &len);
        if (le_is_word_cp(cp)) break;
        pos = prev;
    }
    while (pos > 0) {
        uint16_t prev = le_prev_boundary(le, pos);
        cp = le_cp_at(le, prev, &len);
        if (!le_is_word_cp(cp)) break;
        pos = prev;
    }

    if (pos < le->cursor) {
        le_delete_range(le, pos, le->cursor);
        xcmd_le_refresh(le);
    }
}

void xcmd_le_clear_line(xcmd_line_editor_t *le) {
    if (!le) return;

    le->length = 0;
    le->cursor = 0;
    le->buffer[0] = '\0';
    le->submitted = 0;
    xcmd_le_refresh(le);
}

void xcmd_le_reset_line(xcmd_line_editor_t *le) {
    if (!le) return;

#if XCMD_LE_HISTORY_MAX_NUM > 0
    le->history.current = NULL;
#endif
    xcmd_key_decoder_init(&le->decoder);
    xcmd_le_clear_line(le);
}

void xcmd_le_set_line(xcmd_line_editor_t *le, const char *str) {
    if (!le || !str) return;

    strncpy(le->buffer, str, XCMD_LE_LINE_MAX_LEN);
    le->buffer[XCMD_LE_LINE_MAX_LEN] = '\0';
    le->length = (uint16_t)strlen(le->buffer);
    le->cursor = le->length;
    le->submitted = 0;

    xcmd_le_refresh(le);
}

const char* xcmd_le_get_submitted_line(xcmd_line_editor_t *le) {
    if (!le || le->length == 0) return NULL;
    return le->buffer;
}

int xcmd_le_is_submitted(xcmd_line_editor_t *le) {
    return le ? le->submitted : 0;
}

/*============================================================================
 * Key event handling
 *============================================================================*/

#if XCMD_LE_HISTORY_MAX_NUM > 0
static int le_history_prefix_search(xcmd_line_editor_t *le, const char *prefix) {
    xcmd_le_history_t *h = &le->history;
    size_t plen = strlen(prefix);
    int i;

    if (plen == 0 || h->count == 0) return 0;
    for (i = (int)h->count - 1; i >= 0; i--) {
        if (strncmp(h->pool[i].line, prefix, plen) == 0) {
            h->current = &h->pool[i];
            xcmd_le_set_line(le, h->pool[i].line);
            return 1;
        }
    }
    return 0;
}
#endif

static int le_action_history_prev(xcmd_line_editor_t *le) {
#if XCMD_LE_HISTORY_MAX_NUM > 0
    const char *line;

    if (le->length > 0 && le->history.current == NULL &&
        le_history_prefix_search(le, le->buffer)) {
        return 0;
    }
    line = xcmd_le_history_prev(le);
    if (line) {
        xcmd_le_set_line(le, line);
    }
#else
    (void)le;
#endif
    return 0;
}

static int le_action_history_next(xcmd_line_editor_t *le) {
#if XCMD_LE_HISTORY_MAX_NUM > 0
    const char *line = xcmd_le_history_next(le);
    if (line) {
        xcmd_le_set_line(le, line);
    } else {
        xcmd_le_clear_line(le);
    }
#else
    (void)le;
#endif
    return 0;
}

int xcmd_le_feed(xcmd_line_editor_t *le, const xcmd_key_event_t *evt) {
    xcmd_edit_action_t action;

    if (!le || !evt) return -1;

    action = xcmd_keymap_lookup(evt);
    switch (action) {
    case XCMD_ACT_INSERT:
        if (evt->code == XCMD_KEY_CHAR) {
            le_insert_cp(le, evt->ch);
        }
        break;
    case XCMD_ACT_DELETE_PREV:
        xcmd_le_delete_char(le);
        break;
    case XCMD_ACT_DELETE_NEXT:
        xcmd_le_delete_char_forward(le);
        break;
    case XCMD_ACT_LEFT:
        xcmd_le_cursor_left(le);
        break;
    case XCMD_ACT_RIGHT:
        xcmd_le_cursor_right(le);
        break;
    case XCMD_ACT_WORD_LEFT:
        xcmd_le_word_left(le);
        break;
    case XCMD_ACT_WORD_RIGHT:
        xcmd_le_word_right(le);
        break;
    case XCMD_ACT_HOME:
        xcmd_le_cursor_home(le);
        break;
    case XCMD_ACT_END:
        xcmd_le_cursor_end(le);
        break;
    case XCMD_ACT_DELETE_TO_START:
        xcmd_le_delete_to_start(le);
        break;
    case XCMD_ACT_DELETE_TO_END:
        xcmd_le_delete_to_end(le);
        break;
    case XCMD_ACT_DELETE_WORD:
        xcmd_le_delete_word(le);
        break;
    case XCMD_ACT_HISTORY_PREV:
        le_action_history_prev(le);
        break;
    case XCMD_ACT_HISTORY_NEXT:
        le_action_history_next(le);
        break;
    case XCMD_ACT_COMPLETE:
        le_complete(le);
        break;
    case XCMD_ACT_SUBMIT:
        if (le->length > 0) {
#if XCMD_LE_HISTORY_MAX_NUM > 0
            xcmd_le_history_append(le, le->buffer);
#endif
            le_putc(le, '\r');
            le_putc(le, '\n');
            le->submitted = 1;
        } else {
            le_putc(le, '\r');
            le_putc(le, '\n');
            xcmd_le_refresh(le);
        }
        break;
    case XCMD_ACT_CANCEL:
        xcmd_le_key_ctrl_c(le, NULL);
        break;
    case XCMD_ACT_REDRAW:
        xcmd_le_refresh(le);
        break;
    default:
        break;
    }

    return 0;
}

const char* xcmd_le_readline(xcmd_line_editor_t *le, xcmd_io_t *in, xcmd_io_t *out, const char *prompt) {
    uint8_t byte;
    xcmd_key_event_t evt;

    if (!le) return NULL;

    le->io = out;
    if (le->prompt != prompt) {
        xcmd_le_set_prompt(le, prompt);
    }
    xcmd_term_set_io(le->term, out);

    if (!le->prompt_drawn) {
        xcmd_le_refresh(le);
    }

    if (xcmd_io_read(in, &byte, 1) <= 0) {
        return NULL;
    }

    if (xcmd_key_decode(&le->decoder, byte, &evt) > 0) {
        xcmd_le_feed(le, &evt);
        if (le->submitted) {
            le->submitted = 0;
            return le->buffer;
        }
    }

    return NULL;
}

/*============================================================================
 * History
 *============================================================================*/

#if XCMD_LE_HISTORY_MAX_NUM > 0
void xcmd_le_history_append(xcmd_line_editor_t *le, const char *line) {
    if (!le || !line || line[0] == '\0') return;

    xcmd_le_history_t *h = &le->history;

    if (h->count > 0 &&
        strncmp(h->pool[h->count - 1].line, line, XCMD_LE_LINE_MAX_LEN) == 0) {
        h->current = NULL;
        return;
    }

    if (h->count < XCMD_LE_HISTORY_MAX_NUM) {
        strncpy(h->pool[h->count].line, line, XCMD_LE_LINE_MAX_LEN);
        h->pool[h->count].line[XCMD_LE_LINE_MAX_LEN] = '\0';
        h->count++;
    } else {
        memmove(h->pool[0].line, h->pool[1].line,
                (XCMD_LE_HISTORY_MAX_NUM - 1) * sizeof(xcmd_le_history_entry_t));
        strncpy(h->pool[XCMD_LE_HISTORY_MAX_NUM - 1].line, line, XCMD_LE_LINE_MAX_LEN);
        h->pool[XCMD_LE_HISTORY_MAX_NUM - 1].line[XCMD_LE_LINE_MAX_LEN] = '\0';
    }

    h->current = NULL;
}

const char* xcmd_le_history_prev(xcmd_line_editor_t *le) {
    if (!le || le->history.count == 0) return NULL;

    xcmd_le_history_t *h = &le->history;

    if (h->current == NULL) {
        h->current = &h->pool[h->count - 1];
    } else if (h->current > h->pool) {
        h->current--;
    }

    return h->current ? h->current->line : NULL;
}

const char* xcmd_le_history_next(xcmd_line_editor_t *le) {
    if (!le || le->history.count == 0) return NULL;

    xcmd_le_history_t *h = &le->history;

    if (h->current == NULL) {
        return NULL;
    } else if (h->current < &h->pool[h->count - 1]) {
        h->current++;
        return h->current->line;
    } else {
        h->current = NULL;
        return NULL;
    }
}

const char* xcmd_le_history_current(xcmd_line_editor_t *le) {
    if (!le || le->history.count == 0) return NULL;

    xcmd_le_history_t *h = &le->history;

    return h->current ? h->current->line : NULL;
}

void xcmd_le_history_reset(xcmd_line_editor_t *le) {
    if (le) {
        le->history.current = NULL;
    }
}

const char* xcmd_le_history_get(const xcmd_line_editor_t *le, uint16_t index) {
    if (!le || index >= le->history.count) return NULL;
    return le->history.pool[index].line;
}

void xcmd_le_history_clear(xcmd_line_editor_t *le) {
    if (!le) return;
    le->history.count = 0;
    le->history.current = NULL;
}

uint16_t xcmd_le_history_count(xcmd_line_editor_t *le) {
    return le ? le->history.count : 0;
}

int xcmd_le_key_up(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    return le_action_history_prev(le);
}

int xcmd_le_key_down(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    return le_action_history_next(le);
}
#endif

/*============================================================================
 * Legacy key handler entry points
 *============================================================================*/

int xcmd_le_key_enter(xcmd_line_editor_t *le, const char *key) {
    (void)le;
    (void)key;
    return 0;
}

int xcmd_le_key_backspace(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_delete_char(le);
    return 0;
}

int xcmd_le_key_delete(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_delete_char_forward(le);
    return 0;
}

int xcmd_le_key_left(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_cursor_left(le);
    return 0;
}

int xcmd_le_key_right(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_cursor_right(le);
    return 0;
}

int xcmd_le_key_home(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_cursor_home(le);
    return 0;
}

int xcmd_le_key_end(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_cursor_end(le);
    return 0;
}

int xcmd_le_key_ctrl_a(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_cursor_home(le);
    return 0;
}

int xcmd_le_key_ctrl_e(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_cursor_end(le);
    return 0;
}

int xcmd_le_key_ctrl_u(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_delete_to_start(le);
    return 0;
}

int xcmd_le_key_ctrl_k(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_delete_to_end(le);
    return 0;
}

int xcmd_le_key_ctrl_w(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_delete_word(le);
    return 0;
}

int xcmd_le_key_ctrl_l(xcmd_line_editor_t *le, const char *key) {
    (void)key;
    xcmd_le_refresh(le);
    return 0;
}

int xcmd_le_key_ctrl_c(xcmd_line_editor_t *le, const char *key) {
    (void)key;

    le->length = 0;
    le->cursor = 0;
    le->buffer[0] = '\0';
    le->submitted = 0;
    le_write(le, "^C\r\n");
    xcmd_le_refresh(le);
    return 0;
}

const char* xcmd_le_get_word(xcmd_line_editor_t *le, int word_id) {
    static char result[XCMD_LE_LINE_MAX_LEN + 1] = {0};
    result[0] = '\0';

    if (!le || word_id < 0) return result;

    int current_id = 0;
    uint16_t i = 0;

    while (i < le->length && current_id < word_id) {
        while (i < le->length && le->buffer[i] == ' ') i++;
        if (i >= le->length) break;
        current_id++;
        if (current_id == word_id) break;
        while (i < le->length && le->buffer[i] != ' ') i++;
    }

    if (current_id != word_id) return result;

    uint16_t start = i;
    while (i < le->length && le->buffer[i] != ' ') i++;
    uint16_t end = i;

    size_t len = end - start;
    if (len >= sizeof(result)) len = sizeof(result) - 1;
    memcpy(result, le->buffer + start, len);
    result[len] = '\0';

    return result;
}

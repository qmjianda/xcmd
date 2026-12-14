#include "xcmd_session.h"
#include "xcmd_cmd.h"
#include "xcmd_default_cmds.h"
#include "xcmd_parser.h"
#include "xcmd_printf.h"

#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

static xcmd_session_t *g_current_session = NULL;
static uint8_t g_default_cmds_registered = 0;

#if XCMD_ENABLE_INTERACTIVE
static int session_complete_hook(xcmd_line_editor_t *le, 
                                const char *word,
                                int word_id,
                                char *matches[],
                                int max) {
    if (word_id == 0) {
        return xcmd_complete_default(word, matches, max);
    }
    
    xcmd_complete_cb path_cb = xcmd_get_path_complete();
    if (path_cb) {
        return path_cb(le, word, word_id, matches, max);
    }
    
    return 0;
}
#endif

uint8_t xcmd_session_get_id(xcmd_session_t *sess) {
    return sess ? sess->session_id : 0xFF;
}

void* xcmd_session_get_user_data(xcmd_session_t *sess) {
    return sess ? sess->user_data : NULL;
}

void xcmd_session_set_user_data(xcmd_session_t *sess, void *data) {
    if (sess) {
        sess->user_data = data;
    }
}

static int session_cmd_match(xcmd_session_t *sess, int argc, char **argv) {
    uint8_t flag = 0;
    int ret = -1;
    const xcmd_cmd_t *p = NULL;
    
    if (argc < 1 || !argv || !argv[0]) {
        return -1;
    }

    for (p = xcmd_cmd_first(); p; p = xcmd_cmd_next(p)) {
        if (!p->name) {
            continue;
        }
        if (strcmp(p->name, argv[0]) == 0) {
            flag = 1;
            if (argc > 1) {
                if ((strcmp(argv[1], "?") == 0) || (strcmp(argv[1], "-h") == 0)) {
                    xcmd_session_print(sess, "%s\r\n", p->help ? p->help : "");
                    break;
                }
            }
            ret = p->func ? p->func(argc, argv) : -1;
            break;
        }
    }
    
    if (flag) {
        /* Never inject a newline into redirected output. On an interactive
         * terminal, ensure the next prompt starts on a fresh line unless the
         * command already handled its own line ending. */
        if (sess->stdout_io == sess->term_io && !sess->suppress_newline) {
            xcmd_session_print(sess, "\r\n");
        }
        sess->suppress_newline = 0;
    } else {
        xcmd_session_print(sess, "cmd \"%s\" does not exist\r\n", argv[0]);
    }
    
    return ret;
}

static void session_restore_stdout(xcmd_session_t *sess) {
    if (sess && sess->saved_stdout) {
        if (sess->stdout_io && sess->stdout_io->close) {
            sess->stdout_io->close(sess->stdout_io);
        }
        sess->stdout_io = sess->saved_stdout;
        sess->saved_stdout = NULL;
    }
}

static int session_run_line(xcmd_session_t *sess, char *line) {
    xcmd_session_t *prev;
    xcmd_io_t *saved_before;
    char *argv[XCMD_PARAM_MAX_NUM];
    int argc;
    int new_argc;
    int ret = 0;

    if (!sess || !line) {
        return -1;
    }

    prev = g_current_session;
    g_current_session = sess;
    saved_before = sess->saved_stdout;

    argc = xcmd_parse_argv(line, argv, XCMD_PARAM_MAX_NUM);
    if (argc == XCMD_PARSE_TOO_MANY) {
        xcmd_session_print(sess, "too many arguments (max %d)\r\n",
                           XCMD_PARAM_MAX_NUM);
        ret = -1;
    } else if (argc == XCMD_PARSE_ERROR) {
        xcmd_session_print(sess, "parse error\r\n");
        ret = -1;
    } else if (argc > 0) {
        xcmd_evt_t evt;

        new_argc = argc;
        memset(&evt, 0, sizeof(evt));
        evt.type = XCMD_EVT_PRE_EXEC;
        evt.data.pre_exec.argc = argc;
        evt.data.pre_exec.argv = argv;
        evt.data.pre_exec.new_argc = &new_argc;
        xcmd_ext_emit(sess, &evt);
        ret = session_cmd_match(sess, new_argc, argv);
    }

    /* Only restore a redirection established by this invocation; a nested
     * xcmd_session_exec() must not tear down the outer command's redirect. */
    if (sess->saved_stdout != saved_before) {
        session_restore_stdout(sess);
    }
    g_current_session = prev;
    return ret;
}

static void session_register_defaults(void) {
    if (!g_default_cmds_registered) {
        default_cmds_init();
        g_default_cmds_registered = 1;
    }
}

static int session_setup(xcmd_session_t *sess,
                         xcmd_io_t *stdin_io,
                         xcmd_io_t *stdout_io,
                         const xcmd_term_ops_t *ops) {
    if (!sess || !stdin_io || !stdout_io) {
        return -1;
    }

    sess->stdin_io = stdin_io;
    sess->stdout_io = stdout_io;
    sess->term_io = stdout_io;
    sess->saved_stdout = NULL;

    if (xcmd_term_init(&sess->term, ops) != 0) {
        return -1;
    }
    xcmd_term_set_io(&sess->term, stdout_io);

    strncpy(sess->prompt, XCMD_DEFAULT_PROMPT, XCMD_PROMPT_MAX_LENGTH);
    sess->prompt[XCMD_PROMPT_MAX_LENGTH] = '\0';

#if XCMD_ENABLE_INTERACTIVE
    xcmd_le_init(&sess->editor, &sess->term);
    sess->editor.user_data = sess;
    xcmd_le_set_complete_cb(&sess->editor, session_complete_hook);
    xcmd_le_set_prompt(&sess->editor, sess->prompt);
#endif

    session_register_defaults();

    sess->initialized = 1;
    return 0;
}

int xcmd_session_init(xcmd_session_t *sess,
                      xcmd_io_t *io,
                      const xcmd_term_ops_t *ops) {
    return xcmd_session_init_full(sess, io, io, ops);
}

int xcmd_session_init_full(xcmd_session_t *sess,
                           xcmd_io_t *stdin_io,
                           xcmd_io_t *stdout_io,
                           const xcmd_term_ops_t *ops) {
    if (!sess || !stdin_io || !stdout_io) {
        return -1;
    }

    memset(sess, 0, sizeof(*sess));
    return session_setup(sess, stdin_io, stdout_io, ops);
}

int xcmd_session_init_simple(xcmd_session_t *sess,
                             int (*get_char)(uint8_t *ch),
                             int (*put_char)(uint8_t ch),
                             const xcmd_term_ops_t *ops) {
    if (!sess) {
        return -1;
    }

    memset(sess, 0, sizeof(*sess));
    if (xcmd_io_simple_init(&sess->simple_io, get_char, put_char) != 0) {
        return -1;
    }

    return session_setup(sess, &sess->simple_io.io, &sess->simple_io.io, ops);
}

int xcmd_session_task(xcmd_session_t *sess) {
#if XCMD_ENABLE_INTERACTIVE
    const char *line;
    char temp[XCMD_LINE_MAX_LENGTH + 1];
    int ret;

    if (!sess || !sess->initialized || !sess->stdin_io) {
        return -1;
    }

    g_current_session = sess;

    line = xcmd_le_readline(&sess->editor, sess->stdin_io, sess->term_io,
                            sess->prompt[0] ? sess->prompt : XCMD_DEFAULT_PROMPT);

    if (line) {
        strncpy(temp, line, XCMD_LINE_MAX_LENGTH);
        temp[XCMD_LINE_MAX_LENGTH] = '\0';

        ret = session_run_line(sess, temp);
        xcmd_le_reset_line(&sess->editor);
        g_current_session = NULL;
        return ret;
    }

    g_current_session = NULL;
    return 0;
#elif XCMD_ENABLE_LINE_INPUT
    uint8_t byte;
    int n;
    int ret;

    if (!sess || !sess->initialized || !sess->stdin_io) {
        return -1;
    }

    n = xcmd_io_read(sess->stdin_io, &byte, 1);
    if (n <= 0) {
        return 0;
    }

    if (byte == '\r' || byte == '\n') {
        if (sess->line_input_overflow) {
            xcmd_session_print(sess, "line too long (max %d)\r\n",
                               XCMD_LINE_MAX_LENGTH);
            sess->line_input_len = 0;
            sess->line_input_overflow = 0;
            sess->line_input[0] = '\0';
            return -1;
        }
        if (sess->line_input_len == 0) {
            return 0;
        }

        sess->line_input[sess->line_input_len] = '\0';
        ret = session_run_line(sess, sess->line_input);
        sess->line_input_len = 0;
        sess->line_input[0] = '\0';
        return ret;
    }

    if (byte == '\0' || sess->line_input_overflow) {
        return 0;
    }
    if (sess->line_input_len < XCMD_LINE_MAX_LENGTH) {
        sess->line_input[sess->line_input_len++] = (char)byte;
    } else {
        sess->line_input_overflow = 1;
    }
    return 0;
#else
    (void)sess;
    return 0;
#endif
}

int xcmd_session_exec(xcmd_session_t *sess, const char *str) {
    char temp[XCMD_LINE_MAX_LENGTH + 1];

    if (!sess || !str) {
        return -1;
    }
    if (strlen(str) > XCMD_LINE_MAX_LENGTH) {
        xcmd_session_print(sess, "line too long (max %d)\r\n",
                           XCMD_LINE_MAX_LENGTH);
        return -1;
    }

    strncpy(temp, str, XCMD_LINE_MAX_LENGTH);
    temp[XCMD_LINE_MAX_LENGTH] = '\0';

    return session_run_line(sess, temp);
}

xcmd_io_t* xcmd_session_get_stdin(xcmd_session_t *sess) {
    return sess ? sess->stdin_io : NULL;
}

xcmd_io_t* xcmd_session_get_stdout(xcmd_session_t *sess) {
    return sess ? sess->stdout_io : NULL;
}

void xcmd_session_print(xcmd_session_t *sess, const char *fmt, ...) {
    va_list arg;

    if (!sess || !fmt || !sess->stdout_io) return;
    va_start(arg, fmt);
    (void)xcmd_vformat_io(sess->stdout_io, fmt, arg);
    va_end(arg);
}

void xcmd_session_put_str(xcmd_session_t *sess, const char *str) {
    if (!sess || !str || !sess->stdout_io) return;
    
    xcmd_io_puts(sess->stdout_io, str);
}

#if XCMD_ENABLE_INTERACTIVE
const char* xcmd_session_get_line(xcmd_session_t *sess) {
    return sess ? sess->editor.buffer : NULL;
}

void xcmd_session_set_line(xcmd_session_t *sess, const char *str) {
    if (sess && str) {
        xcmd_le_set_line(&sess->editor, str);
    }
}
#endif

void xcmd_session_set_prompt(xcmd_session_t *sess, const char *prompt) {
    if (!sess || !sess->initialized || !prompt) return;

    strncpy(sess->prompt, prompt, XCMD_PROMPT_MAX_LENGTH);
    sess->prompt[XCMD_PROMPT_MAX_LENGTH] = '\0';
#if XCMD_ENABLE_INTERACTIVE
    xcmd_le_set_prompt(&sess->editor, sess->prompt);
#endif
}

const char* xcmd_session_get_prompt(xcmd_session_t *sess) {
    return sess ? sess->prompt : NULL;
}

#if XCMD_ENABLE_INTERACTIVE
void xcmd_session_set_complete_cb(xcmd_session_t *sess, xcmd_le_complete_cb cb) {
    if (sess) {
        xcmd_le_set_complete_cb(&sess->editor, cb);
    }
}

void xcmd_session_clear(xcmd_session_t *sess) {
    if (sess) {
        xcmd_le_clear_line(&sess->editor);
    }
}
#endif

void xcmd_session_reset(xcmd_session_t *sess) {
    if (sess) {
#if XCMD_ENABLE_INTERACTIVE
        sess->editor.length = 0;
        sess->editor.cursor = 0;
        sess->editor.buffer[0] = '\0';
#elif XCMD_ENABLE_LINE_INPUT
        sess->line_input_len = 0;
        sess->line_input_overflow = 0;
        sess->line_input[0] = '\0';
#endif
        session_restore_stdout(sess);
        sess->stdout_io = sess->term_io;
        sess->suppress_newline = 0;
    }
}

#if XCMD_ENABLE_INTERACTIVE
void xcmd_session_display_insert_char(xcmd_session_t *sess, char c) {
    if (sess) {
        xcmd_le_insert_char(&sess->editor, c);
    }
}

void xcmd_session_display_delete_char(xcmd_session_t *sess) {
    if (sess) {
        xcmd_le_delete_char(&sess->editor);
    }
}

void xcmd_session_display_cursor_set(xcmd_session_t *sess, uint16_t pos) {
    if (sess) {
        xcmd_le_cursor_home(&sess->editor);
        for (uint16_t i = 0; i < pos && i < sess->editor.length; i++) {
            xcmd_le_cursor_right(&sess->editor);
        }
    }
}

uint16_t xcmd_session_display_cursor_get(xcmd_session_t *sess) {
    return sess ? sess->editor.cursor : 0;
}

void xcmd_session_display_clear(xcmd_session_t *sess) {
    if (sess) {
        xcmd_le_clear_line(&sess->editor);
    }
}

char* xcmd_session_display_get(xcmd_session_t *sess) {
    return sess ? sess->editor.buffer : NULL;
}

void xcmd_session_display_print(xcmd_session_t *sess, const char *fmt, ...) {
    char buf[XCMD_PRINT_BUF_MAX_LENGTH];
    va_list arg;

    if (!sess || !fmt) return;
    va_start(arg, fmt);
    (void)xcmd_vsnprintf(buf, sizeof(buf), fmt, arg);
    va_end(arg);
    xcmd_le_set_line(&sess->editor, buf);
}

#endif

#if XCMD_ENABLE_INTERACTIVE && XCMD_HISTORY_MAX_NUM > 0
void xcmd_session_history_insert_current(const char *str) {
    if (g_current_session) {
        xcmd_le_history_append(&g_current_session->editor, str);
    }
}

const char* xcmd_session_history_prev_current(void) {
    return g_current_session ? xcmd_le_history_prev(&g_current_session->editor) : NULL;
}

const char* xcmd_session_history_next_current(void) {
    return g_current_session ? xcmd_le_history_next(&g_current_session->editor) : NULL;
}

uint16_t xcmd_session_history_len(xcmd_session_t *sess) {
    return sess ? xcmd_le_history_count(&sess->editor) : 0;
}
#endif

xcmd_session_t* xcmd_session_get_current(void) {
    return g_current_session;
}

void xcmd_session_print_current(const char *fmt, ...) {
    va_list arg;

    if (!g_current_session || !fmt || !g_current_session->stdout_io) return;
    va_start(arg, fmt);
    (void)xcmd_vformat_io(g_current_session->stdout_io, fmt, arg);
    va_end(arg);
}

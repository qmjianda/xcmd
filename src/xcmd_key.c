#include "xcmd_key.h"
#include <string.h>

#define KEY_STATE_IDLE 0
#define KEY_STATE_ESC  1
#define KEY_STATE_CSI  2

void xcmd_key_decoder_init(xcmd_key_decoder_t *dec)
{
    if (!dec) return;
    memset(dec, 0, sizeof(*dec));
    xcmd_utf8_decoder_init(&dec->utf8);
}

static int key_emit(xcmd_key_event_t *evt, xcmd_key_code_t code,
                    uint32_t ch, uint8_t mods)
{
    evt->code = code;
    evt->ch = ch;
    evt->mods = mods;
    return 1;
}

static int keymap_csi(xcmd_key_decoder_t *dec, xcmd_key_event_t *evt)
{
    if (dec->len == 3) {
        switch (dec->buf[2]) {
        case 'A': return key_emit(evt, XCMD_KEY_UP, 0, 0);
        case 'B': return key_emit(evt, XCMD_KEY_DOWN, 0, 0);
        case 'C': return key_emit(evt, XCMD_KEY_RIGHT, 0, 0);
        case 'D': return key_emit(evt, XCMD_KEY_LEFT, 0, 0);
        case 'H': return key_emit(evt, XCMD_KEY_HOME, 0, 0);
        case 'F': return key_emit(evt, XCMD_KEY_END, 0, 0);
        default: return -1;
        }
    }

    if (dec->len == 4 && dec->buf[3] == '~') {
        switch (dec->buf[2]) {
        case '1': return key_emit(evt, XCMD_KEY_HOME, 0, 0);
        case '2': return key_emit(evt, XCMD_KEY_INSERT, 0, 0);
        case '3': return key_emit(evt, XCMD_KEY_DELETE, 0, 0);
        case '4': return key_emit(evt, XCMD_KEY_END, 0, 0);
        case '5': return key_emit(evt, XCMD_KEY_PAGE_UP, 0, 0);
        case '6': return key_emit(evt, XCMD_KEY_PAGE_DOWN, 0, 0);
        default: return -1;
        }
    }

    if (dec->len == 6 && dec->buf[2] == '1' && dec->buf[3] == ';' &&
        dec->buf[4] == '5') {
        switch (dec->buf[5]) {
        case 'C': return key_emit(evt, XCMD_KEY_RIGHT, 0, XCMD_MOD_CTRL);
        case 'D': return key_emit(evt, XCMD_KEY_LEFT, 0, XCMD_MOD_CTRL);
        default: return -1;
        }
    }

    return -1;
}

int xcmd_key_decode(xcmd_key_decoder_t *dec, uint8_t byte, xcmd_key_event_t *evt)
{
    if (!dec || !evt) return -1;

    evt->code = XCMD_KEY_NONE;
    evt->ch = 0;
    evt->mods = 0;

    switch (dec->state) {
    case KEY_STATE_ESC:
        if (dec->len >= sizeof(dec->buf)) {
            dec->state = KEY_STATE_IDLE;
            dec->len = 0;
            return -1;
        }
        dec->buf[dec->len++] = byte;
        if (byte == '[' || byte == 'O') {
            dec->state = KEY_STATE_CSI;
            return 0;
        }
        dec->state = KEY_STATE_IDLE;
        dec->len = 0;
        return key_emit(evt, XCMD_KEY_ESC, 0, 0);

    case KEY_STATE_CSI:
        if (dec->len >= sizeof(dec->buf)) {
            dec->state = KEY_STATE_IDLE;
            dec->len = 0;
            return -1;
        }
        dec->buf[dec->len++] = byte;
        if (byte >= 0x40 && byte <= 0x7E) {
            int ret = keymap_csi(dec, evt);
            dec->state = KEY_STATE_IDLE;
            dec->len = 0;
            return ret;
        }
        return 0;

    default:
        dec->state = KEY_STATE_IDLE;
        dec->len = 0;
        break;
    }

#if XCMD_ENABLE_UTF8
    if (dec->utf8.need > 0) {
        uint32_t cp = 0;
        int ret = xcmd_utf8_feed(&dec->utf8, byte, &cp);
        if (ret > 0) {
            return key_emit(evt, XCMD_KEY_CHAR, cp, 0);
        }
        return (ret < 0) ? -1 : 0;
    }
#endif

    if (byte == 0x1B) {
        dec->buf[0] = byte;
        dec->len = 1;
        dec->state = KEY_STATE_ESC;
        return 0;
    }
    if (byte == '\r' || byte == '\n') {
        return key_emit(evt, XCMD_KEY_ENTER, 0, 0);
    }
    if (byte == '\t') {
        return key_emit(evt, XCMD_KEY_TAB, 0, 0);
    }
    if (byte == 0x7F || byte == 0x08) {
        return key_emit(evt, XCMD_KEY_BACKSPACE, 0, 0);
    }

    switch (byte) {
    case 0x01: return key_emit(evt, XCMD_KEY_CTRL_A, 0, XCMD_MOD_CTRL);
    case 0x03: return key_emit(evt, XCMD_KEY_CTRL_C, 0, XCMD_MOD_CTRL);
    case 0x05: return key_emit(evt, XCMD_KEY_CTRL_E, 0, XCMD_MOD_CTRL);
    case 0x0B: return key_emit(evt, XCMD_KEY_CTRL_K, 0, XCMD_MOD_CTRL);
    case 0x0C: return key_emit(evt, XCMD_KEY_CTRL_L, 0, XCMD_MOD_CTRL);
    case 0x15: return key_emit(evt, XCMD_KEY_CTRL_U, 0, XCMD_MOD_CTRL);
    case 0x17: return key_emit(evt, XCMD_KEY_CTRL_W, 0, XCMD_MOD_CTRL);
    default: break;
    }

    if (byte >= 32 && byte <= 126) {
        return key_emit(evt, XCMD_KEY_CHAR, byte, 0);
    }

#if XCMD_ENABLE_UTF8
    if (byte >= 0x80) {
        uint32_t cp = 0;
        int ret = xcmd_utf8_feed(&dec->utf8, byte, &cp);
        if (ret > 0) {
            return key_emit(evt, XCMD_KEY_CHAR, cp, 0);
        }
        return (ret < 0) ? -1 : 0;
    }
#else
    if (byte >= 0x80) {
        return key_emit(evt, XCMD_KEY_CHAR, byte, 0);
    }
#endif

    return 0;
}

#ifndef XCMD_KEY_H
#define XCMD_KEY_H

#include <stdint.h>
#include "xcmd_default_confg.h"
#include "xcmd_utf8.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XCMD_KEY_SEQ_MAX 8

#define XCMD_MOD_CTRL 0x01

typedef enum {
    XCMD_KEY_NONE = 0,
    XCMD_KEY_CHAR,
    XCMD_KEY_ENTER,
    XCMD_KEY_TAB,
    XCMD_KEY_BACKSPACE,
    XCMD_KEY_DELETE,
    XCMD_KEY_LEFT,
    XCMD_KEY_RIGHT,
    XCMD_KEY_UP,
    XCMD_KEY_DOWN,
    XCMD_KEY_HOME,
    XCMD_KEY_END,
    XCMD_KEY_INSERT,
    XCMD_KEY_PAGE_UP,
    XCMD_KEY_PAGE_DOWN,
    XCMD_KEY_ESC,
    XCMD_KEY_CTRL_A,
    XCMD_KEY_CTRL_C,
    XCMD_KEY_CTRL_E,
    XCMD_KEY_CTRL_K,
    XCMD_KEY_CTRL_L,
    XCMD_KEY_CTRL_U,
    XCMD_KEY_CTRL_W,
} xcmd_key_code_t;

typedef struct {
    xcmd_key_code_t code;
    uint32_t ch;
    uint8_t mods;
} xcmd_key_event_t;

typedef struct {
    uint8_t state;
    uint8_t buf[XCMD_KEY_SEQ_MAX];
    uint8_t len;
    xcmd_utf8_decoder_t utf8;
} xcmd_key_decoder_t;

void xcmd_key_decoder_init(xcmd_key_decoder_t *dec);

/* 1 = event ready, 0 = need more bytes, <0 = invalid sequence */
int xcmd_key_decode(xcmd_key_decoder_t *dec, uint8_t byte, xcmd_key_event_t *evt);

typedef enum {
    XCMD_ACT_NONE = 0,
    XCMD_ACT_INSERT,
    XCMD_ACT_DELETE_PREV,
    XCMD_ACT_DELETE_NEXT,
    XCMD_ACT_LEFT,
    XCMD_ACT_RIGHT,
    XCMD_ACT_WORD_LEFT,
    XCMD_ACT_WORD_RIGHT,
    XCMD_ACT_HOME,
    XCMD_ACT_END,
    XCMD_ACT_DELETE_TO_START,
    XCMD_ACT_DELETE_TO_END,
    XCMD_ACT_DELETE_WORD,
    XCMD_ACT_HISTORY_PREV,
    XCMD_ACT_HISTORY_NEXT,
    XCMD_ACT_COMPLETE,
    XCMD_ACT_SUBMIT,
    XCMD_ACT_CANCEL,
    XCMD_ACT_REDRAW,
} xcmd_edit_action_t;

xcmd_edit_action_t xcmd_keymap_lookup(const xcmd_key_event_t *evt);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_KEY_H */

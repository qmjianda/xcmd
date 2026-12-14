#include "xcmd_key.h"

typedef struct {
    uint8_t code;
    uint8_t mods;
    uint8_t action;
} keymap_entry_t;

static const keymap_entry_t keymap[] = {
    { XCMD_KEY_ENTER,     0,             XCMD_ACT_SUBMIT },
    { XCMD_KEY_TAB,       0,             XCMD_ACT_COMPLETE },
    { XCMD_KEY_BACKSPACE, 0,             XCMD_ACT_DELETE_PREV },
    { XCMD_KEY_DELETE,    0,             XCMD_ACT_DELETE_NEXT },
    { XCMD_KEY_LEFT,      0,             XCMD_ACT_LEFT },
    { XCMD_KEY_LEFT,      XCMD_MOD_CTRL, XCMD_ACT_WORD_LEFT },
    { XCMD_KEY_RIGHT,     0,             XCMD_ACT_RIGHT },
    { XCMD_KEY_RIGHT,     XCMD_MOD_CTRL, XCMD_ACT_WORD_RIGHT },
    { XCMD_KEY_UP,        0,             XCMD_ACT_HISTORY_PREV },
    { XCMD_KEY_DOWN,      0,             XCMD_ACT_HISTORY_NEXT },
    { XCMD_KEY_HOME,      0,             XCMD_ACT_HOME },
    { XCMD_KEY_END,       0,             XCMD_ACT_END },
    { XCMD_KEY_CTRL_A,    XCMD_MOD_CTRL, XCMD_ACT_HOME },
    { XCMD_KEY_CTRL_E,    XCMD_MOD_CTRL, XCMD_ACT_END },
    { XCMD_KEY_CTRL_K,    XCMD_MOD_CTRL, XCMD_ACT_DELETE_TO_END },
    { XCMD_KEY_CTRL_U,    XCMD_MOD_CTRL, XCMD_ACT_DELETE_TO_START },
    { XCMD_KEY_CTRL_W,    XCMD_MOD_CTRL, XCMD_ACT_DELETE_WORD },
    { XCMD_KEY_CTRL_C,    XCMD_MOD_CTRL, XCMD_ACT_CANCEL },
    { XCMD_KEY_CTRL_L,    XCMD_MOD_CTRL, XCMD_ACT_REDRAW },
};

xcmd_edit_action_t xcmd_keymap_lookup(const xcmd_key_event_t *evt)
{
    size_t i;

    if (!evt) return XCMD_ACT_NONE;
    if (evt->code == XCMD_KEY_CHAR) return XCMD_ACT_INSERT;

    for (i = 0; i < sizeof(keymap) / sizeof(keymap[0]); i++) {
        if (keymap[i].code == (uint8_t)evt->code &&
            keymap[i].mods == evt->mods) {
            return (xcmd_edit_action_t)keymap[i].action;
        }
    }
    return XCMD_ACT_NONE;
}

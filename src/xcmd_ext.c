#include "xcmd_ext.h"
#include "xcmd_session.h"

int xcmd_ext_register(xcmd_session_t *sess,
                      xcmd_ext_handler_t handler,
                      void *user_data) {
    if (!sess || !handler) return -1;
    if (sess->ext_count >= XCMD_MAX_EXT) return -1;
    sess->ext[sess->ext_count].handler = handler;
    sess->ext[sess->ext_count].user_data = user_data;
    sess->ext_count++;
    return 0;
}

int xcmd_ext_emit(xcmd_session_t *sess, xcmd_evt_t *evt) {
    if (!sess || !evt) return -1;

    evt->session = sess;
    evt->handled = 0;
    for (uint8_t i = 0; i < sess->ext_count; i++) {
        if (sess->ext[i].handler) {
            evt->user_data = sess->ext[i].user_data;
            sess->ext[i].handler(evt);
            if (evt->handled) {
                break;
            }
        }
    }
    return 0;
}

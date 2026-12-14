#ifndef XCMD_SESSION_H
#define XCMD_SESSION_H

#include "xcmd_default_confg.h"
#include "xcmd_io.h"
#include "xcmd_term.h"
#if XCMD_ENABLE_INTERACTIVE
#include "xcmd_line_editor.h"
#endif
#include "xcmd_ext.h"
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Types
 *============================================================================*/

typedef struct xcmd_session xcmd_session_t;

struct xcmd_session {
    xcmd_term_t term;
#if XCMD_ENABLE_INTERACTIVE
    xcmd_line_editor_t editor;
#elif XCMD_ENABLE_LINE_INPUT
    char line_input[XCMD_LINE_MAX_LENGTH + 1];
    uint16_t line_input_len;
    uint8_t line_input_overflow;
#endif

    xcmd_io_t *stdin_io;
    xcmd_io_t *stdout_io;   /* command output, may be redirected */
    xcmd_io_t *term_io;     /* interactive terminal, never redirected */
    xcmd_io_t *saved_stdout;

    xcmd_io_simple_t simple_io;
    char prompt[XCMD_PROMPT_MAX_LENGTH + 1];

    xcmd_ext_entry_t ext[XCMD_MAX_EXT];
    uint8_t ext_count;

    uint8_t initialized;
    uint8_t session_id;
    uint8_t suppress_newline;

    void *user_data;
};

/*============================================================================
 * Instance Management
 *============================================================================*/

int xcmd_session_init(xcmd_session_t *sess,
                      xcmd_io_t *io,
                      const xcmd_term_ops_t *ops);

int xcmd_session_init_full(xcmd_session_t *sess,
                           xcmd_io_t *stdin_io,
                           xcmd_io_t *stdout_io,
                           const xcmd_term_ops_t *ops);

/**
 * @brief Initialize a session from two character callbacks
 *
 * This is the recommended porting entry: only get_char and put_char are
 * required. Internally it builds an xcmd_io_simple_t inside the session.
 *
 * get_char: >0 = one byte read, 0 = no data (non-blocking), <0 = error
 * put_char: <0 = error, >=0 = byte sent
 */
int xcmd_session_init_simple(xcmd_session_t *sess,
                             int (*get_char)(uint8_t *ch),
                             int (*put_char)(uint8_t ch),
                             const xcmd_term_ops_t *ops);

uint8_t xcmd_session_get_id(xcmd_session_t *sess);
void* xcmd_session_get_user_data(xcmd_session_t *sess);
void xcmd_session_set_user_data(xcmd_session_t *sess, void *data);

/*============================================================================
 * IO Operations
 *============================================================================*/

xcmd_io_t* xcmd_session_get_stdin(xcmd_session_t *sess);
xcmd_io_t* xcmd_session_get_stdout(xcmd_session_t *sess);

/*============================================================================
 * Instance Operations
 *============================================================================*/

int xcmd_session_task(xcmd_session_t *sess);

int xcmd_session_exec(xcmd_session_t *sess, const char *str);

void xcmd_session_print(xcmd_session_t *sess, const char *fmt, ...);
void xcmd_session_put_str(xcmd_session_t *sess, const char *str);

void xcmd_session_set_prompt(xcmd_session_t *sess, const char *prompt);
const char* xcmd_session_get_prompt(xcmd_session_t *sess);

void xcmd_session_reset(xcmd_session_t *sess);

#if XCMD_ENABLE_INTERACTIVE
const char* xcmd_session_get_line(xcmd_session_t *sess);
void xcmd_session_set_line(xcmd_session_t *sess, const char *str);

/* Override the default completion hook; NULL disables completion. */
void xcmd_session_set_complete_cb(xcmd_session_t *sess, xcmd_le_complete_cb cb);

void xcmd_session_clear(xcmd_session_t *sess);

/*============================================================================
 * Display Operations
 *============================================================================*/

void xcmd_session_display_insert_char(xcmd_session_t *sess, char c);
void xcmd_session_display_delete_char(xcmd_session_t *sess);
void xcmd_session_display_cursor_set(xcmd_session_t *sess, uint16_t pos);
uint16_t xcmd_session_display_cursor_get(xcmd_session_t *sess);
void xcmd_session_display_clear(xcmd_session_t *sess);
char* xcmd_session_display_get(xcmd_session_t *sess);
void xcmd_session_display_print(xcmd_session_t *sess, const char *fmt, ...);
#endif

/*============================================================================
 * History Operations
 *============================================================================*/

#if XCMD_ENABLE_INTERACTIVE && XCMD_HISTORY_MAX_NUM > 0
void xcmd_session_history_insert_current(const char *str);
const char* xcmd_session_history_prev_current(void);
const char* xcmd_session_history_next_current(void);
uint16_t xcmd_session_history_len(xcmd_session_t *sess);
#endif

/*============================================================================
 * Current Instance (for command execution context)
 *============================================================================*/

xcmd_session_t* xcmd_session_get_current(void);

/*============================================================================
 * Convenience Functions (use current session)
 *============================================================================*/

void xcmd_session_print_current(const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_SESSION_H */

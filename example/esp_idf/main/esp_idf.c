#define XCMD_CONFG_FILE "xcmd_confg.h"

#include <stdio.h>
#include <stdint.h>

#include "xcmd.h"
#include "test.h"

static int port_get_char(uint8_t *ch)
{
    int c = getc(stdin);
    if (c == EOF) {
        return 0;
    }
    *ch = (uint8_t)c;
    return 1;
}

static int port_put_char(uint8_t ch)
{
    return putchar(ch) == EOF ? -1 : 1;
}

static xcmd_session_t session;

void app_main(void)
{
    /* ESP-IDF UART VFS is non-blocking, but stdio is buffered by default.
     * Disable buffering so the line editor sees one byte at a time. */
    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IONBF, 0);

    if (xcmd_session_init_simple(&session, port_get_char, port_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        return;
    }

    test_cmd_init();
    xcmd_session_exec(&session, "logo");

    for (;;)
    {
        xcmd_session_task(&session);
    }
}

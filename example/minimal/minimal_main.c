/*
 * Minimal xcmd port: two callbacks + one session.
 *
 * This is a porting skeleton. On a real MCU replace port_get_char/port_put_char
 * with your UART/USB functions. On Linux, example/linux shows a raw-terminal
 * version with ANSI cursor support.
 */
#include <stdint.h>
#include <stdio.h>

#include "xcmd.h"

static xcmd_session_t session;

static int port_get_char(uint8_t *ch)
{
    int c = getchar();
    if (c == EOF) {
        return -1; /* EOF is an error, not "no data". */
    }
    *ch = (uint8_t)c;
    return 1;
}

static int port_put_char(uint8_t ch)
{
    return putchar(ch) == EOF ? -1 : 1;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    if (xcmd_session_init_simple(&session, port_get_char, port_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        return 1;
    }

    for (;;) {
        xcmd_session_task(&session);
    }
}

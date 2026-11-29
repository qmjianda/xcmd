#define XCMD_CONFG_FILE "xcmd_confg.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include "xcmd_cmd.h"
#include "xcmd_io.h"
#include "xcmd_session.h"
#include "xcmd_define.h"
#include "test.h"

int cmd_get_char(uint8_t *ch)
{
    int c = getc(stdin);
    if (c == EOF) {
        return 0;
    }
    *ch = (uint8_t)c;
    return 1;
}

int cmd_put_char(uint8_t ch)
{
    putchar(ch);
    return 1;
}

static xcmd_session_t session;

void app_main(void)
{
    if (xcmd_session_init_simple(&session, cmd_get_char, cmd_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        return;
    }

    test_cmd_init();

    while (1)
    {
        xcmd_session_task(&session);
    }
}

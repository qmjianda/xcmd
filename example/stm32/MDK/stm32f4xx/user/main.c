#define XCMD_CONFG_FILE "xcmd_confg.h"

#include "include.h"
#include <string.h>
#include "stm32f4xx.h"
#include "delay.h"
#include <stdio.h>
#include "xcmd.h"
#include "test.h"

extern void test_cmd_init(void);

int cmd_get_char(uint8_t *ch)
{
    int rcv = uartRdChar(DENUG_UART);
    if(rcv > 0)
    {
        *ch = rcv;
        return 1;
    }
    return 0;
}

int cmd_put_char(uint8_t ch)
{
    return uartWrChar(DENUG_UART, ch);
}

static xcmd_session_t session;

int main(void)
{
    sysInit();

    if (xcmd_session_init_simple(&session, cmd_get_char, cmd_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        return -1;
    }

    test_cmd_init();

    while(1)
    {
        xcmd_session_task(&session);
    }
}

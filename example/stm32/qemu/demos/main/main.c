#define XCMD_CONFG_FILE "xcmd_confg.h"

#define USE_STDPERIPH_DRIVER
#include "stm32_p103.h"
#include "xcmd_cmd.h"
#include "xcmd_io.h"
#include "xcmd_session.h"
#include "xcmd_define.h"
#include "test.h"
#include "ex_cmds.h"

int cmd_get_char(uint8_t *ch)
{
    while(USART_GetFlagStatus(USART2, USART_FLAG_RXNE) == RESET);
    *ch = (USART_ReceiveData(USART2) & 0x7F);
    return 1;
}

int cmd_put_char(uint8_t ch)
{
    send_byte(ch);
    return 1;
}

static xcmd_session_t session;

int main(void)
{
    init_led();
    init_rs232();
    USART_Cmd(USART2, ENABLE);

    if (xcmd_session_init_simple(&session, cmd_get_char, cmd_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        return -1;
    }

    test_cmd_init();

    while(1) {
        xcmd_session_task(&session);
    }
}

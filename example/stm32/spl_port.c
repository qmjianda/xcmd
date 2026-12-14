/*
 * STM32 Standard Peripheral Library (SPL) adapter for xcmd.
 *
 * This is a reference snippet, not a complete board project. Drop it into your
 * SPL project, configure the USART in your own code, and call the three hooks:
 *
 *   xcmd_stm32_spl_rx_isr();   from USARTx_IRQHandler()
 *   xcmd_stm32_spl_init();     after USART/GPIO/NVIC init
 *   xcmd_stm32_spl_poll();     from your main loop
 *
 * Adjust XCMD_STM32_UART and the include for your family:
 *   STM32F1 SPL: #include "stm32f10x.h"
 *   STM32F4 SPL: #include "stm32f4xx.h"
 */
#include "stm32f10x.h"
#include "xcmd.h"

#ifndef XCMD_STM32_UART
#define XCMD_STM32_UART USART1
#endif

#define XCMD_RX_BUF_SIZE 128

static volatile uint8_t  rx_buf[XCMD_RX_BUF_SIZE];
static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;
static xcmd_session_t    shell;

/*
 * Call this from the USARTx_IRQHandler() of XCMD_STM32_UART.
 * It only runs on RXNE and never blocks.
 */
void xcmd_stm32_spl_rx_isr(void)
{
    if (USART_GetFlagStatus(XCMD_STM32_UART, USART_FLAG_RXNE) == RESET) {
        return;
    }

    uint8_t byte = (uint8_t)USART_ReceiveData(XCMD_STM32_UART);
    uint16_t next = (uint16_t)((rx_head + 1U) % XCMD_RX_BUF_SIZE);

    if (next != rx_tail) {
        rx_buf[rx_head] = byte;
        rx_head = next;
    }
    /* Buffer full: drop the byte. Increase XCMD_RX_BUF_SIZE if this happens. */
}

static int port_get_char(uint8_t *ch)
{
    if (!ch || rx_tail == rx_head) {
        return 0; /* non-blocking: no data */
    }
    *ch = rx_buf[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1U) % XCMD_RX_BUF_SIZE);
    return 1;
}

static int port_put_char(uint8_t ch)
{
    uint32_t timeout = 100000U;

    while (USART_GetFlagStatus(XCMD_STM32_UART, USART_FLAG_TXE) == RESET) {
        if (--timeout == 0U) {
            return -1;
        }
    }
    USART_SendData(XCMD_STM32_UART, ch);
    return 1;
}

int xcmd_stm32_spl_init(void)
{
    return xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                    xcmd_term_get_ansi_ops());
}

void xcmd_stm32_spl_poll(void)
{
    (void)xcmd_session_task(&shell);
}

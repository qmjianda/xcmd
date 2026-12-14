/*
 * STM32 HAL adapter for xcmd (CubeMX / CubeIDE).
 *
 * This is a reference snippet, not a complete board project. Add it to your
 * CubeMX project after enabling USART in Asynchronous mode with the global
 * USART interrupt, then:
 *
 *   HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
 *   xcmd_stm32_hal_init();
 *
 * and call xcmd_stm32_hal_poll() from your main loop.
 *
 * If your project already defines HAL_UART_RxCpltCallback(), merge the body
 * below instead of defining it twice.
 */
#include "main.h"   /* CubeMX-generated header: huart1, UART_HandleTypeDef */
#include "xcmd.h"

#ifndef XCMD_STM32_HUART
#define XCMD_STM32_HUART huart1
#endif

#define XCMD_RX_BUF_SIZE 128

static volatile uint8_t  rx_buf[XCMD_RX_BUF_SIZE];
static volatile uint16_t rx_head;
static volatile uint16_t rx_tail;
static uint8_t           rx_byte;
static xcmd_session_t    shell;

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
    /* Blocking TX with a short timeout. Replace with DMA/IT if your app
     * cannot afford to wait for the UART FIFO. */
    return HAL_UART_Transmit(&XCMD_STM32_HUART, &ch, 1, 10) == HAL_OK ? 1 : -1;
}

/* HAL calls this after each HAL_UART_Receive_IT() completes. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == XCMD_STM32_HUART.Instance) {
        uint16_t next = (uint16_t)((rx_head + 1U) % XCMD_RX_BUF_SIZE);

        if (next != rx_tail) {
            rx_buf[rx_head] = rx_byte;
            rx_head = next;
        }
        /* Re-arm, otherwise reception stops after the first byte. */
        (void)HAL_UART_Receive_IT(&XCMD_STM32_HUART, &rx_byte, 1);
    }
}

int xcmd_stm32_hal_init(void)
{
    return xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                    xcmd_term_get_ansi_ops());
}

void xcmd_stm32_hal_poll(void)
{
    (void)xcmd_session_task(&shell);
}

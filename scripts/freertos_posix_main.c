/*
 * FreeRTOS POSIX-port verification harness for xcmd.
 *
 * This runs the real FreeRTOS kernel on Linux (POSIX port); no MCU registers
 * are involved. A feeder task reads stdin and pushes bytes into the adapter's
 * queue, mimicking a UART RX interrupt.
 */
#include <stddef.h>
#include <stdint.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

int xcmd_freertos_init(void);
int xcmd_freertos_start(void);
void xcmd_freertos_rx_isr(uint8_t byte);

int board_uart_write(const uint8_t *buf, size_t len)
{
    return (int)write(STDOUT_FILENO, buf, len);
}

static void uart_feeder(void *arg)
{
    uint8_t c;
    (void)arg;

    for (;;) {
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n == 1) {
            xcmd_freertos_rx_isr(c);
        } else {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }
}

int main(void)
{
    if (xcmd_freertos_init() != 0) {
        return 1;
    }
    if (xcmd_freertos_start() != 0) {
        return 2;
    }
    if (xTaskCreate(uart_feeder, "uart", 256, NULL, 1, NULL) != pdPASS) {
        return 3;
    }

    vTaskStartScheduler();
    return 4;
}

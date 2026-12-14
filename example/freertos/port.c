/*
 * FreeRTOS adapter for xcmd.
 *
 * This is a reference snippet. It assumes:
 *   - your UART driver exposes board_uart_write();
 *   - your UART RX interrupt calls xcmd_freertos_rx_isr(byte);
 *   - FreeRTOS is already running or about to be started.
 */
#include <stddef.h>
#include <stdint.h>

#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include "xcmd.h"

#define XCMD_RX_QUEUE_LEN 128
#define XCMD_TASK_STACK   1024   /* words, not bytes */
#define XCMD_TASK_PRIO    2

/* Implemented by your board/UART driver. Returns bytes written or <0. */
extern int board_uart_write(const uint8_t *buf, size_t len);

static QueueHandle_t rx_queue;
static xcmd_session_t shell;

static int port_get_char(uint8_t *ch)
{
    return xQueueReceive(rx_queue, ch, 0) == pdTRUE ? 1 : 0;
}

static int port_put_char(uint8_t ch)
{
    return board_uart_write(&ch, 1) == 1 ? 1 : -1;
}

/* Call from the UART RX interrupt. */
void xcmd_freertos_rx_isr(uint8_t byte)
{
    BaseType_t woken = pdFALSE;

    if (!rx_queue) {
        return; /* init not called yet: drop */
    }
    (void)xQueueSendFromISR(rx_queue, &byte, &woken);
    portYIELD_FROM_ISR(woken);
}

static void xcmd_task(void *arg)
{
    (void)arg;

    for (;;) {
        (void)xcmd_session_task(&shell);
        /* Avoid a busy loop when the queue is empty. */
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

int xcmd_freertos_init(void)
{
    rx_queue = xQueueCreate(XCMD_RX_QUEUE_LEN, sizeof(uint8_t));
    if (!rx_queue) {
        return -1;
    }

    return xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                    xcmd_term_get_ansi_ops());
}

int xcmd_freertos_start(void)
{
    return xTaskCreate(xcmd_task, "xcmd", XCMD_TASK_STACK, NULL,
                       XCMD_TASK_PRIO, NULL) == pdPASS ? 0 : -1;
}

/*
 * RT-Thread adapter for xcmd.
 *
 * This is a reference snippet. The UART device must already be registered by
 * the RT-Thread serial driver and opened with RT_DEVICE_FLAG_INT_RX (or DMA).
 */
#include <stddef.h>
#include <stdint.h>

#include "rtthread.h"
#include "rtdevice.h"
#include "xcmd.h"

#define XCMD_THREAD_STACK  2048
#define XCMD_THREAD_PRIO   20
#define XCMD_THREAD_TICK   10

static rt_device_t uart_dev;
static xcmd_session_t shell;

static int port_get_char(uint8_t *ch)
{
    rt_size_t n = rt_device_read(uart_dev, 0, ch, 1);

    /* rt_device_read() returns 0 when no data is available. */
    return n == 1 ? 1 : 0;
}

static int port_put_char(uint8_t ch)
{
    return rt_device_write(uart_dev, 0, &ch, 1) == 1 ? 1 : -1;
}

static void xcmd_thread_entry(void *arg)
{
    (void)arg;

    for (;;) {
        (void)xcmd_session_task(&shell);
        rt_thread_mdelay(1);
    }
}

int xcmd_rtthread_init(const char *uart_name)
{
    uart_dev = rt_device_find(uart_name);
    if (!uart_dev) {
        return -1;
    }
    if (rt_device_open(uart_dev, RT_DEVICE_OFLAG_RDWR | RT_DEVICE_FLAG_INT_RX)
        != RT_EOK) {
        return -1;
    }

    return xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                    xcmd_term_get_ansi_ops());
}

int xcmd_rtthread_start(void)
{
    rt_thread_t tid = rt_thread_create("xcmd", xcmd_thread_entry, NULL,
                                       XCMD_THREAD_STACK, XCMD_THREAD_PRIO,
                                       XCMD_THREAD_TICK);
    if (!tid) {
        return -1;
    }
    return rt_thread_startup(tid);
}

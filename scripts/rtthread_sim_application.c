/*
 * RT-Thread Linux simulator application entry.
 *
 * The simulator BSP exposes a device named "console" (see rtconfig.h:
 * RT_CONSOLE_DEVICE_NAME). On a real board, use your UART device name instead.
 */
#include <rtthread.h>
#include <board.h>

int xcmd_rtthread_init(const char *uart_name);
int xcmd_rtthread_start(void);

int main(void)
{
    rt_kprintf("RT-Thread simulator: starting xcmd on console\n");
    if (xcmd_rtthread_init("console") != 0) {
        rt_kprintf("xcmd init failed\n");
        return -1;
    }
    if (xcmd_rtthread_start() != 0) {
        rt_kprintf("xcmd start failed\n");
        return -1;
    }
    return 0;
}

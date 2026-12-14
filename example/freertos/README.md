# FreeRTOS 适配片段

xcmd 不依赖 FreeRTOS，也不要求多任务。这个片段只演示一种常见接法：

- UART 中断把字节投递到 FreeRTOS 队列；
- 一个 shell 任务从队列取字节并调用 `xcmd_session_task()`；
- 发送由你的 UART 驱动完成（阻塞、DMA 或中断均可）。

> 已在 FreeRTOS-Kernel 的 **POSIX port** 上运行验证通过（Linux 主机进程，不是 MCU 仿真）。
> 未在真实 MCU/板子上验证。
> 详见 [`../../doc/example-verification.md`](../../doc/example-verification.md)。

## 验证

```bash
export FREERTOS_PATH=/path/to/FreeRTOS-Kernel
make verify-freertos
```

已验证：提示符、`help`、`logo`、UTF-8、退格、历史、Tab、Ctrl+U、长行、非法 UTF-8。
日志：`build/verify/freertos_posix.log`。

## 接法

1. 把 [`port.c`](port.c) 加入你的 FreeRTOS 工程，并实现平台函数：

```c
/* 你的 UART 写函数：返回实际写入的字节数，失败返回负值。 */
int board_uart_write(const uint8_t *buf, size_t len);
```

2. 在 UART 接收中断里调用：

```c
xcmd_freertos_rx_isr(byte);
```

3. 在 UART 初始化完成后启动：

```c
xcmd_freertos_init();
xcmd_freertos_start();
```

4. 在 FreeRTOS 调度器启动后，`xcmd` 任务会自动轮询。

`xcmd_confg.h` 默认 64 字节行宽、4 条历史；复制到你的工程或用自己的配置。

## 注意

- `port_get_char` 使用 `xQueueReceive(..., 0)`，必须是非阻塞的。
- 只允许一个任务调用 `xcmd_session_task()`；xcmd 不是线程安全的。
- shell 任务栈建议 ≥ 1024 words（4 KB），行宽越大栈越大。
- 队列长度要覆盖最坏情况下的突发输入；队列满时字节会被丢弃。
- `board_uart_write()` 不要在 ISR 里调用。
- 如果 UART 驱动本身有 RX ring buffer，也可以不用队列，直接把
  `board_uart_read()` 包成 `port_get_char`；核心契约不变。

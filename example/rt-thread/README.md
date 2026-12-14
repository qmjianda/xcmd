# RT-Thread 适配片段

RT-Thread 的串口设备通常已经带中断接收 ring buffer，所以适配比裸机更简单：
`get_char` 直接用 `rt_device_read(..., 1)`，没有数据时返回 `0`。

> 已在 RT-Thread 的 **Linux simulator（bsp/simulator）** 上运行验证通过，
> 不是 MCU 寄存器仿真。未在真实板子上验证。
> 详见 [`../../doc/example-verification.md`](../../doc/example-verification.md)。

## 验证

```bash
export RTTHREAD_PATH=/path/to/rt-thread
sudo apt-get install scons libsdl2-dev
make verify-rt-thread
```

已验证：提示符、`help`、`logo`、UTF-8、退格、历史、Tab、Ctrl+U、长行、非法 UTF-8。
日志：`build/verify/rtthread_sim.log`。

## 接法

1. 把 [`port.c`](port.c) 加入你的 RT-Thread 工程。
2. 确认串口设备名：
   - 真实板子通常是 `"uart1"` 等；
   - RT-Thread Linux simulator 使用 `"console"`。
   在 `rtconfig.h` 中打开 `RT_USING_DEVICE` 和对应 UART 驱动。
3. 启动：

```c
xcmd_rtthread_init("uart1");   /* 或 "console" */
xcmd_rtthread_start();
```

4. shell 线程会自动轮询 `xcmd_session_task()`。

`xcmd_confg.h` 默认 64 字节行宽、4 条历史；复制到你的工程或用自己的配置。

## 注意

- 设备必须以 `RT_DEVICE_FLAG_INT_RX`（或 DMA RX）打开，否则 `rt_device_read`
  可能拿不到逐字节输入。
- `port_get_char` 必须非阻塞：`rt_device_read` 返回 `0` 表示暂无数据。
- 只允许一个线程调用 `xcmd_session_task()`。
- 线程栈建议 ≥ 2048 字节；行宽越大栈越大。
- 如果使用 `rt_console` 的 `rt_kprintf`，注意日志和 shell 输出会共用串口；
  生产环境建议给 shell 单独一路 UART，或加输出锁。

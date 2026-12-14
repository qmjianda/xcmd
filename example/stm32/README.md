# STM32 适配片段

本目录**不提供完整 STM32 工程**，只提供两个最小适配片段：

| 文件 | 适用软件栈 | 说明 |
|---|---|---|
| [`spl_port.c`](spl_port.c) | STM32 标准外设库（SPL） | 中断接收 + 环形缓冲；适用于 F1/F4 SPL 工程 |
| [`hal_port.c`](hal_port.c) | STM32 HAL（CubeMX/CubeIDE） | `HAL_UART_Receive_IT` + 环形缓冲 |
| [`xcmd_confg.h`](xcmd_confg.h) | 通用 | 64 字节行宽、4 条历史，按需修改 |

> 这里只验证 **xcmd 的移植契约**，不验证 STM32 的 UART/GPIO/时钟/启动代码。
> 启动文件、链接脚本、CubeMX 工程、Keil 工程请使用你自己的项目。
>
> 已验证：用真实 STM32F10x SPL / STM32CubeF1 HAL 头文件做 `-fsyntax-only` 检查。
> 未验证：链接、烧录、真机运行。详见 [`../../doc/example-verification.md`](../../doc/example-verification.md)。

---

## 1. 两个回调的契约

```c
/* 有 1 字节：1；暂无数据：0；错误：<0 */
int port_get_char(uint8_t *ch);

/* 成功：>=0；错误：<0 */
int port_put_char(uint8_t ch);
```

三个必须遵守的点：

1. **`get_char` 必须非阻塞**：没有数据立即返回 `0`，否则 `xcmd_session_task()` 会卡住。
2. **不要屏蔽字节高位**：`*ch = data & 0x7F` 会破坏 UTF-8 中文输入，必须传原始 8 位。
3. **单会话、单任务**：xcmd 不是线程安全的。只在一个主循环/一个 RTOS 任务里调用
   `xcmd_session_task()`。

---

## 2. SPL 接法

1. 把 `spl_port.c` 和 `xcmd_confg.h` 加入你的 SPL 工程。
2. 按你的板子配置 USART：
   - 115200、8N1、无流控；
   - 使能 `USART_IT_RXNE`；
   - 配置 NVIC（例如 `USART1_IRQn`）。
3. 在中断服务函数里调用片段提供的处理函数：

```c
void USART1_IRQHandler(void)
{
    xcmd_stm32_spl_rx_isr();
}
```

4. 初始化：

```c
if (xcmd_stm32_spl_init() != 0) {
    /* 处理错误 */
}
```

5. 主循环：

```c
for (;;) {
    xcmd_stm32_spl_poll();
    /* 你的其它任务 */
}
```

片段里默认使用 `USART1`，可通过 `XCMD_STM32_UART` 改成 `USART2` 等；中断服务函数名和
NVIC 通道也要跟着改。

---

## 3. HAL 接法

1. CubeMX 中配置 USART：
   - Asynchronous 模式；
   - 115200、8N1；
   - NVIC 使能 USART 全局中断。
2. 把 `hal_port.c`、`xcmd_confg.h` 加入工程。
3. 在 `main()` 的 UART 初始化之后启动接收中断：

```c
HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
```

4. 初始化并轮询：

```c
if (xcmd_stm32_hal_init() != 0) {
    /* 处理错误 */
}

for (;;) {
    xcmd_stm32_hal_poll();
}
```

5. 如果工程里已经有 `HAL_UART_RxCpltCallback()`，把片段里的逻辑合并进去，不要重复定义。
6. 发生 UART 错误时，在 `HAL_UART_ErrorCallback()` 里重新挂起 `HAL_UART_Receive_IT()`，
   否则接收会停。

---

## 4. 配置

`xcmd_confg.h` 默认：

```c
#define XCMD_LINE_MAX_LENGTH   64
#define XCMD_HISTORY_MAX_NUM   4
#define XCMD_PARAM_MAX_NUM     8
```

- RAM 紧张：把 `XCMD_HISTORY_MAX_NUM` 设为 `0`，行宽降到 `32`。
- 所有编译单元必须看到同一份配置：
  - Keil：`XCMD_CONFG_FILE="xcmd_confg.h"`
  - GCC：`-DXCMD_CONFG_FILE='"xcmd_confg.h"'`
  - 或者把 `xcmd_confg.h` 放到 include path，让 `__has_include` 自动发现。
- 改配置后重新编译**所有**文件，避免结构体布局不一致。

---

## 5. 常见问题

| 现象 | 原因 |
|---|---|
| 上电后没有提示符 | UART 引脚/波特率/NVIC 没配对；或 `xcmd_stm32_*_init()` 没调用 |
| 输入没反应 | `get_char` 一直返回 `0`；检查 RXNE 中断和环形缓冲 |
| 中文变乱码/半个字 | 读取时做了 `& 0x7F`，或 UART 不是 8 位数据 |
| 命令执行后卡住 | `get_char` 里死等数据，或 `put_char` 等 TXE 没有超时 |
| 改配置不生效 | 只有部分文件看到了 `xcmd_confg.h` |
| 多任务下偶发崩溃 | 多个任务同时调用 `xcmd_session_task()`；xcmd 单会话 |

---

## 6. 需要完整可运行示例时

- 不需要开发板：用 [`../linux/`](../linux/) 验证 xcmd 本体行为。
- 需要 MCU 启动/串口 smoke：可选 Renode（F4）、Wokwi（F103）、QEMU（ESP32），
  见 [`../../doc/simulation.md`](../../doc/simulation.md)。
- 这些仿真只验证适配层，不进入 xcmd 核心测试门槛。

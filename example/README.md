# xcmd 示例

本目录按 **软件栈** 组织，不按 MCU 型号组织。所有示例共用同一套 `src/` + `inc/`，
区别只在 `get_char` / `put_char` 两个回调和是否链接 VFS。

> 原则：xcmd 只验证自己的移植契约、行编辑、解析、会话和命令注册；
> 厂商 SDK、BSP、启动文件、Keil/CubeMX 工程不进入本仓库。
> 参考代码是“最小适配片段”，不是完整板级工程。

## 先选一个入口

| 你的目标 | 从这里开始 | 命令 |
|---|---|---|
| 第一次看 xcmd，先跑起来 | [`linux/`](linux/) | `make example-linux` |
| 只想看核心，不要 VFS | [`linux_min/`](linux_min/) | `make example-linux-min` |
| 想照着移植到自己的 MCU | [`minimal/`](minimal/) | `make example-minimal` |
| 只要 `exec()`，不要交互行编辑 | [`min_exec/`](min_exec/) | `make min-size` |
| Arduino | [`arduino/`](arduino/) | `python3 init.py` 后 Arduino IDE |
| ESP32 / ESP-IDF | [`esp_idf/`](esp_idf/) | `idf.py build` |
| STM32 SPL / HAL | [`stm32/`](stm32/) | 复制 `spl_port.c` / `hal_port.c` 到你的工程 |
| FreeRTOS | [`freertos/`](freertos/) | 复制 `port.c`，UART ISR 投递队列 |
| RT-Thread | [`rt-thread/`](rt-thread/) | 复制 `port.c`，用 `rt_device_read/write` |

> 推荐顺序：**Linux 完整示例 → minimal 移植骨架 → 自己的软件栈**。
> 先把“能跑、能编辑、能补全”跑通，再替换两个回调，比一上来啃完整 MCU 工程省时间。

## 示例矩阵

| 目录 | 类型 | 软件栈 | 入口 | 验证状态 |
|---|---|---|---|---|
| [`linux/`](linux/) | 完整可运行 | Linux / POSIX + termios + VFS | `make example-linux` | CI |
| [`linux_min/`](linux_min/) | profile 演示 | Linux + termios | `make example-linux-min` | CI |
| [`minimal/`](minimal/) | 移植骨架 | host（`getchar`） | `make example-minimal` | CI |
| [`min_exec/`](min_exec/) | profile 演示 | host，无交互 | `make min-size` | CI |
| [`arduino/`](arduino/) | 适配片段 | Arduino `Serial` | `init.py` + Arduino IDE | arduino-cli 编译；simavr 运行通过 |
| [`esp_idf/`](esp_idf/) | 适配片段 | ESP-IDF UART0 | `idf.py build` | `idf.py build` + QEMU 运行通过（v5.4） |
| [`stm32/`](stm32/) | 适配片段 | STM32 SPL / HAL | 复制到你的工程 | 真实 SPL/HAL 头文件语法检查通过 |
| [`freertos/`](freertos/) | 适配片段 | FreeRTOS 队列 + shell 任务 | 复制到你的工程 | POSIX port 运行通过 |
| [`rt-thread/`](rt-thread/) | 适配片段 | RT-Thread 设备框架 | 复制到你的工程 | Linux simulator 运行通过 |

说明：

- `linux_min` / `min_exec` 是 xcmd 的 **profile 演示**，不是两个平台。
- `min_exec` 默认只支持 `exec()`；加上 `XCMD_ENABLE_LINE_INPUT=1` 后可由
  `tools/xcmd_tool` 提供 PC 端行编辑（固件只收完整行，不链接行编辑器）。
- `minimal/` 是移植骨架，展示“两个回调 + 一个 session”的最小写法。
- `stm32/` 不包含 CMSIS、StdPeriph、HAL、启动文件或 Keil 工程；只包含
  `spl_port.c`、`hal_port.c`、`xcmd_confg.h` 和接线说明。
- `freertos/`、`rt-thread/` 只演示 OS 适配，不包含 RTOS 源码或 BSP。
- 早期 rc2 中的 STM32 MDK/QEMU 完整工程已移除；如需参考，可从 git 历史
  `v2.0.0-rc2` 获取。

这些适配片段只验证 xcmd API、头文件和两个回调的接法，不代表外设/板级行为已验证。
真机验证请使用自己的工程和板子。具体命令与结果见
[`../doc/example-verification.md`](../doc/example-verification.md)。

## 移植契约（所有软件栈必须一致）

```c
/* 有 1 字节：返回 1；暂无数据：返回 0；错误/EOF：返回负值 */
int port_get_char(uint8_t *ch);

/* 成功：返回 >= 0；错误：返回负值 */
int port_put_char(uint8_t ch);
```

三个常见错误：

1. **不要屏蔽字节高位**：`*ch = data & 0x7F` 会破坏 UTF-8 中文输入。串口必须传原始 8 位。
2. **不要忙等**：裸机可以用中断环形缓冲；RTOS 可以用队列/信号量/StreamBuffer。
   `xcmd_session_task()` 的响应性取决于 `get_char` 是否立即返回。
3. **不要忘记 raw 模式/关闭 stdio 缓冲**：Linux 要用 `cfmakeraw()`；ESP-IDF 要用
   `setvbuf(stdin, NULL, _IONBF, 0)`；否则行编辑拿不到逐字节输入。

## 配置差异

每个软件栈目录有自己的 `xcmd_confg.h`，或由构建系统传入：

- GCC/Makefile：`-DXCMD_CONFG_FILE='"xcmd_confg.h"'`
- Keil/CubeIDE：C/C++ → Define 中加入 `XCMD_CONFG_FILE="xcmd_confg.h"`
- Arduino：在 `.ino` 顶部 `#define XCMD_CONFG_FILE "xcmd_confg.h"`

| 示例 | `XCMD_LINE_MAX_LENGTH` | `XCMD_HISTORY_MAX_NUM` | 说明 |
|---|---:|---:|---|
| Arduino | 32 | 0 | 省 RAM，无历史 |
| ESP-IDF | 128 | 16 | 资源较充足 |
| STM32 | 64 | 4 | 小型 MCU 保守配置 |
| FreeRTOS | 64 | 4 | `xcmd_confg.h` 示例配置 |
| RT-Thread | 64 | 4 | `xcmd_confg.h` 示例配置 |
| Linux | 128 | 16 | host 不受限 |

`HISTORY_MAX_NUM=0` 会真正去掉历史存储；改配置后请重新编译**所有**源文件，
只改一个 `.c` 会导致结构体布局不一致。

## 快速检查

```bash
# xcmd 本体：host 全量测试
make test

# 可运行的示例
make example-minimal
make example-linux-min
make example-linux

# 可选：软件栈运行验证（需要 IDF/arduino-cli/simavr/RTOS 源码）
make verify-esp-idf
make verify-arduino
make verify-freertos
make verify-rt-thread
```

软件栈适配片段（Arduino/ESP-IDF/STM32）请用对应 SDK 的官方构建命令验证。
没有开发板时，仿真只是可选的适配层 smoke test，见
[`doc/simulation.md`](../doc/simulation.md)；它不是 xcmd 的发布门槛。

## 目录约定

- 按**软件栈**建目录，不按芯片型号拆多个完整工程。
- 每个软件栈只保留一个最小适配片段 + README；不复制厂商 SDK/BSP。
- 完整工程、启动文件、链接脚本由用户自己的 CubeMX/Keil/PlatformIO/RT-Thread 工程提供。
- 不要提交构建产物（`.o`、`.elf`、`.bin`、`.map`、`build/`）。
- `xcmd_confg.h` 是可运行配置，不是默认配置副本；修改时注明 RAM 取舍。

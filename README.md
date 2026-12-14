# xcmd

xcmd 是面向单片机（MCU）的轻量命令行工具：**零动态分配、两个回调即可移植、显式命令注册、类 Linux 行编辑**，VFS 作为可选扩展。

> 示例按**软件栈**组织（Linux、Arduino、ESP-IDF、STM32 SPL/HAL、FreeRTOS、RT-Thread），
> 入口见 [`example/README.md`](example/README.md)。

> **当前分支状态（2.0.0-rc2）**
> 2.0 已删除 1.x 的 `xcmd_init` / `xcmd_task` / `xcmd_key_register` / `XCMD_EXPORT_CMD`；
> 1.x 仍可从 tag `V1.0.1` 检出使用。
> 当前可用：UTF-8 行编辑（中文输入/删除/左右/Home/End/历史）、Tab 补全、显式命令注册、可选 VFS。
> VFS 仍是实验性扩展；核心不依赖它。

> **小资源 MCU 选型**
> 2 KB SRAM 级（如 Arduino Uno/Nano）、且需要完整行编辑的项目，建议优先使用 **1.x（tag `V1.0.1`）**。
> 2.0 默认 `shell` 面向 ≥32 KB Flash、≥4 KB SRAM 的 32 位 MCU；只要命令执行、不要行编辑时用 2.0 `min`。
> 1.x 代码保留在 tag，不随 master 更新。

---

## 特性

- **移植简单**：实现 `get_char` / `put_char` 两个回调即可。
- **类 Linux 行编辑**：左右、Home/End、退格、Delete、历史、Tab 补全、自定义提示符。
- **UTF-8**：中文输入/删除/光标移动/历史/提示符宽度；`XCMD_ENABLE_UTF8=0` 可退回 ASCII。
- **显式命令注册**：`xcmd_cmd_register()`，重复注册返回错误，不依赖链接段导出。
- **零动态分配**：核心不使用 `malloc/free`。
- **VFS 可选**：`ls/cd/cat/mkdir/rm/mv/df` 等命令在 `extensions/vfs`，核心不引用。
- **可裁剪**：`XCMD_ENABLE_INTERACTIVE=0` 得到无行编辑的 `min` profile
  （Cortex-M3 `-Os` 约 2.2 KB Flash / 0.2 KB RAM；host `size` 约 8.7 KB）；VFS 可选不链接。

---

## 快速开始（Linux）

```bash
make example-linux
./example/linux/xcmder
```

进入后试试：

```text
help
logo
ls
mkdir test
cd test
pwd
cat /test.txt
exit
```

构建并运行主机测试：

```bash
make test
```

带 ASan/UBSan：

```bash
make sanitize
```

---

## 移植：两个回调

`get_char` 的契约：读到 1 字节返回 `1`，暂无数据返回 `0`，错误返回负值。
`put_char` 的契约：成功返回 `>=0`，错误返回负值。

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"

static xcmd_session_t shell;

int uart_get_char(uint8_t *ch)
{
    /* 例如：if (uart_has_data()) { *ch = uart_read(); return 1; } */
    return 0;
}

int uart_put_char(uint8_t ch)
{
    /* 例如：uart_write(ch); */
    return 1;
}

void main(void)
{
    xcmd_session_init_simple(&shell, uart_get_char, uart_put_char,
                             xcmd_term_get_ansi_ops());
    for (;;) {
        xcmd_session_task(&shell);
    }
}
```

- 终端不支持 ANSI：把 `xcmd_term_get_ansi_ops()` 换成 `xcmd_term_get_dumb_ops()`。
- 需要文件/重定向/多路 IO：用 `xcmd_session_init_full()` 传自己的 `xcmd_io_t`。
- 完整可运行示例：`example/minimal/`、`example/linux/`。

---

## 配置

用户配置文件是 **`xcmd_confg.h`**（注意不是 `xcmd_config.h`）。推荐显式让核心包含它：

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"
```

Makefile：

```make
CFLAGS += -DXCMD_CONFG_FILE='"xcmd_confg.h"'
```

> 必须保证**所有编译单元**看到同一份配置。GCC 工具链在配置文件位于 include path 时会用 `__has_include` 自动包含；Keil/ARMCC 等不支持时，请在工程里全局定义 `XCMD_CONFG_FILE`。

常用宏：

```c
#define XCMD_LINE_MAX_LENGTH     128   /* 命令行最大字节数，默认 64 */
#define XCMD_HISTORY_MAX_NUM     16    /* 历史条数，0 = 关闭，默认 8 */
#define XCMD_PARAM_MAX_NUM       8     /* 最大参数个数，默认 8 */
#define XCMD_PROMPT_MAX_LENGTH   32    /* 提示符缓冲，默认 32 */
#define XCMD_CMD_MAX_NUM         32    /* 命令注册表容量，默认 32 */
#define XCMD_DEFAULT_PROMPT      "-> " /* 默认提示符 */
```

`XCMD_LE_LINE_MAX_LEN` / `XCMD_LE_HISTORY_MAX_NUM` 是旧别名，已改为 `XCMD_LINE_MAX_LENGTH` / `XCMD_HISTORY_MAX_NUM` 的别名，请优先使用后者。

---

## 命令注册

```c
static int cmd_echo(int argc, char *argv[])
{
    if (argc > 1) {
        xcmd_session_print_current("%s\r\n", argv[1]);
    }
    return 0;
}

static const xcmd_cmd_t cmds[] = {
    { .name = "echo", .func = cmd_echo, .help = "print anything" },
};

void echo_init(void)
{
    xcmd_cmd_register(cmds, sizeof(cmds) / sizeof(cmds[0]));
}
```

- 命令表是扁平的；`help` 只列一级命令。
- `help echo` 与 `echo ?` 输出同一份帮助。
- 命令表可以是 `static const`；注册表只保存指针，不再修改表项。
- 重复注册（同名或同一张表注册两次）返回 `-1`，不会形成环。
- 2.0 没有运行期按键注册；按键表在 `src/xcmd_keymap.c` 中维护，行编辑在
  `src/xcmd_line_editor.c` 中消费按键事件。

---

## 1.x → 2.0 迁移提示

- `xcmd_init/get_char/put_char` → `xcmd_session_init_simple()`
- `xcmd_task()` → `xcmd_session_task(&session)`
- `XCMD_EXPORT_CMD`、`xcmd_key_register`、`XCMD_KEY_*` 字符串宏已删除
- 按键改为 `xcmd_key_event_t` + `xcmd_keymap`；配置通过 `XCMD_CONFG_FILE`
- `xcmd_cmd_register()` 重复注册返回 `-1`，不再形成环

---

## 目录结构

```text
inc/                公共头文件
src/                核心：session / line editor / term / io / cmd / ext
extensions/vfs/     可选 VFS + FatFS/proc/dev 后端
extensions/test/    示例命令
example/minimal/    两个回调的最小移植示例
example/linux_min/  核心-only Linux shell（无 VFS）
example/linux/      完整 Linux 示例（VFS + 扩展）
example/arduino/    Arduino 适配片段
example/esp_idf/    ESP-IDF 适配片段
example/stm32/      STM32 SPL/HAL 适配片段（不含厂商库/工程）
example/freertos/   FreeRTOS 队列适配片段
example/rt-thread/  RT-Thread 设备适配片段
tests/              host 测试
scripts/            检查与运行验证脚本
doc/                迭代计划、复核报告、架构模型、仿真指南
```

---

## 构建与测试

| 目标 | 命令 |
|---|---|
| host 测试 | `make test` |
| 公共符号检查 | `make check-symbols` |
| 分层检查 | `make check-layering` |
| 最小示例 | `make example-minimal` |
| `min` profile 体积 | `make min-size` |
| Linux 核心-only shell | `make example-linux-min` |
| Linux 完整示例（VFS） | `make example-linux` |
| ARM 交叉编译检查 | `make arm-core` |
| ARM32/64 QEMU 测试 | `make qemu-test` |
| ESP-IDF QEMU 运行验证 | `make verify-esp-idf` |
| Arduino simavr 运行验证 | `make verify-arduino` |
| FreeRTOS POSIX 运行验证 | `make verify-freertos` |
| RT-Thread Linux simulator 运行验证 | `make verify-rt-thread` |
| 全部运行验证 | `make verify-all` |
| 体积报告 | `make size` |
| 清理 | `make clean` |

`verify-*` 需要外部 SDK/源码：`IDF_PATH`、`ARDUINO_CLI`、`FREERTOS_PATH`、
`RTTHREAD_PATH`；安装与结果见 [`doc/example-verification.md`](doc/example-verification.md)。

软件栈示例（按软件栈组织，不按 MCU 型号拆完整工程）：

| 软件栈 | 目录 | 验证状态 |
|---|---|---|
| Linux / POSIX | `example/linux/` | CI 构建/运行，已充分验证 |
| Arduino | `example/arduino/` | arduino-cli 编译 + simavr 运行通过 |
| ESP-IDF | `example/esp_idf/` | `idf.py build` + QEMU 运行通过（v5.4） |
| STM32 SPL | `example/stm32/spl_port.c` | 真实 SPL 头文件语法检查通过；未链接 |
| STM32 HAL | `example/stm32/hal_port.c` | 真实 HAL 头文件语法检查通过；未链接 |
| FreeRTOS | `example/freertos/port.c` | POSIX port 运行通过；未上 MCU |
| RT-Thread | `example/rt-thread/port.c` | Linux simulator 运行通过；未上 MCU |

示例只验证 xcmd 的移植契约，不携带厂商 SDK/BSP、启动文件或 Keil/CubeMX 工程。
没有开发板时，仿真仅作为可选的适配层 smoke test，见 [`doc/simulation.md`](doc/simulation.md)；
示例入口与矩阵见 [`example/README.md`](example/README.md)。

---

## 体积与选型

### 1.x 还是 2.0？

| 目标 | 建议 |
|---|---|
| 2 KB SRAM / 16–32 KB Flash，需要完整行编辑 | **1.x（tag `V1.0.1`）** |
| 只要命令执行、不要行编辑 | 2.0 `min` |
| ≥32 KB Flash / ≥4 KB SRAM，需要 UTF-8、多会话、终端抽象 | 2.0 `shell` |
| Arduino Uno/Nano | 1.x；或 2.0 的 `32/0` 配置，并接受约 1.1 KB RAM |

> 1.x 不随 master 更新；小资源项目优先选它。

### MCU 实测（Cortex-M3，`-Os`，`--gc-sections`，不含 libc/VFS）

| 配置 | Flash（text+data） | 静态 RAM | 说明 |
|---|---:|---:|---|
| 1.x 默认 64/8 | 3.0–3.4 KB | ~0.95 KB | 小资源 MCU 推荐 |
| 2.0 `min`（无行编辑） | 2.2–2.5 KB | ~0.19 KB | `XCMD_ENABLE_INTERACTIVE=0` |
| 2.0 `shell`（UTF-8/历史/补全） | 7.5–8.5 KB | ~1.08 KB | 默认配置 |

### Arduino Uno/Nano（ATmega328P，avr-gcc `-Os`，裸机不含 Arduino core）

| 配置 | Flash | 静态 RAM | 加 core 后 RAM |
|---|---:|---:|---:|
| 1.x `32/0` | ~5.5 KB | ~0.6 KB | ~0.75 KB |
| 2.0 `32/0` | ~12.9 KB | ~1.0 KB | ~1.1 KB（示例实测 1,143 B） |
| 2.0 默认 `64/8` | ~14.1 KB | ~1.6 KB | ~1.7 KB，不推荐 |

### host 参考（x86-64，`-Os`，仅用于回归）

| 配置 | `size` text | 说明 |
|---|---:|---|
| `min` profile | ~8.7 KB（`make min-size`，无 gc）；~6.5 KB（gc） | host |
| `shell` profile | ~18.4 KB（gc） | 含 `.eh_frame`，不是 MCU Flash |
| 完整 Linux `xcmder` | ~90 KB `.text` + ~175 KB `.rodata` + ~190 KB `.bss` | `-O0`，含 VFS/FatFS/128 KB RAM disk |

> 统一口径：MCU 表是裸机链接，不含 libc、启动文件、VFS/FatFS；host 表含 `.eh_frame` 和 64 位指针，不能当作 MCU Flash。实际 MCU 还要加 newlib/avr-libc 的格式化代码。
> `make size` 目前输出的是对象 text（约 19 KB），不是链接后数字。
> Arduino IDE 默认启用 LTO，Flash 会略低于裸机 avr-gcc 数字；RAM 口径一致。
> 完整 Linux 数字随 FatFS 配置（LFN/Unicode 表）变化较大，仅作参考。

---

## 文档

- [`doc/migration-1.x-to-2.0.md`](doc/migration-1.x-to-2.0.md) - 1.x → 2.0 迁移说明
- [`CHANGELOG.md`](CHANGELOG.md) - 2.0.0-rc2 变更记录
- [`doc/release-2.0.0-rc2.md`](doc/release-2.0.0-rc2.md) - 发布清单与 Issue/PR 回复草稿
- [`doc/architecture-model.md`](doc/architecture-model.md) - 五边界架构、接口草图、profile、删除测试
- [`doc/simulation.md`](doc/simulation.md) - 无开发板时的可选仿真
- [`doc/example-verification.md`](doc/example-verification.md) - 软件栈适配片段的编译验证记录
- [`example/README.md`](example/README.md) - 示例矩阵、移植契约、配置差异
- [`doc/iteration-review-2026-11.md`](doc/iteration-review-2026-11.md) - 现状复核与 MVP 迭代计划
- [`doc/iteration-plan.md`](doc/iteration-plan.md) - 原始 2.0 迭代方案

---

## 许可证

MIT，见 [`LICENSE`](LICENSE)。

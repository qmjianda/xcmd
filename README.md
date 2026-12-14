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
- **类 Linux 行编辑**：左右、Home/End、退格、Delete、Ctrl+W 删除前词、历史（前缀搜索）、Tab 补全（公共前缀）、自定义提示符。
- **类 shell 解析**：双引号/单引号、反斜杠转义、`>`/`>>` 重定向。
- **UTF-8**：中文输入/删除/光标移动/历史/提示符宽度；`XCMD_ENABLE_UTF8=0` 可退回 ASCII。
- **显式命令注册**：`xcmd_cmd_register()`，命令表为 3 字段（name/func/help），重复注册返回错误。
- **参数解析辅助**：`xcmd_arg_u32/i32/size/addr/bool`、短选项 `xcmd_opt_parse()`（带错误状态）、`xcmd_subcmd_dispatch()`，不依赖 `strtol/atoi`。
- **轻量格式化**：内置 `xcmd_printf` 替代 libc `vsnprintf`，可配置回退 `XCMD_USE_LIBC_PRINTF=1`。
- **零动态分配**：核心不使用 `malloc/free`。
- **内置调试命令**：`help` / `clear`（ANSI/dumb 自适应）/ `echo [-n] [-e]` / `history [-c]` / `version`；`logo` 默认关闭，按需开启。
- **VFS 可选**：基础调试命令 `ls/cd/pwd/cat/stat/mount/umount/df`、文件修改命令 `mkdir/rm/touch`、
  复制命令 `cp/mv` 分组裁剪（`cp/mv` 默认关闭）在 `extensions/vfs`，核心不引用。
- **可选设备调试扩展**：`extensions/debug_cmds/` 提供 `md [-w]` / `mw [-b|-s|-w]`（默认关闭）/ `hexdump`（需 VFS）/ `exec <addr> [a0..a3]`（默认关闭，仅调试）。
- **可选日志扩展**：`extensions/log/` 提供静态环形缓冲 `log` / `log -c`，可配置临界区钩子。
- **可选文件传输扩展**：`extensions/xfer/` 提供基于 VFS 的 XMODEM-CRC `rx` / `tx`。
- **可裁剪**：`XCMD_ENABLE_INTERACTIVE=0` 得到无行编辑的 `min` profile；可配合 `XCMD_ENABLE_LINE_INPUT=1` 由 PC 工具提供行编辑；VFS/调试/日志/传输可选不链接。
- **Python 辅助工具**：`tools/xcmd_tool` 提供终端、日志/查看、后台监控、脚本 API、ELF 符号表和 `call`/`put`/`get`。

---

## 快速开始（Linux）

```bash
make example-linux
./example/linux/xcmder
```

进入后试试：

```text
help
echo hello
history
ls
mkdir test
cd test
pwd
cat /test.txt
version
echo -n 1 > /dev/null
history -c
md 0x... 16
md -w 0x... 16
hexdump /test.txt
log
exit
```

最小设备调试 profile：

```bash
make example-device-debug
./example/device_debug/xcmd_device_debug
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

#define XCMD_ENABLE_UTF8         0     /* 默认等于 INTERACTIVE；纯 ASCII 设备可设 0 */
#define XCMD_ENABLE_LINE_INPUT   0     /* INTERACTIVE=0 时可设 1：极简收行（无编辑） */
#define XCMD_ENABLE_LOGO         0     /* 可选 logo，默认关闭 */
#define XCMD_USE_LIBC_PRINTF     0     /* 0=内置轻量 printf；1=回退 libc vsnprintf */

/* 可选：VFS 扩展配置（同样放在 xcmd_confg.h 中） */
#define XCMD_VFS_MAX_MOUNTS      4     /* 挂载点数量，默认 4 */
#define XCMD_VFS_MAX_OPEN_FILES  8     /* 同时打开文件数，默认 8 */
#define XCMD_VFS_PATH_MAX        128   /* 绝对路径缓冲，默认 128 */
#define XCMD_VFS_NAME_MAX        128   /* 单文件名缓冲，默认等于 PATH_MAX */
#define XCMD_VFS_MAX_SESSIONS    4     /* 绑定独立 VFS 的会话数，默认 4 */
#define XCMD_VFS_MAX_BACKENDS    4     /* 命名后端数量，默认 4 */
#define XCMD_VFS_BACKEND_NAME_MAX 16   /* 后端名缓冲，默认 16 */
#define XCMD_ENABLE_VFS_COMPLETE 1     /* 0 = 关闭 VFS 路径补全（省 code+BSS） */
#define XCMD_VFS_COMPLETE_MAX    4     /* 补全候选缓冲个数，默认 4 */
#define XCMD_VFS_COMPLETE_BUF_LEN 64   /* 每个补全候选长度，默认 64 */
#define XCMD_ENABLE_VFS_CMD_BASIC  1   /* ls/cd/pwd/cat/stat/mount/umount/df */
#define XCMD_ENABLE_VFS_CMD_MODIFY 1   /* mkdir/rm/touch */
#define XCMD_ENABLE_VFS_CMD_COPY   0   /* cp/mv，默认关闭 */

/* 可选：device debug 扩展（extensions/debug_cmds，需显式注册） */
#define XCMD_ENABLE_DEBUG_MEM_READ  1  /* md */
#define XCMD_ENABLE_DEBUG_MEM_WRITE 0  /* mw，默认关闭，量产不建议开启 */
#define XCMD_ENABLE_DEBUG_HEXDUMP   1  /* hexdump，XCMD_USE_VFS 时默认开启 */
#define XCMD_ENABLE_DEBUG_EXEC      0  /* exec <addr> [a0..a3]，默认关闭，仅调试 */
#define XCMD_DEBUG_MD_DEFAULT_LEN   16
#define XCMD_DEBUG_MD_MAX_LEN       256

/* 可选：日志环形缓冲扩展（extensions/log，需显式注册） */
#define XCMD_LOG_BUF_SIZE           512
/* #define XCMD_LOG_ENTER_CRITICAL() ... */  /* 可选临界区钩子 */
/* #define XCMD_LOG_EXIT_CRITICAL()  ... */

/* 可选：XMODEM-CRC 文件传输扩展（extensions/xfer，需 VFS，需显式注册） */
#define XCMD_ENABLE_XFER_RX         1  /* rx <path> [size] */
#define XCMD_ENABLE_XFER_TX         1  /* tx <path> */
/* #define XCMD_XFER_GET_TICK_MS() ... */ /* 可选平台毫秒 tick；默认轮询超时 */

/* 可选：FatFS 体积 profile（需要 FatFS 后端时） */
#define XCMD_FATFS_PROFILE       0     /* 0=tiny 8.3; 1=ASCII LFN; 2=中文 CP936 LFN */
```

### min profile + Python 行编辑

`min` profile 默认只提供 `xcmd_session_exec()`，不接收交互输入。若想在
没有行编辑器的最小固件上也获得类 Linux 的输入体验，可启用极简收行：

```c
#define XCMD_ENABLE_INTERACTIVE 0
#define XCMD_ENABLE_LINE_INPUT  1   /* 只累积到 CR/LF 再执行，不 echo/prompt/编辑 */
```

固件只增加一个固定行缓冲和极简收行路径，不链接 key/UTF-8/line editor。
`version` 会输出机器可读的能力行，PC 端工具据此自动切换行为：

```text
xcmd 2.0.0-rc2
caps: input=line interactive=0 utf8=0 history=0 completion=0 line_max=64 param_max=8
```

- `input=editor`：完整固件，PC 工具透明透传，保留 MCU 行编辑；
- `input=line`：PC 工具提供本地行编辑、历史、UTF-8、Tab 补全和 prompt；
- `input=none`：纯 `exec` 固件，提示用户开启 `XCMD_ENABLE_LINE_INPUT`。

---

## Python 辅助串口工具（`tools/`）

复杂的终端交互、日志、监控、符号表和文件传输放在主机侧脚本/工具里，
固件只需按需启用小的可选扩展：

```bash
python3 -m pip install -e tools
xcmd-tool term /dev/ttyUSB0 -b 115200 --elf build/firmware.elf
xcmd-tool monitor /dev/ttyUSB0 --match 'panic|assert' --log-dir xcmd-logs
xcmd-tool log view xcmd-logs/session-*.log --grep panic
xcmd-tool symbols build/firmware.elf -o build/firmware.symbols.json
```

功能与本地命令（终端内按 `Ctrl-]` 进入 `xcmd> `）：

- 自动探测 `caps:` 选择 `editor` / `line` 模式，可 `--mode` 手动覆盖；
- 会话日志保存（`.log` + `.raw`）、日志查看/检索、后台规则监控；
- `put` / `get`：基于固件 `extensions/xfer/` 的 XMODEM-CRC 文件传输（需 VFS）；
- `call` / 脚本 API：按 ELF/JSON 符号表调用固件函数（需 `debug_cmds` 的
  `XCMD_ENABLE_DEBUG_EXEC=1`，仅调试固件开启）：
  ```c
  #include "xcmd_xfer.h"
  #include "xcmd_debug_cmds.h"
  xcmd_xfer_register_cmds();       /* rx <path> [size] / tx <path> */
  xcmd_debug_cmds_register();      /* 配置 DEBUG_EXEC=1 时含 exec <addr> [a0..a3] */
  ```
- 详细用法、脚本 API 与注意事项见 [`tools/README.md`](tools/README.md)。

---

### 最小资源设备调试 profile

对资源受限、以设备调试为目标的 MCU，可把核心与 VFS 配置收紧为：

```c
#define XCMD_LINE_MAX_LENGTH        64
#define XCMD_HISTORY_MAX_NUM        4
#define XCMD_PARAM_MAX_NUM          8
#define XCMD_PROMPT_MAX_LENGTH      16
#define XCMD_LE_COMPLETION_MAX_NUM  4
#define XCMD_ENABLE_UTF8            0
#define XCMD_CMD_MAX_NUM            24
#define XCMD_ENABLE_LOGO            0

#define XCMD_VFS_MAX_MOUNTS         2
#define XCMD_VFS_MAX_OPEN_FILES     4
#define XCMD_VFS_PATH_MAX           64
#define XCMD_VFS_NAME_MAX           64
#define XCMD_VFS_MAX_SESSIONS       1
#define XCMD_VFS_MAX_BACKENDS       3
#define XCMD_ENABLE_VFS_COMPLETE    0  /* 或保留 4 x 64 B */
#define XCMD_ENABLE_VFS_CMD_MODIFY  0
#define XCMD_ENABLE_VFS_CMD_COPY    0
```

该 profile 保留 `help/clear/echo/history/version` 与 VFS 基础命令
`ls/cd/pwd/cat/stat/mount/umount/df`，可再加 `md/hexdump` 和 `log`，适合 `/dev`、`/proc`、少量文件操作；
不需要文件系统时不要链接 FatFS。可直接参考 `example/device_debug/`。FatFS 默认 `XCMD_FATFS_PROFILE=0`（无 Unicode 码表，Flash 最小），
ASCII 长文件名用 `1`，中文长文件名 `2` 会引入约 176 KB 的 CP936 码表，请只在 Flash 充裕时使用。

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

### 参数解析小工具

命令仍保持标准签名 `int cmd(int argc, char *argv[])`，内部可直接使用 `xcmd_arg`：

```c
static int cmd_md(int argc, char *argv[])
{
    uintptr_t addr;
    uint32_t len = 16;
    uint8_t show_all = 0;
    int pos = 1;
    const xcmd_opt_t opts[] = {
        {'a', XCMD_ARG_FLAG, &show_all},
    };

    xcmd_opt_status_t st;
    if (xcmd_opt_parse(argc, argv, opts, 1, &pos, &st) != XCMD_OPT_OK) {
        xcmd_session_print_current("Usage: md <addr> [len]\r\n");
        return -1;
    }
    if (xcmd_arg_addr(argv[1], &addr) != 0) { /* 支持 0x... */ }
    if (argc > 2 && xcmd_arg_size(argv[2], &len) != 0) { /* 支持 1K/2M */ }
    return 0;
}
```

- `xcmd_arg_u32` / `xcmd_arg_i32` / `xcmd_arg_size` / `xcmd_arg_addr` / `xcmd_arg_bool`：
  全部零分配，支持 `0x` 十六进制，size 支持 `K/M/G` 后缀。
- `xcmd_opt_parse()` 支持短选项、组合标志 `-al`、紧贴值 `-n10` / `-s=abc`、`--` 结束选项：
  ```c
  static const xcmd_opt_t opts[] = { {'a', XCMD_ARG_FLAG, &flag}, ... };
  ```
  解析器本身不打印，返回 `XCMD_OPT_ERR_*` 并通过 `xcmd_opt_status_t` 给出出错选项/值，
  命令可据此输出更精确的错误与 Usage。注意 `-h` 已被内置的 `cmd -h` 帮助约定占用，选项设计请避开。
- 子命令分发：
  ```c
  static const xcmd_subcmd_t subs[] = {
      {"get", cmd_get, "get value"},
      {"set", cmd_set, "set value"},
  };
  int cmd_log(int argc, char *argv[]) {
      return xcmd_subcmd_dispatch(argc, argv, subs, 2);
  }
  ```
  选中后以 `(argc - 1, argv + 1)` 调用子命令处理函数；无参数时打印用法表。
- 可选调试扩展用法：
  ```c
  #include "xcmd_debug_cmds.h"
  xcmd_debug_cmds_register();
  ```
  `md [-w] <addr> [len]`；`mw [-b|-s|-w] <addr> <val>`（`-b` 8 位、`-s` 16 位、`-w` 32 位，
  默认 32 位；未对齐地址会拒绝；`mw` 默认关闭）；`hexdump <file> [len]`。
- 可选日志扩展：
  ```c
  #include "xcmd_log.h"
  xcmd_log_init();
  xcmd_log_register_cmds();  /* log / log -c */
  xcmd_log_puts("boot\r\n");
  ```

### 命令开发约定

- 返回 `0` 表示成功，返回 `-1` 表示失败；失败时打印一行可读错误。
- `help` 字符串直接写完整 Usage（例如 `"md [-w] <addr> [len] - dump memory"`）。
- `-h` / `?` 由 session 保留为帮助；不要把它们用作真实选项。
- `echo -n` 在重定向/脚本输出中精确省略换行（例如 `echo -n 1 > /dev/led`）；
  交互终端为保证提示符显示仍会换行。
- 命令内不要调用阻塞式平台 API；长时间操作需自行考虑看门狗。
- 平台相关命令（`reboot`、寄存器/GPIO、RTOS 任务）放示例或扩展，不放进核心。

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
extensions/ex_cmds/ 可选 run 命令扩展
extensions/debug_cmds/ 可选 md / mw / hexdump 调试命令
extensions/log/     可选 ring buffer 日志与 log 命令
extensions/xfer/    可选 XMODEM-CRC 文件传输 rx/tx（依赖 VFS）
example/linux/demo/ Linux 示例命令（demo test/ex_list/net_cmds，不进入核心库）
tools/              Python 终端/日志/监控/符号表/文件传输辅助工具与测试
example/minimal/    两个回调的最小移植示例
example/linux_min/  核心-only Linux shell（无 VFS）
example/linux/      完整 Linux 示例（VFS + 扩展）
example/device_debug/ 最小设备调试 profile（/dev + /proc，无 FatFS）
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
| 特性裁剪编译矩阵 | `make check-matrix` |
| 最小示例 | `make example-minimal` |
| `min` profile 体积 | `make min-size` |
| Linux 核心-only shell | `make example-linux-min` |
| Linux 完整示例（VFS） | `make example-linux` |
| 设备调试最小 profile | `make example-device-debug` |
| 设备调试 profile 体积 | `make device-debug-size` |
| ARM 交叉编译检查 | `make arm-core` |
| ARM32/64 QEMU 测试 | `make qemu-test` |
| ESP-IDF QEMU 运行验证 | `make verify-esp-idf` |
| Arduino simavr 运行验证 | `make verify-arduino` |
| FreeRTOS POSIX 运行验证 | `make verify-freertos` |
| RT-Thread Linux simulator 运行验证 | `make verify-rt-thread` |
| 全部运行验证 | `make verify-all` |
| 体积报告 | `make size` |
| 体积预算检查 | `make size-budget` |
| Python 工具测试 + C 夹具 | `make tools-test` |
| Linux 示例符号表 JSON | `make symbols` |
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
| `min` profile | ~14 KB（`make min-size`，含内置格式化器，无 gc） | host |
| `shell` profile | ~18.4 KB（gc） | 含 `.eh_frame`，不是 MCU Flash |
| 完整 Linux `xcmder` | ~90 KB `.text` + ~175 KB `.rodata` + ~190 KB `.bss` | `-O0`，含 VFS/FatFS/128 KB RAM disk |

> 统一口径：MCU 表是裸机链接，不含 libc、启动文件、VFS/FatFS；host 表含 `.eh_frame` 和 64 位指针，不能当作 MCU Flash。实际 MCU 还要加 newlib/avr-libc 的格式化代码。
> `make size` 目前输出的是对象 text（约 19 KB），不是链接后数字。
> Arduino IDE 默认启用 LTO，Flash 会略低于裸机 avr-gcc 数字；RAM 口径一致。
> 完整 Linux 数字随 FatFS 配置（LFN/Unicode 表）变化较大，仅作参考。
> 2.0 现默认使用内置轻量格式化器；若项目已链接 libc printf，可设 `XCMD_USE_LIBC_PRINTF=1` 回退。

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

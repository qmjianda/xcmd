# xcmd

xcmd 是面向单片机（MCU）的轻量命令行工具：**零动态分配、两个回调即可移植、显式命令注册、类 Linux 行编辑**，VFS 作为可选扩展。

> **当前分支状态（2.0.0-rc1）**
> 1.x 的 `xcmd_init` / `xcmd_task` / `xcmd_key_register` / `XCMD_EXPORT_CMD` 已删除。
> 当前可用：UTF-8 行编辑（中文输入/删除/左右/Home/End/历史）、Tab 补全、显式命令注册、可选 VFS。
> VFS 仍是实验性扩展；核心不依赖它。

---

## 特性

- **移植简单**：实现 `get_char` / `put_char` 两个回调即可。
- **类 Linux 行编辑**：左右、Home/End、退格、Delete、历史、Tab 补全、自定义提示符。
- **UTF-8**：中文输入/删除/光标移动/历史/提示符宽度；`XCMD_ENABLE_UTF8=0` 可退回 ASCII。
- **显式命令注册**：`xcmd_cmd_register()`，重复注册返回错误，不依赖链接段导出。
- **零动态分配**：核心不使用 `malloc/free`。
- **VFS 可选**：`ls/cd/cat/mkdir/rm/mv/df` 等命令在 `extensions/vfs`，核心不引用。
- **可裁剪**：`XCMD_ENABLE_INTERACTIVE=0` 得到无行编辑的 `min` profile（约 8.7 KB）；VFS 可选不链接。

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
- 2.0 没有运行期按键注册；按键表在 `src/xcmd_line_editor.c` 中维护。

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
example/linux/      完整 Linux 示例（VFS + 扩展）
example/esp_idf/    ESP-IDF 示例
example/stm32/      STM32 MDK/QEMU 示例
tests/              host 测试
doc/                迭代计划、复核报告、架构模型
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
| 体积报告 | `make size` |
| 清理 | `make clean` |

平台：

| 平台 | 目录 | 说明 |
|---|---|---|
| Linux | `example/linux/` | 已验证 |
| Arduino | `example/arduino/` | 已迁移到 2.0 API，未纳入 CI |
| ESP-IDF | `example/esp_idf/` | 已迁移，未纳入 CI |
| STM32 QEMU | `example/stm32/qemu/` | 已迁移，未纳入 CI |
| STM32 MDK | `example/stm32/MDK/` | 已迁移，需 Keil 工程验证 |

---

## 体积（host 参考）

| 配置 | text | 说明 |
|---|---:|---|
| `min` profile（无行编辑/UTF-8），`-Os` | ~8.7 KB（链接后） | `make min-size` |
| `shell` profile（key/UTF-8/历史），`-Os` | ~18.8 KB（链接后） | 不含 VFS/FatFS |
| 完整 Linux `xcmder` | ~90.6 KB `.text` + 180 KB `.rodata` | 含 VFS/FatFS/128 KB RAM disk |

MCU 上的实际数字取决于编译器、libc 格式化实现和 FatFS 配置（LFN 是体积大头）。

---

## 文档

- [`doc/migration-1.x-to-2.0.md`](doc/migration-1.x-to-2.0.md) - 1.x → 2.0 迁移说明
- [`CHANGELOG.md`](CHANGELOG.md) - 2.0.0-rc1 变更记录
- [`doc/release-2.0.0-rc1.md`](doc/release-2.0.0-rc1.md) - 发布清单与 Issue/PR 回复草稿
- [`doc/architecture-model.md`](doc/architecture-model.md) - 五边界架构、接口草图、profile、删除测试
- [`doc/iteration-review-2026-11.md`](doc/iteration-review-2026-11.md) - 现状复核与 MVP 迭代计划
- [`doc/iteration-plan.md`](doc/iteration-plan.md) - 原始 2.0 迭代方案

---

## 许可证

MIT，见 [`LICENSE`](LICENSE)。

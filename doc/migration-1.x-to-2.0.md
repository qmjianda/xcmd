# xcmd 1.x → 2.0 迁移说明

> 适用版本：`2.0.0-rc1`
> 2.0 是破坏性版本：旧的 `xcmd_init` / `xcmd_task` / `xcmd_key_register` / `XCMD_EXPORT_CMD` 已删除。

---

## 1. 快速对照

| 1.x | 2.0 |
|---|---|
| `xcmd_init(get_char, put_char)` | `xcmd_session_init_simple(&shell, get_char, put_char, term_ops)` |
| `xcmd_task()` | `xcmd_session_task(&shell)` |
| `xcmd_print(...)` | `xcmd_session_print(&shell, ...)` |
| `xcmd_cmd_register(cmds, n)` | 同名，参数为 `const xcmd_cmd_t *` |
| `XCMD_EXPORT_CMD(...)` | 删除；改用显式 `xcmd_cmd_register()` |
| `xcmd_key_register(keys, n)` | 删除；按键由 `xcmd_key` + `xcmd_keymap` 处理 |
| `XCMD_EXPORT_KEY(...)` | 删除 |
| `xcmd_config.h` / `xcmd_confg.h` | `xcmd_confg.h` + `XCMD_CONFG_FILE` |
| `XCMD_LE_LINE_MAX_LEN` | `XCMD_LINE_MAX_LENGTH`（旧名保留为别名） |
| `XCMD_LE_HISTORY_MAX_NUM` | `XCMD_HISTORY_MAX_NUM`（旧名保留为别名） |

---

## 2. 最小移植

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"

static xcmd_session_t shell;

int uart_get_char(uint8_t *ch)
{
    /* >0 = read, 0 = no data, <0 = error */
    return 0;
}

int uart_put_char(uint8_t ch)
{
    /* <0 = error, >=0 = sent */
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

- 终端不支持 ANSI：用 `xcmd_term_get_dumb_ops()`。
- 需要多路 IO/重定向：用 `xcmd_session_init_full()` 传 `xcmd_io_t`。

---

## 3. 配置

2.0 不再依赖“配置文件自己定义 `XCMD_CONFG_H`”的循环判断。必须让核心显式看到配置：

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"
```

或构建时：

```make
CFLAGS += -DXCMD_CONFG_FILE='"xcmd_confg.h"'
```

GCC 工具链在配置文件位于 include path 时会用 `__has_include` 自动包含；Keil/ARMCC 等请全局定义 `XCMD_CONFG_FILE`。

常用宏：

```c
#define XCMD_LINE_MAX_LENGTH     128
#define XCMD_HISTORY_MAX_NUM     16
#define XCMD_PARAM_MAX_NUM       8
#define XCMD_PROMPT_MAX_LENGTH   32
#define XCMD_CMD_MAX_NUM         32
#define XCMD_ENABLE_INTERACTIVE  1
#define XCMD_ENABLE_UTF8         1
```

- `XCMD_ENABLE_INTERACTIVE=0`：无行编辑/历史/UTF-8 的 `min` profile，只支持 `exec`。
- `XCMD_ENABLE_UTF8=0`：ASCII-only 行编辑，节省 ROM。
- `XCMD_HISTORY_MAX_NUM=0`：关闭历史。

---

## 4. 命令注册

1.x 的 `XCMD_EXPORT_CMD` 依赖链接段，已被删除。2.0 使用显式注册：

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

xcmd_cmd_register(cmds, sizeof(cmds) / sizeof(cmds[0]));
```

- 命令表可以是 `static const`，注册表只保存指针。
- 重复注册同名命令返回 `-1`，不会形成环。
- 容量由 `XCMD_CMD_MAX_NUM` 控制（默认 32）。
- `help` 只列一级命令；`help <cmd>` 与 `cmd ?` 输出帮助。

---

## 5. 按键与 UTF-8

- 1.x 的运行期按键注册已删除。
- 2.0 由 `xcmd_key_decode()` 把字节流解码为 `xcmd_key_event_t`，由 `xcmd_keymap` 映射为编辑动作。
- 默认键位：方向键、Home/End、Delete、Ctrl+A/E/K/U/C/L、Ctrl+Left/Right。
- UTF-8 已支持：中文输入/删除/左右/历史/提示符宽度。
- `XCMD_ENABLE_UTF8=0` 可退回逐字节 ASCII 行为。
- 非法 UTF-8/转义序列会被丢弃，不会写入半个字符。

---

## 6. VFS

VFS 仍是可选扩展，核心不引用 `extensions/`：

```c
xcmd_session_t shell;
xcmd_session_init_simple(...);
xcmd_vfs_cmds_init();
xcmd_vfs_t *vfs = xcmd_vfs_get_global();
xcmd_vfs_mount(vfs, "/", &backend_ops, backend_data, 0);
xcmd_vfs_register_cmds(&shell);   /* 注册命令 + redirect hook */
```

2.0 已修：

- `rm -r` 真递归
- `/dev` 目录句柄初始化
- 根路径补全 `/foo` 越界
- 补全后旧文本残留
- redirect 注册时机
- `ls` 在 dumb 终端不再输出 ANSI 颜色
- `cp`/redirect 使用 `TRUNCATE`，避免旧文件尾部残留

已知限制：VFS 仍是实验性；`cat`/`cp` 使用固定栈缓冲；单 VFS 全局实例。

---

## 7. 已知限制（2.0.0-rc1）

- 单会话主循环；`g_current_session` 仍是全局。
- 无 Telnet、权限、变量、命令树、日志安全打印（2.1 候选）。
- 5 个 MCU 示例已迁移源码/工程文件，但未全部进入 CI 交叉编译；Linux 与 ARM core 已进 CI。
- `min` profile 只支持 `exec`，没有交互输入。

---

## 8. 构建与验证

```bash
make test
make sanitize
make example-linux-min
make example-linux
make min-size
make arm-core
```

版本：`2.0.0-rc1`。

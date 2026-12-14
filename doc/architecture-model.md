# xcmd 2.0 架构模型：五个边界

> 状态：设计稿（2026-11-29）
> 关联：[`doc/iteration-plan.md`](iteration-plan.md)、[`doc/iteration-review-2026-11.md`](iteration-review-2026-11.md)
> 目标：把“可替换 / 可插拔 / 可裁剪”从口号变成**可执行的边界、接口和删除测试**。

---

## 0. 一句话

> **一个稳定内核 + 输入 / 输出 / 传输三条流水线 + 可选服务。**
> 内核不依赖任何可选模块；输入层不知道命令；服务层只依赖内核，不反向污染。

---

## 1. 设计目标与非目标

### 1.1 目标

1. **内核稳定**：命令作者只依赖 `xcmd_cmd.h` + `xcmd_session.h`，不需要知道 key/lineeditor/VFS。
2. **输入可替换**：key 解码、键映射、行编辑可以独立替换；UTF-8 只影响输入层。
3. **输出可退化**：ANSI / dumb / 自定义终端不影响内核。
4. **传输可替换**：UART / USB CDC / Telnet / RTT 都只是 `xcmd_io_t` 适配器。
5. **服务可裁剪**：VFS、logging、Telnet 不链接就零成本。
6. **零动态分配**：核心不使用 `malloc/free`。
7. **可测试**：parser、key decoder、line editor、session、VFS 都能脱离硬件单测。
8. **MCU 友好**：命令表可 `const` 放 flash；RAM 预算可预测；不用“每个模块一张虚表”。

### 1.2 非目标（2.0）

- 运行期插件 ABI（不做一个通用的 `dlopen` 式框架）。
- 完整命令树 / 参数类型系统。
- 多会话并发（设计上允许，2.0 文档明确单会话）。
- Telnet 实现（2.1 的 transport adapter）。
- 日志安全打印（2.1 的 output/service 能力）。
- 动态分配。
- GBK / 代码页转换。

---

## 2. 五个边界

### 2.1 总览

```text
                         app commands
                              │ 只依赖 cmd 契约
                              ▼
┌──────────────────────────────────────────────────────────────┐
│                         kernel                               │
│  session：状态机 / dispatch / prompt / print / current       │
│  parser：纯函数 argv                                         │
│  cmd：契约 + 注册表 + 查找                                   │
│  hook：PRE_EXEC / POST_EXEC（可选）                          │
└───────────┬───────────────────────────────┬──────────────────┘
            │ 调用                           │ 调用
            ▼                               ▼
┌───────────────────────────┐     ┌───────────────────────────┐
│        input              │     │        output             │
│  key_decode               │     │  term (ansi / dumb)       │
│  keymap                   │     │  term ops / 字符输出       │
│  line_editor              │     └─────────────┬─────────────┘
│  history / completion     │                   │
└─────────────┬─────────────┘                   │
              │                                 │
              └──────────────┬──────────────────┘
                             ▼
                  ┌───────────────────────────┐
                  │        transport          │
                  │  xcmd_io_t                │
                  │  UART / USB / Telnet      │
                  └───────────────────────────┘

service (vfs / logging / telnet)
        │ 依赖 kernel 与 transport
        ▼
      kernel
```

### 2.2 边界职责

| 边界 | 负责 | 不负责 | 可裁剪 | 替换方式 |
|---|---|---|---|---|
| **kernel** | session 状态、parser、cmd 注册/分发、prompt、print 格式化、hook | key 解码、行编辑、VFS、字节传输 | 否 | 稳定契约，不替换 |
| **input** | 字节→key 事件、键映射、缓冲区/光标、历史、补全 | 命令查找、argv 解析、输出转义序列 | 是 | 编译期选择 + 小接口 |
| **output** | term ops、ANSI/dumb、字符输出 | 编辑逻辑、命令逻辑、格式化 | term 可退化为 dumb | `xcmd_term_ops_t` |
| **transport** | 字节 read/write/flush/readable | 行组装、解析、命令 | 否（至少一个） | `xcmd_io_t` 函数指针 |
| **service** | VFS、logging、Telnet、redirect | 内核状态 | 是 | 适配器 + hook/命令注册 |

> **output 只负责交互终端的渲染**（echo / prompt / 光标）；命令输出由 kernel 的 `print` 写 `session->out`。两者在 redirect 时会指向不同目标。

原始五项到五个边界的映射：

| 你的模块 | 归属 | 说明 |
|---|---|---|
| `key` | **input** | 拆成 `key_decode` + `keymap` |
| `lineeditor` | **input** | 消费 key 事件；可裁剪 |
| `parser` | **kernel** | 纯函数，不依赖 session/cmd |
| `cmd` | **kernel** | 契约 + 注册表；dispatch 归 session |
| `vfs` | **service** | 不链接即零成本 |
| （原清单未列）`session` | **kernel** | 稳定状态机 |
| （原清单未列）`io/term` | **transport/output** | 两个最重要的端口 |

### 2.3 依赖规则（DAG）

允许：

```text
kernel   → input(可选), output, transport, cmd, parser
input    → transport, output
output   → transport
service  → kernel, transport, output
app      → kernel（cmd 契约 + print）
```

禁止：

| 禁止的依赖 | 原因 |
|---|---|
| `input` → `xcmd_cmd.h` / `xcmd_session.h` | 输入层只产出一行文本，不知道命令 |
| `parser` → `xcmd_session.h` / `xcmd_cmd.h` | parser 必须是纯函数 |
| `kernel` → `extensions/` | 内核不能引用任何服务 |
| `output` → `xcmd_cmd.h` | 输出层不参与命令分发 |
| `transport` → `xcmd_session.h` / `xcmd_cmd.h` / `xcmd_term.h` | 传输层只认字节 |
| `service` → 反向修改内核状态 | 服务通过 hook/命令注册扩展 |

**最重要的两条：**

1. **input 不依赖 kernel**。行编辑器只返回“用户提交了一行”，由 session 去解析/分发。这样 line editor 可以脱离 session 单测。
2. **kernel 不依赖 service**。VFS/redirect/logging 通过 hook 和命令注册接入；内核只提供 hook 点和 `print`。

---

## 3. 目录与文件布局

```text
inc/
  xcmd.h                  # 伞头文件，按 profile 包含
  xcmd_default_confg.h    # 默认配置 + profile 推导（保留现名）
  xcmd_types.h            # 错误码、基础类型
  xcmd_io.h               # transport 端口 + simple io
  xcmd_term.h             # output 端口
  xcmd_cmd.h              # 命令契约 + 注册表
  xcmd_parser.h           # 纯函数 parser
  xcmd_session.h          # kernel：session / exec / task / print
  xcmd_hook.h             # PRE_EXEC / POST_EXEC 事件
  xcmd_key.h              # key 事件 + decoder + keymap
  xcmd_utf8.h             # UTF-8 增量解码 + 显示宽度（可裁剪）
  xcmd_line_editor.h      # input：行编辑
  xcmd_complete.h         # 补全请求/回调类型
src/
  xcmd_session.c
  xcmd_parser.c
  xcmd_cmd.c
  xcmd_io.c               # io helpers + simple io
  xcmd_term.c
  xcmd_term_ansi.c
  xcmd_term_dumb.c
  xcmd_key.c              # decoder
  xcmd_keymap.c           # 默认键映射表
  xcmd_utf8.c             # 可选：UTF-8 解码/宽度
  xcmd_line_editor.c
  xcmd_history.c          # 可选；也可并入 line editor
  xcmd_default_cmds.c     # help / clear
extensions/
  vfs/                    # 独立库，核心不引用
  debug_cmds/             # 可选 md / mw / hexdump / exec
  log/                    # 可选静态环形日志
  xfer/                   # 可选 XMODEM-CRC rx / tx（依赖 VFS）
  logging/                # 2.1
  telnet/                 # 2.1
tools/
  xcmd_tool/              # 主机侧 Python 工具（终端/日志/监控/符号/传输）
example/
  linux/                  # 完整可运行（VFS 可选）
  linux_min/              # core-only profile 演示
  minimal/                # 两回调移植骨架
  min_exec/               # min profile 演示
  arduino/                # Arduino Serial 适配片段
  esp_idf/                # ESP-IDF UART 适配片段
  stm32/                  # STM32 SPL/HAL 适配片段（不含厂商库）
  freertos/               # FreeRTOS 队列适配片段
  rt-thread/              # RT-Thread 设备适配片段
tests/
  test_main.c
  test_parser.c
  test_key.c
  test_line_editor.c
  test_cmd.c
  test_session.c
  test_utf8.c
  test_vfs.c
  mock_io.h
  test.h
scripts/
  check_layering.sh       # grep 禁止依赖
  check_symbols.sh        # 公共符号清单
  size_report.sh
```

> `xcmd_default_confg.h` 保留现名，避免再制造一次迁移成本；用户配置仍是 `xcmd_confg.h`，通过 `XCMD_CONFG_FILE` 显式包含。

---

## 4. 公共 API 设计

### 4.1 错误码

```c
typedef enum {
    XCMD_OK        =  0,
    XCMD_ERR       = -1,
    XCMD_ERR_ARG   = -2,   /* 参数非法/过多 */
    XCMD_ERR_NO_CMD= -3,   /* 命令不存在 */
    XCMD_ERR_FULL  = -4,   /* 注册表/缓冲满 */
    XCMD_ERR_EXIST = -5,   /* 重复注册 */
    XCMD_ERR_IO    = -6,
    XCMD_ERR_PARSE = -7,   /* 引号/转义未闭合 */
    XCMD_ERR_AGAIN = -8,   /* 暂无数据 */
} xcmd_err_t;
```

### 4.2 transport：`xcmd_io`

保持现有 `xcmd_io_t`，补一个“两个回调”的简单适配器。

```c
typedef struct xcmd_io xcmd_io_t;

typedef int (*xcmd_io_read_fn)(xcmd_io_t *io, void *buf, size_t len);
typedef int (*xcmd_io_write_fn)(xcmd_io_t *io, const void *buf, size_t len);
typedef int (*xcmd_io_flush_fn)(xcmd_io_t *io);
typedef int (*xcmd_io_close_fn)(xcmd_io_t *io);
typedef int (*xcmd_io_readable_fn)(xcmd_io_t *io);

struct xcmd_io {
    xcmd_io_read_fn     read;
    xcmd_io_write_fn    write;
    xcmd_io_flush_fn    flush;
    xcmd_io_close_fn    close;
    xcmd_io_readable_fn readable;
    void               *user_data;
};

typedef struct {
    xcmd_io_t io;
    int (*get_char)(uint8_t *ch);
    int (*put_char)(uint8_t ch);
} xcmd_io_simple_t;

int xcmd_io_simple_init(xcmd_io_simple_t *sio,
                        int (*get_char)(uint8_t *ch),
                        int (*put_char)(uint8_t ch));
```

> `io` 必须是 `xcmd_io_simple_t` 的第一个成员；读写回调用 `(xcmd_io_simple_t *)io` 取回 `get_char/put_char`，不需要额外的 `user_data`。

契约：

| 回调 | 返回值 | 说明 |
|---|---|---|
| `read` | `>0` 字节数；`0` 暂无数据；`<0` 错误 | 行编辑器每次只读 1 字节，但 VFS/copy 可能读多字节 |
| `write` | 写入字节数；`<0` 错误 | 阻塞实现必须写完整；非阻塞实现可返回部分 |
| `flush` | `0` / `<0` | 可为 NULL |
| `close` | `0` / `<0` | 可为 NULL |
| `readable` | `>0` 可读；`0` 不可读 | 可为 NULL；NULL 视为“可读” |

### 4.3 output：`xcmd_term`

```c
typedef struct {
    void (*clear_line)(xcmd_term_t *term);
    void (*clear_to_eol)(xcmd_term_t *term);
    void (*cursor_left)(xcmd_term_t *term, uint16_t n);
    void (*cursor_right)(xcmd_term_t *term, uint16_t n);
    void (*cursor_set)(xcmd_term_t *term, uint16_t pos);
    void (*insert_chars)(xcmd_term_t *term, uint16_t n);
    void (*delete_chars)(xcmd_term_t *term, uint16_t n);
} xcmd_term_ops_t;

typedef enum {
    XCMD_TERM_CAP_ANSI = 1u << 0,
    XCMD_TERM_CAP_WIDE = 1u << 1,
} xcmd_term_caps_t;

struct xcmd_term {
    const xcmd_term_ops_t *ops;
    xcmd_io_t *io;
    uint16_t width;   /* 0 = 未知 */
    uint16_t caps;
};

int xcmd_term_init(xcmd_term_t *term, const xcmd_term_ops_t *ops);
void xcmd_term_set_io(xcmd_term_t *term, xcmd_io_t *io);
const xcmd_term_ops_t *xcmd_term_get_ansi_ops(void);
const xcmd_term_ops_t *xcmd_term_get_dumb_ops(void);
void xcmd_term_put_str(xcmd_term_t *term, const char *str);
```

规则：

- **print 格式化在 session（kernel）**；term 只负责渲染/能力查询。
- line editor **不直接写 ANSI**，只调用 term ops。
- dumb term 的 ops 全为 NULL；line editor 走“整行重绘”回退。
- `term.caps` 用于 `ls` 颜色、宽字符判断；不要靠比较 ops 指针。

### 4.4 命令契约与注册表：`xcmd_cmd`

```c
typedef int (*xcmd_cmd_fn)(int argc, char *argv[]);

typedef struct {
    const char *line;      /* 当前整行，只读 */
    uint16_t cursor;       /* 字节偏移 */
    const char *word;      /* 当前词，不一定以 '\0' 结尾 */
    uint16_t word_len;     /* 当前词长度 */
    int word_index;        /* 0 = 命令名；1 = 第一个参数 */
} xcmd_complete_req_t;

typedef int (*xcmd_complete_fn)(const xcmd_complete_req_t *req,
                                const char *matches[],
                                int max,
                                void *user_data);

typedef struct {
    const char *name;
    xcmd_cmd_fn func;
    const char *help;      /* 一行帮助，help 列表用 */
    const char *usage;     /* 可选；NULL 时用 help */
    xcmd_complete_fn complete;
    void *complete_user;
} xcmd_cmd_t;

int xcmd_cmd_register(const xcmd_cmd_t *cmds, int count);
const xcmd_cmd_t *xcmd_cmd_find(const char *name);
const xcmd_cmd_t *xcmd_cmd_first(void);
const xcmd_cmd_t *xcmd_cmd_next(const xcmd_cmd_t *cmd);
int xcmd_cmd_count(void);

#define XCMD_CMD_FOR_EACH(cmd) \
    for ((cmd) = xcmd_cmd_first(); (cmd); (cmd) = xcmd_cmd_next(cmd))
```

规则：

- 命令表可以 `static const`，放 flash。
- `xcmd_cmd_register()` 不改调用者数组，不写 `next`。
- 重名返回 `XCMD_ERR_EXIST`；满返回 `XCMD_ERR_FULL`。
- 注册表用 `const xcmd_cmd_t *g_cmds[XCMD_CMD_MAX_NUM]`，RAM 成本 4 B/命令。
- 2.0 可以只提供“注册后不可删”，减少复杂度；`xcmd_cmd_unregister()` 留到 2.1 再评估。

**分发属于 session，不属于 cmd。** `help`、未知命令、`cmd ?`、返回码、换行策略都在 `session_dispatch()`。

### 4.5 解析器：`xcmd_parser`（纯函数）

```c
int xcmd_parse_argv(char *line, char *argv[], int max);
```

返回：

- `>=0`：argc。
- `XCMD_ERR_PARSE`：引号/转义未闭合。
- `XCMD_ERR_ARG`：参数超过 `max`。

规则：

- 跳过空格/Tab。
- 支持 `"..."`、`\"`、`\\`、`\ `；`""` 产生空参数。
- 原地压缩；会修改 `line`。
- 不分配内存。
- 不依赖 session/cmd，可独立单测。

### 4.6 输入：`xcmd_key`

```c
typedef enum {
    XCMD_KEY_NONE = 0,
    XCMD_KEY_CHAR,
    XCMD_KEY_ENTER,
    XCMD_KEY_TAB,
    XCMD_KEY_BACKSPACE,
    XCMD_KEY_DELETE,
    XCMD_KEY_LEFT,
    XCMD_KEY_RIGHT,
    XCMD_KEY_UP,
    XCMD_KEY_DOWN,
    XCMD_KEY_HOME,
    XCMD_KEY_END,
    XCMD_KEY_INSERT,
    XCMD_KEY_PAGE_UP,
    XCMD_KEY_PAGE_DOWN,
    XCMD_KEY_ESC,
    XCMD_KEY_CTRL_A,
    XCMD_KEY_CTRL_C,
    XCMD_KEY_CTRL_E,
    XCMD_KEY_CTRL_K,
    XCMD_KEY_CTRL_L,
    XCMD_KEY_CTRL_U,
} xcmd_key_code_t;

typedef struct {
    xcmd_key_code_t code;
    uint32_t ch;       /* XCMD_KEY_CHAR 时的码点 */
    uint8_t mods;      /* 预留：ctrl/alt/shift */
} xcmd_key_event_t;

typedef struct {
    uint8_t state;
    uint8_t buf[XCMD_KEY_SEQ_MAX];  /* 建议 8 */
    uint8_t len;
} xcmd_key_decoder_t;

void xcmd_key_decoder_init(xcmd_key_decoder_t *dec);

/* 返回 1=有事件，0=需要更多字节，<0=非法序列 */
int xcmd_key_decode(xcmd_key_decoder_t *dec,
                    uint8_t byte,
                    xcmd_key_event_t *evt);
```

职责：

- ASCII 控制键 → 语义事件。
- ANSI CSI 序列（方向键、Home/End、Delete 等）→ 语义事件。
- UTF-8 多字节 → `XCMD_KEY_CHAR` + 码点。
- 非法序列 → 负值；line editor 决定丢 `?` 或忽略。

**不要**在 line editor 里再写一套 `escape_table`。

### 4.6.1 UTF-8 子模块：`xcmd_utf8`（可裁剪）

```c
typedef struct {
    uint8_t need;   /* 还差几个字节 */
    uint8_t len;
    uint32_t cp;
} xcmd_utf8_decoder_t;

/* 返回 1=完整码点，0=继续喂，<0=非法序列 */
int xcmd_utf8_feed(xcmd_utf8_decoder_t *dec, uint8_t byte, uint32_t *cp);

/* 返回消耗的字节数；<0 非法 */
int xcmd_utf8_decode(const char *s, uint32_t *cp);

/* 返回写入字节数；<0 空间不足 */
int xcmd_utf8_encode(uint32_t cp, char *buf, size_t len);

/* 0=组合字符，1=半角，2=全角/CJK */
int xcmd_utf8_width(uint32_t cp);

/* 返回前一个/后一个码点的起始偏移 */
int xcmd_utf8_prev(const char *buf, int pos);
int xcmd_utf8_next(const char *buf, int len, int pos);
```

- `xcmd_key_decode` 内部用 `xcmd_utf8_feed` 累积多字节，完整后发 `XCMD_KEY_CHAR`。
- line editor 用 `xcmd_utf8_width` 计算显示列，用 `prev/next` 移动光标。
- `XCMD_ENABLE_UTF8=0` 时：不链接 `xcmd_utf8.o`，decoder 把每个字节当 `CHAR`，宽度恒为 1。

### 4.7 键映射：`xcmd_keymap`

```c
typedef enum {
    XCMD_ACT_NONE = 0,
    XCMD_ACT_INSERT,
    XCMD_ACT_DELETE_PREV,
    XCMD_ACT_DELETE_NEXT,
    XCMD_ACT_LEFT,
    XCMD_ACT_RIGHT,
    XCMD_ACT_WORD_LEFT,
    XCMD_ACT_WORD_RIGHT,
    XCMD_ACT_HOME,
    XCMD_ACT_END,
    XCMD_ACT_HISTORY_PREV,
    XCMD_ACT_HISTORY_NEXT,
    XCMD_ACT_COMPLETE,
    XCMD_ACT_SUBMIT,
    XCMD_ACT_CANCEL,
    XCMD_ACT_CLEAR_SCREEN,
    XCMD_ACT_REDRAW,
} xcmd_edit_action_t;

typedef struct {
    uint8_t code;      /* xcmd_key_code_t */
    uint8_t mods;
    uint8_t action;    /* xcmd_edit_action_t */
} xcmd_keymap_entry_t;

extern const xcmd_keymap_entry_t xcmd_keymap_default[];
extern const uint16_t xcmd_keymap_default_count;

xcmd_edit_action_t xcmd_keymap_lookup(const xcmd_key_event_t *evt);
```

替换方式：

- 默认：编译期 `XCMD_KEYMAP_DEFAULT`。
- 自定义：提供自己的 `xcmd_keymap_default[]`，或 2.1 加 `xcmd_le_set_keymap()`。
- 2.0 不做运行期虚表；键映射是一张 const 表。

### 4.8 行编辑器：`xcmd_line_editor`

```c
typedef struct xcmd_line_editor xcmd_line_editor_t;

typedef enum {
    XCMD_LE_PENDING = 0,
    XCMD_LE_SUBMIT  = 1,
    XCMD_LE_CANCEL  = 2,
    XCMD_LE_ERROR   = -1,
} xcmd_le_result_t;

int xcmd_le_init(xcmd_line_editor_t *le, xcmd_term_t *term);
void xcmd_le_set_prompt(xcmd_line_editor_t *le, const char *prompt);
void xcmd_le_set_complete_cb(xcmd_line_editor_t *le,
                             xcmd_complete_fn cb,
                             void *user_data);

/* 测试/非字节源：直接喂语义事件 */
int xcmd_le_feed(xcmd_line_editor_t *le, const xcmd_key_event_t *evt);

/* 正常路径：从 in 读 1 字节，解码，喂事件；输出走 term->io */
int xcmd_le_poll(xcmd_line_editor_t *le, xcmd_io_t *in);

const char *xcmd_le_line(xcmd_line_editor_t *le);
uint16_t xcmd_le_length(xcmd_line_editor_t *le);
uint16_t xcmd_le_cursor(xcmd_line_editor_t *le);
void xcmd_le_clear(xcmd_line_editor_t *le);
void xcmd_le_redraw(xcmd_line_editor_t *le);
```

职责：

- 维护 `buffer`、`length`、`cursor`。
- 消费 key 事件，执行编辑动作。
- 历史、补全（可裁剪）。
- prompt 指针由 session 持有；`xcmd_le_set_prompt()` 只保存指针，不复制字符串。
- 通过 term 渲染，不直接写 ANSI。
- 提交时返回 `XCMD_LE_SUBMIT`，行内容通过 `xcmd_le_line()` 取。
- **echo/prompt 走 `term->io`（交互终端）**，不走 `session->out`；这样重定向时提示符不会被写进文件。

**不负责**：

- 命令查找。
- argv 解析。
- 命令执行。
- 会话状态。

补全回调：

```c
int session_complete(const xcmd_complete_req_t *req,
                     const char *matches[], int max, void *user);
```

- `word_index == 0` → 命令名补全（`xcmd_complete_default`）。
- `word_index >= 1` → 查 `req->line` 的第一个词，找 `cmd->complete`；找不到再走路径补全。
- line editor 不知道 `xcmd_cmd_t`，只调用回调。

历史：

```c
#if XCMD_ENABLE_HISTORY
void xcmd_le_history_append(xcmd_line_editor_t *le, const char *line);
const char *xcmd_le_history_prev(xcmd_line_editor_t *le);
const char *xcmd_le_history_next(xcmd_line_editor_t *le);
void xcmd_le_history_reset(xcmd_line_editor_t *le);
#endif
```

2.0 可以继续放在 line editor 内部；如果文件太大，再抽 `xcmd_history.c`。

### 4.9 内核：`xcmd_session`

```c
typedef struct xcmd_session xcmd_session_t;

int xcmd_session_init(xcmd_session_t *sess,
                      xcmd_io_t *io,
                      const xcmd_term_ops_t *term_ops);

int xcmd_session_init_full(xcmd_session_t *sess,
                           xcmd_io_t *in,
                           xcmd_io_t *out,
                           const xcmd_term_ops_t *term_ops);

int xcmd_session_init_simple(xcmd_session_t *sess,
                             int (*get_char)(uint8_t *ch),
                             int (*put_char)(uint8_t ch),
                             const xcmd_term_ops_t *term_ops);

int xcmd_session_exec(xcmd_session_t *sess, const char *line);
int xcmd_session_task(xcmd_session_t *sess);   /* interactive 下工作；min 返回 IDLE */

void xcmd_session_print(xcmd_session_t *sess, const char *fmt, ...);
void xcmd_session_put_str(xcmd_session_t *sess, const char *str);
void xcmd_session_set_prompt(xcmd_session_t *sess, const char *prompt);
const char *xcmd_session_get_prompt(xcmd_session_t *sess);

xcmd_session_t *xcmd_session_get_current(void);
void xcmd_session_print_current(const char *fmt, ...);
```

目标移植体验（两个回调 + 一个 session）：

```c
static xcmd_session_t sh;

void main(void) {
    xcmd_session_init_simple(&sh, uart_getc, uart_putc,
                             xcmd_term_get_dumb_ops());
    xcmd_default_cmds_init();          /* help/clear；可裁剪 */
    for (;;) {
        xcmd_session_task(&sh);
    }
}
```

> 实现顺序：`init_simple` 先 `memset(sess)`，再 `xcmd_io_simple_init(&sess->simple_io, ...)`，最后复用 `init_full`；不要在填好 `simple_io` 后再 memset 整个 session。

`task` 返回值：

```c
#define XCMD_TASK_IDLE      0
#define XCMD_TASK_EXECUTED  1
#define XCMD_TASK_ERROR    -1
```

> `EXECUTED` 只表示“提交并分发了一行”，命令自身的返回值不影响 task 返回值；`ERROR` 用于 I/O/解析/内部错误。
> `min` profile 仍提供 `xcmd_session_task()`，直接返回 `0`（IDLE 语义），这样应用代码不用因为裁剪而改主循环。

session 结构草案：

```c
struct xcmd_session {
    xcmd_term_t term;
    xcmd_io_t *in;
    xcmd_io_t *out;
    xcmd_io_t *saved_out;

    char prompt[XCMD_PROMPT_MAX_LENGTH + 1];

#if XCMD_ENABLE_SIMPLE_IO
    xcmd_io_simple_t simple_io;
#endif

#if XCMD_ENABLE_INTERACTIVE
    xcmd_line_editor_t editor;
#endif

#if XCMD_ENABLE_HOOKS
    xcmd_hook_t hooks[XCMD_MAX_HOOKS];
    uint8_t hook_count;
#endif

    uint8_t initialized;
    uint8_t session_id;
    uint8_t last_out_nl;
    void *user_data;
};
```

职责：

- 持有 term、in/out、prompt、current session、hook。
- `task`：调用 line editor → 得到一行 → `session_run_line()`。
- `exec`：复制字符串 → `session_run_line()`。
- `session_run_line()`：设置 current → parse → PRE_EXEC → dispatch → 恢复 redirect → 恢复 current。
- `print`：格式化到缓冲，写 `session->out`（可被 redirect 替换）；line editor 的 echo/prompt 走 `term->io`（始终是交互终端）。
- `init_full` 设置 `term.io = out`；redirect 只改 `session->out`，不改 `term.io`。
- 默认命令 **不自动注册**：由 `xcmd_default_cmds_init()` 显式注册，方便裁剪和覆盖；用 `XCMD_ENABLE_DEFAULT_CMDS` 控制。

`session_run_line()` 草案：

```c
static int session_run_line(xcmd_session_t *sess, char *line) {
    xcmd_session_t *prev = g_current_session;
    g_current_session = sess;

    char *argv[XCMD_PARAM_MAX_NUM];
    int argc = xcmd_parse_argv(line, argv, XCMD_PARAM_MAX_NUM);
    int ret = XCMD_OK;

    if (argc == XCMD_ERR_PARSE) {
        xcmd_session_print(sess, "parse error\r\n");
        ret = XCMD_ERR_PARSE;
    } else if (argc == XCMD_ERR_ARG) {
        xcmd_session_print(sess, "too many args\r\n");
        ret = XCMD_ERR_ARG;
    } else if (argc > 0) {
        int new_argc = argc;
#if XCMD_ENABLE_HOOKS
        xcmd_evt_t evt = {
            .type = XCMD_EVT_PRE_EXEC,
            .session = sess,
            .data.pre_exec = { argc, argv, &new_argc },
        };
        xcmd_session_emit(sess, &evt);
#endif
        ret = session_dispatch(sess, new_argc, argv);
    }

    session_restore_stdout(sess);
    g_current_session = prev;
    return ret;
}
```

### 4.10 hook：`xcmd_hook`

```c
typedef enum {
    XCMD_EVT_PRE_EXEC = 0,
    XCMD_EVT_POST_EXEC,
} xcmd_evt_type_t;

typedef struct xcmd_evt {
    xcmd_evt_type_t type;
    xcmd_session_t *session;
    union {
        struct {
            int argc;
            char **argv;
            int *new_argc;
        } pre_exec;
        struct {
            int argc;
            char **argv;
            int ret;
        } post_exec;
    } data;
    void *user_data;
    uint8_t handled;
} xcmd_evt_t;

typedef int (*xcmd_hook_fn)(xcmd_evt_t *evt);

typedef struct {
    xcmd_hook_fn fn;
    void *user_data;
} xcmd_hook_t;

int xcmd_session_add_hook(xcmd_session_t *sess,
                          xcmd_hook_fn fn,
                          void *user_data);

/* 内核内部使用；也可暴露给需要手动触发事件的扩展 */
int xcmd_session_emit(xcmd_session_t *sess, xcmd_evt_t *evt);
```

- hook 数组放在 session 内（`XCMD_MAX_HOOKS`，默认 4）。
- 内核只负责 emit；redirect/logging 是服务。
- `handled` 语义：`1` 表示后续 hook 不再执行；默认 0。

### 4.11 服务：VFS

VFS 不进内核。边界：

```c
typedef struct xcmd_fs xcmd_fs_t;

typedef struct {
    int (*open)(xcmd_fs_t *fs, const char *path, int flags, void **file);
    int (*read)(xcmd_fs_t *fs, void *file, void *buf, size_t len);
    int (*write)(xcmd_fs_t *fs, void *file, const void *buf, size_t len);
    int (*close)(xcmd_fs_t *fs, void *file);
    int (*opendir)(xcmd_fs_t *fs, const char *path, void **dir);
    int (*readdir)(xcmd_fs_t *fs, void *dir, xcmd_vfs_stat_t *st);
    int (*closedir)(xcmd_fs_t *fs, void *dir);
    int (*mkdir)(xcmd_fs_t *fs, const char *path);
    int (*rm)(xcmd_fs_t *fs, const char *path);
    int (*rename)(xcmd_fs_t *fs, const char *old_path, const char *new_path);
} xcmd_fs_ops_t;
```

- `xcmd_vfs` 负责 mount 表、路径解析、cwd。
- FatFS / littlefs / proc / dev 实现 `xcmd_fs_ops_t`。
- VFS 命令（`ls/cd/...`）是扩展，注册到内核命令表。
- redirect 是 `PRE_EXEC` hook，不是内核功能。
- 核心源码不 include 任何 `extensions/` 头。
- Telnet 是 **service（accept/会话生命周期）+ transport（socket io）** 的组合，2.1 再做；不要把它塞进 line editor。

---

## 5. 配置与 profile

### 5.1 配置入口

```c
/* inc/xcmd_default_confg.h */
#ifdef XCMD_CONFG_FILE
#include XCMD_CONFG_FILE
#endif
```

构建：

```make
CFLAGS += -DXCMD_CONFG_FILE='"xcmd_confg.h"'
```

Arduino：

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"
```

### 5.2 profile

```c
#define XCMD_PROFILE_MIN    0
#define XCMD_PROFILE_SHELL  1
#define XCMD_PROFILE_FULL   2   /* 仅示例/应用层，不是核心库 */

#ifndef XCMD_PROFILE
#define XCMD_PROFILE XCMD_PROFILE_SHELL
#endif

#ifndef XCMD_ENABLE_INTERACTIVE
#define XCMD_ENABLE_INTERACTIVE (XCMD_PROFILE >= XCMD_PROFILE_SHELL)
#endif

#ifndef XCMD_ENABLE_HISTORY
#define XCMD_ENABLE_HISTORY (XCMD_ENABLE_INTERACTIVE)
#endif

#ifndef XCMD_ENABLE_COMPLETION
#define XCMD_ENABLE_COMPLETION (XCMD_ENABLE_INTERACTIVE)
#endif

#ifndef XCMD_ENABLE_UTF8
#define XCMD_ENABLE_UTF8 (XCMD_ENABLE_INTERACTIVE)
#endif

/* Optional line-only input when XCMD_ENABLE_INTERACTIVE=0; the host tool
 * (tools/xcmd_tool) supplies prompt/editing/history on top of complete lines. */
#ifndef XCMD_ENABLE_LINE_INPUT
#define XCMD_ENABLE_LINE_INPUT 0
#endif

#ifndef XCMD_ENABLE_HOOKS
#define XCMD_ENABLE_HOOKS (XCMD_PROFILE >= XCMD_PROFILE_SHELL)
#endif

#ifndef XCMD_ENABLE_SIMPLE_IO
#define XCMD_ENABLE_SIMPLE_IO 1
#endif

#ifndef XCMD_ENABLE_DEFAULT_CMDS
#define XCMD_ENABLE_DEFAULT_CMDS 1   /* help/clear；显式 init，不自动注册 */
#endif

/* 裁剪一致性检查 */
#if !XCMD_ENABLE_INTERACTIVE && (XCMD_ENABLE_HISTORY || XCMD_ENABLE_COMPLETION || XCMD_ENABLE_UTF8)
#error "history/completion/UTF-8 require XCMD_ENABLE_INTERACTIVE"
#endif
```

> `XCMD_ENABLE_VFS` 不放在核心配置里；由 VFS 扩展/示例构建控制。

### 5.3 profile 矩阵

| Profile | interactive | history | completion | UTF-8 | hooks | VFS | 典型用途 |
|---|---|---|---|---|---|---|---|
| `min` | 0 | 0 | 0 | 0 | 0 | 0 | 脚本/极小程序，只 `exec` |
| `shell` | 1 | 1 | 1 | 1 | 1 | 0 | 默认交互 shell |
| `full` | 1 | 1 | 1 | 1 | 1 | 1 | Linux/带 FS 的 MCU 示例 |

默认命令由 `XCMD_ENABLE_DEFAULT_CMDS` 控制；`min` 可以只保留 `help`，或全部关掉。

### 5.4 宏统一

| 旧 | 新 | 处理 |
|---|---|---|
| `XCMD_LE_LINE_MAX_LEN` | `XCMD_LINE_MAX_LENGTH` | 保留一个版本别名 + `#warning` |
| `XCMD_LE_HISTORY_MAX_NUM` | `XCMD_HISTORY_MAX_NUM` | 同上 |
| `XCMD_PRINT_BUF_MAX_LENGTH` | 自动推导，可覆盖 | 保留 |
| `XCMD_SESSION_LOCK/UNLOCK` | 删除或 2.1 实现 | 2.0 删除，文档写“单会话” |
| `XCMD_DEFAULT_PROMPT_COLOR` | 删除 | prompt 字符串自带颜色 |

---

## 6. 内存与体积预算

当前基线（host x86-64，`-Os`，默认 64/8）：

| 项 | 当前 | 目标 |
|---|---:|---:|
| 核心 13 个 `.o` text | 19,239 B（含 key/UTF-8，`-Os`） | `shell` ≤ 20 KB（host 参考） |
| minimal 链接后 text | 18,847 B（`--gc-sections`） | 同上 |
| `sizeof(session)` | 1,056 B（默认 64/8） | `shell` ≤ 1.1 KB |
| `sizeof(editor)` | 824 B | 历史可关 |
| `min` profile session | 232 B | ≤ 256 B |
| `min` profile text | 8,737 B（链接后，`-Os`） | ≤ 9 KB |
| UTF-8 + key 增量 | ~4.5 KB | 已超原 1.5 KB 预算；包含 key decoder/keymap |

预算规则：

- 每个 PR 跑 `size_report.sh`，记录 text/data/bss。
- `min` 构建不允许链接 `xcmd_line_editor.o`、`xcmd_key.o`、`xcmd_history.o`。
- VFS 单独库；README 分别给“core / core+VFS(LFN off) / core+VFS(LFN on)”三行。

---

## 7. 测试与删除测试

### 7.1 单元/集成

| 模块 | 测试内容 | 依赖 |
|---|---|---|
| parser | 空行、空格、引号、转义、空参数、超限、未闭合 | 无 |
| key | ASCII、Ctrl、ANSI 序列、UTF-8、非法字节、分片输入 | 无 |
| line editor | 事件序列→buffer/cursor；历史；补全；ANSI/dumb | mock term |
| cmd | 注册、重名、满、查找、遍历、const 表 | 无 |
| session | 空行、exec、prompt、hook、redirect 恢复、未知命令 | mock io |
| VFS | mount、路径、readdir、rm -r、补全边界 | mock fs |

### 7.2 删除测试（CI 必跑）

| 构建 | 开关 | 断言 |
|---|---|---|
| `test-min` | `XCMD_PROFILE_MIN` | 不链接 `xcmd_key.o`/`xcmd_line_editor.o`/`xcmd_history.o`；`exec("help")` 可跑 |
| `test-shell` | `XCMD_PROFILE_SHELL` | 交互、历史、补全、UTF-8 全过 |
| `test-noutf8` | `XCMD_ENABLE_UTF8=0` | 不链接 `xcmd_utf8.o`；ASCII 全过 |
| `test-nocompletion` | `XCMD_ENABLE_COMPLETION=0` | Tab 无操作，不崩 |
| `test-nohistory` | `XCMD_ENABLE_HISTORY=0` | 上下键无操作，不崩 |
| `test-novfs` | 不链接 `extensions/vfs` | 核心链接通过 |
| `test-noredirect` | `XCMD_ENABLE_HOOKS=0` | 核心链接通过 |

### 7.3 分层检查

`scripts/check_layering.sh`：

```sh
# 内核不能引用扩展
if grep -rn "extensions/" src inc; then
    echo "ERROR: kernel must not reference extensions"; exit 1
fi

# input 不能依赖 kernel/cmd
if grep -n "xcmd_session.h\|xcmd_cmd.h" src/xcmd_line_editor.c src/xcmd_key.c; then
    echo "ERROR: input layer must not depend on kernel/cmd"; exit 1
fi

# parser 必须是纯函数
if grep -n "xcmd_session.h\|xcmd_cmd.h" src/xcmd_parser.c; then
    echo "ERROR: parser must be pure"; exit 1
fi
```

### 7.4 公共符号检查

`scripts/check_symbols.sh`：

- 维护一份公共 API 清单（头文件里的函数）。
- `nm -g --defined-only libxcmd.a` 必须包含清单里的所有符号。
- 防止再次出现“声明了但没实现”。

---

## 8. 迁移步骤（映射到 Iteration）

> 不要 big-bang。每一步都保持 `make test` 绿。

### Iteration 0：能编译（1.5–2 天）

1. 新增 `xcmd_io_simple_t` + `xcmd_session_init_simple()`。
2. 迁移 Linux + 5 个 MCU 示例；删除 `test_keys_init`。
3. 根 `Makefile`：`test/core/example/size`。
4. `tests/` 骨架 + CI（ASan/UBSan）。
5. `xcmd_cmd_register()` 先加“重名返回错误”，止血。

### Iteration 1：不崩 + parser 抽出（3 天）

1. 新增 `xcmd_parser.c/h`，把 `session_strtok` 改成纯函数；补测试。
2. `session_run_line()`：task/exec 共用；current 恢复；prompt buffer；PRE_EXEC。
3. `xcmd_cmd` 改 const 指针表；dispatch 留在 session。
4. 配置 `XCMD_CONFG_FILE` + 宏别名；验证 128/16、`HISTORY=0`。
5. 实现/删除 5 个“声明未定义”的 API；清 16 个警告。

### Iteration 2：key + UTF-8（3 天）

1. 新增 `xcmd_key.c`（decoder）+ `xcmd_keymap.c`（表）。
2. line editor 改为消费 `xcmd_key_event_t`；删除内部 `escape_table`/`byte_table`。
3. UTF-8：decoder 出码点；line editor 按码点移动/删除；按显示宽度刷新。
4. profile：`min`/`shell`；`interactive=0` 可编译。
5. 测试：10 条中文验收 + 分片输入 + 非法字节。

### Iteration 3：服务化 + 发布（2 天）

1. VFS 收紧 `xcmd_fs_ops_t`；命令注册与 redirect hook 归服务。
2. 删除测试 + 分层检查 + 符号检查进 CI。
3. README/AGENTS/迁移文档；VFS min/full 示例；体积表。
4. `v2.0.0`。

---

## 9. 风险与取舍

| 风险 | 影响 | 应对 |
|---|---|---|
| 抽象层增加导致体积上涨 | 小 MCU 放不下 | key 层只做 decoder + 表；不做运行期虚表；每步测 size |
| API 破坏性变更 | 老用户升级失败 | 2.0.0 + 迁移文档 + 一个版本别名 |
| input 层过度设计 | 代码复杂、难调试 | input 只依赖 term/io；不引入 cmd/session；先写测试再改 |
| VFS 边界工作量超预期 | 拖慢 2.0 | 2.0 只做“核心不依赖 VFS + 修 4 个 bug”；fs_ops 细化可放 2.1 |
| 多会话全局状态 | 远程 shell 不安全 | 2.0 明确单会话；session 结构预留指针，2.1 再收敛 |
| 命令表 const 化破坏现有示例 | 编译失败 | 一次性迁移；示例本来就是 2.0 的一部分 |

---

## 10. ADR 决策清单

| # | 决策 | 理由 |
|---|---|---|
| 1 | VFS 是 service，不是 kernel | 保证“不链接即零成本”；避免 FatFS 污染核心 |
| 2 | parser 是 kernel 内的纯函数，不做虚表 | 小、稳定、可单测；替换只需换一个 `.c` |
| 3 | key decode + keymap 是 input 层，编译期替换 | 运行期不会换键位；避免虚表和 RAM 开销 |
| 4 | line editor 不依赖 cmd/session | 只产出一行；补全用回调注入；可脱离 shell 测试 |
| 5 | cmd 只做契约 + 注册表；dispatch 归 session | 注册策略可换，分发行为稳定 |
| 6 | 运行期插拔只放在 io/term/VFS backend/命令注册 | 这些真的会在运行期变化；其余编译期足够 |
| 7 | 默认 profile 是 `shell`，`min` 用于极小程序 | 大多数用户要交互；`min` 证明可裁剪 |
| 8 | 命令表 `const` + 指针数组 | 可放 flash；重复注册可检测；RAM 4 B/命令 |

---

## 11. 设计验收：三个问题

对每个模块问：

1. **能删掉还链接吗？**（裁剪）
2. **能不改内核替换吗？**（替换）
3. **能脱离硬件测试吗？**（测试）

当前状态 vs 目标：

| 模块 | 能删？ | 能替换？ | 能单测？ | 目标 |
|---|---|---|---|---|
| key | ⚠️（profile 后） | ✅ | ✅ | decoder + keymap 已抽出 |
| lineeditor | ⚠️（profile 后） | ✅ | ✅ | 消费事件；可裁剪 |
| parser | ❌（exec 需要） | ✅ | ✅ | 已抽成纯函数 |
| cmd | ❌ | ⚠️ | ✅ | const 指针表 |
| vfs | ✅ | ⚠️ | ⚠️ | service + fs_ops |
| session | — | — | ✅ | 稳定内核 |

> 如果任何一项替换需要改 `xcmd_session.c`，这个边界就是假的。

---

## 12. 下一步

设计定稿后，按以下顺序落地：

1. `xcmd_io_simple` + `xcmd_session_init_simple`（解锁示例）。
2. `xcmd_parser` 抽取（解锁测试）。
3. `xcmd_cmd` const 化（解锁 flash 表/查重）。
4. `xcmd_key` + `xcmd_keymap`（解锁 UTF-8）。
5. profile + 删除测试（解锁可裁剪）。
6. VFS service 收口（解锁体积报告）。

---

## 13. 实施进度（2026-11-29）

- [x] `xcmd_io_simple_t` + `xcmd_session_init_simple()`（两个回调移植）
- [x] parser 抽成纯函数 `xcmd_parse_argv()`（引号/转义/空参数/超限/未闭合）
- [x] `XCMD_CONFG_FILE` 显式配置入口；`XCMD_LE_*` 改为别名
- [x] `task` / `exec` 共用 `session_run_line()`；current/prompt/PRE_EXEC/redirect 恢复
- [x] `xcmd_cmd_register()` 查重，不再形成环
- [x] `help <cmd>` / `cmd ?`；空行/纯空格不再崩
- [x] 根 `Makefile` + `tests/` + `make sanitize` + `check-symbols`/`check-layering` + GitHub Actions
- [x] 软件栈适配片段：Linux / Arduino / ESP-IDF / STM32 SPL/HAL / FreeRTOS / RT-Thread（不携带厂商 SDK）
- [x] key decoder + keymap 抽取（`xcmd_key.c` / `xcmd_keymap.c`）
- [x] UTF-8 行编辑（`xcmd_utf8.c`；光标/删除/历史/提示符宽度）
- [x] session 级 hook（`xcmd_ext` 移入 session）
- [x] const 命令表（注册表存 `const xcmd_cmd_t *`）
- [x] `min` profile（interactive=0，链接后 8.7 KB）
- [x] VFS service 边界（core-only Linux 示例 + VFS completion/rm 测试）
- [x] 发布工程（`2.0.0-rc1`、CHANGELOG、迁移文档、发布清单）

# xcmd 现状复核、竞品对照与 MVP 迭代方案（2026-11-29）

> 本文是对 [`doc/iteration-plan.md`](iteration-plan.md) 的复核与补充，不替代原计划。
> 文中“实测”均在本机 Ubuntu 22.04 / gcc 11.4 / x86-64 上完成；ARM 交叉编译数据待 CI 补齐。
> 复核范围：`dev` 分支 HEAD `55d1b4a`；复核时工作区仅新增 `doc/iteration-plan.md`，本文是复核后新增。

---

## 0. 结论（先看这 7 条）

1. **架构方向是对的**：六层拆分、表驱动按键、session/term/io 抽象都值得保留，不需要推倒重来。
2. **“能编译”目前只对 Linux 成立**：5 个 MCU 示例全部无法编译。ESP-IDF / STM32F1 / QEMU 引用了已删除的 `XCMD_IO_TERM_STATIC`、`xcmd_io_term_ctx_t` 和不存在的 `test_keys_init`；Arduino / STM32F4 仍在调用已删除的 `xcmd_init/xcmd_task`。
3. **主循环有必现崩溃**：纯空格回车会让 `session_cmd_match()` 读取未初始化的 `argv[0]`，ASan 下稳定段错误。这是“用户按一下空格再回车”就会触发的路径。
4. **`xcmd_session_exec()` 是坏的**：不设置 `g_current_session`，导致所有使用 `xcmd_session_print_current()` 的命令在 `exec` 下静默无输出；Linux 示例启动时的 `logo` 也不显示。
5. **配置头完全没生效**：请求 `XCMD_LINE_MAX_LENGTH=128`，实际编辑器仍是 64；Arduino 设 `XCMD_HISTORY_MAX_NUM=0`，实际仍分配 8 条历史，白占约 0.5 KB RAM。
6. **“5 分钟移植”目前是空话**：1.x 的两个回调 API 被删除后，没有等价的简单入口；用户必须自己拼 `xcmd_io_t`、`xcmd_term_t`、`xcmd_session_t` 三套结构，且没有可编译的 MCU 示例可抄。
7. **所以 2.0 的第一优先级不是 Telnet / 命令树，而是“把 README 承诺兑现”**：能编译、能配置、不崩、中文能用、文档可信。

一句话判断：**这不是“缺功能”，是“重构做完了大半，收口没做完，而且示例和文档在误导用户”。**

---

## 1. 实测现状

### 1.1 构建与示例

| 示例 | 结果 | 原因 |
|---|---|---|
| `example/linux` | ✅ `make` 通过 | 唯一可构建示例 |
| `example/esp_idf` | ❌ 无法编译 | `xcmd_io_term_ctx_t` / `XCMD_IO_TERM_STATIC` 已不存在；`test_keys_init()` 无定义 |
| `example/stm32/qemu` | ❌ 无法编译 | 同上，且 `#include "ex_keys.h"` 目录已删除 |
| `example/stm32/MDK/stm32f1xx` | ❌ 无法编译 | 同上 |
| `example/stm32/MDK/stm32f4xx` | ❌ 无法编译 | 仍调用 `xcmd_init/xcmd_task/test_keys_init` |
| `example/arduino` | ❌ 无法编译 | 仍调用 `xcmd_init/xcmd_task` |

> 原计划写“ESP-IDF、QEMU、F1 已迁移”，与仓库实际不符。这是执行前必须修正的事实。

Linux 示例虽然能构建，但 `linux_write()` 的返回值是错的：

```c
int linux_write(xcmd_io_t *io, const void *buf, size_t len)
{
    const char *char_buf = (const char *)buf;
    while (len--) { putchar(*char_buf++); }
    return len;   /* size_t 下溢，非空写返回 -1 */
}
```

当前没有代码检查 `write` 返回值，所以“碰巧能显示”；一旦 `xcmd_io_copy()` 或重定向路径检查返回值，就会误判失败。

### 1.2 运行时崩溃（P0）

用 mock IO 驱动 `xcmd_session_task()`，输入 `"   \r"`，ASan 结果：

```text
AddressSanitizer: SEGV on unknown address 0x000000000001
#0 __interceptor_strcmp
#1 session_cmd_match   src/xcmd_session.c:123
#2 xcmd_session_task  src/xcmd_session.c:208
```

根因链：

```c
int argc = session_get_param(temp, " ", argv, XCMD_PARAM_MAX_NUM); /* 纯空格 → 0 */
...
int ret = session_cmd_match(sess, new_argc, argv);                /* 仍调用 */
...
if (strcmp(p->name, argv[0]) == 0)                                /* argv[0] 未初始化 */
```

这不是“可能 HardFault”，在 host 上是必现段错误；在 MCU 上就是 HardFault。

### 1.3 `exec` / prompt（P0）

实测：

```text
[exec logo] out_len=2 current=(nil)
[prompt] get='(null)'
```

- `xcmd_session_exec()` 直接调用 `session_cmd_match()`，不设置 `g_current_session`，也不发 `PRE_EXEC`、不处理重定向。
- `xcmd_session_set_prompt()` 是空实现；`xcmd_session_task()` 又硬编码传 `XCMD_DEFAULT_PROMPT`。
- 结果：`exec("logo")` 只输出一个 `\r\n`；所有用 `xcmd_session_print_current()` 的 VFS / 示例命令在 `exec` 下都“消失”。

### 1.4 配置失效（P0）

`inc/xcmd_default_confg.h`：

```c
#ifdef XCMD_CONFG_H
#include "xcmd_confg.h"
#endif
```

`XCMD_CONFG_H` 是配置文件自己的 include guard；在包含核心头之前它永远没定义，所以这段永远进不去。Linux Makefile 也没有 `-include`。

实测（`-I example/linux`，该目录的 `xcmd_confg.h` 写的是 128/16/64）：

```text
LINE=64  HIST=8  PARAM=8  buffer=65  session=896   /* 配置文件完全没进来 */
LINE=128 HIST=8  PARAM=8  buffer=65  session=896   /* 即使 -DXCMD_LINE_MAX_LENGTH=128，编辑器仍是 65 */
```

`LINE=128` 只改变了 `xcmd_session.c` 里的临时缓冲；真正决定编辑器容量的是 `XCMD_LE_LINE_MAX_LEN`，它没有任何地方从 `XCMD_LINE_MAX_LENGTH` 取值。

更严重的是两套宏并存：

| 用户配置 | 实际生效 |
|---|---|
| `XCMD_LINE_MAX_LENGTH` | `XCMD_LE_LINE_MAX_LEN`（默认 64） |
| `XCMD_HISTORY_MAX_NUM` | `XCMD_LE_HISTORY_MAX_NUM`（默认 8） |

因此 Arduino 的 `XCMD_HISTORY_MAX_NUM=0` 完全没用：

```text
默认:                     session=896 B, history=8
XCMD_HISTORY_MAX_NUM=0:   session=896 B, history=8
XCMD_LE_HISTORY_MAX_NUM=0: session=360 B, history=0
```

小 MCU 上白占约 0.5 KB RAM，正好是 Arduino 最在意的地方（host x86-64 实测差值 536 B，32 位目标约 520 B）。

### 1.5 公共头文件里的“链接地雷”

以下函数在头文件里声明、但没有任何定义；用户一调用就链接失败：

| 声明 | 位置 | 状态 |
|---|---|---|
| `xcmd_le_get_line` | `inc/xcmd_line_editor.h` | 未实现 |
| `xcmd_le_get_cursor` | `inc/xcmd_line_editor.h` | 未实现 |
| `xcmd_le_get_length` | `inc/xcmd_line_editor.h` | 未实现 |
| `xcmd_session_set_complete_hook` | `inc/xcmd_session.h` | 未实现 |
| `xcmd_session_init_legacy` | `inc/xcmd_session.h` | 未实现 |
| `xcmd_vfs_join_path` | `extensions/vfs/xcmd_vfs.h` | 未实现，且形参名是 `const char *追加` |

另外：

- `XCMD_EXPORT_CMD` 是空宏：旧代码“编译通过但命令不存在”，是最危险的兼容性问题。
- `xcmd_cmd_register()` 会把调用者数组的 `next` 改掉；同一张表注册两次会形成环。实测 `xcmd_cmd_find("zzz")` 无限循环（`timeout 2` 退出码 124）。
- `xcmd_ext_register(sess, ...)` 的 `sess` 参数被忽略；全局只有 2 个槽。
- `XCMD_SESSION_LOCK/UNLOCK`、`XCMD_DEFAULT_PROMPT_COLOR` 定义了但没有任何调用点。
- `xcmd_session_set_complete_hook` 与 `xcmd_le_get_*` 属于“看起来有 API，实际没有”的假承诺。

### 1.6 VFS / 扩展

| 问题 | 证据 | 影响 |
|---|---|---|
| `rm -r` 不递归 | `xcmd_vfs_cmds.c:89` 只是把 `-r` 剥掉再调 `cmd_rm` | 非空目录删不掉，帮助文本说谎 |
| 根路径补全越界 | `xcmd_vfs_complete.c:47` 对空 `dir_path` 执行 `strlen(dir_path)-1` | `Tab` 补全 `/foo` 可能读 `dir_path[-1]` |
| 重定向从未注册 | `xcmd_vfs_register_cmds()` 里 `xcmd_session_get_current()` 在初始化阶段是 NULL | `redirect_test > /test.txt` 实际不重定向 |
| `ls` 硬编码 ANSI 蓝色 | `xcmd_vfs_cmds.c:41` | dumb 终端输出乱码 |
| `cp` 用 512 B 栈缓冲 | `xcmd_vfs_cmds.c` | 小栈 MCU 有风险 |
| FatFS Unicode 表 176 KB | `ffunicode.o` | 用户误以为“xcmd 本体 80 KB” |

结论不变：**核心不大，VFS/FatFS 才是体积和移植复杂度来源**；2.0 必须把两者在构建和文档上彻底分开。

### 1.7 体积基线

| 配置 | text | data | bss | 说明 |
|---|---:|---:|---:|---|
| 核心 9 个 `.o`，`-O0` | 22,186 B | 577 B | 121 B | 与计划 22,139 B 基本一致 |
| 核心 9 个 `.o`，`-Os` | **12,603 B** | 569 B | 152 B | 建议作为新基线 |
| `sizeof(xcmd_session_t)` 默认 64/8（host x86-64） | — | — | **896 B** | 编辑器 800 B |
| 同上，历史关闭（host x86-64） | — | — | **360 B** | 省约 0.5 KB |
| 最小 x86 可执行文件 `-Os` | 15,017 B | 1,264 B | 1,088 B | 动态链接，含启动代码 |
| 完整 `xcmder` | `.text` 82,843 + `.rodata` 179,017 | 3,900 B | 192,640 B | 含 VFS/FatFS/128 KB RAM disk |

注意：`-Os` 的 12.6 KB 是 host x86-64 对象；ARM 上还要加 `vsnprintf`/`snprintf` 的 newlib 开销。2.0 的体积报告必须注明“编译选项 + 是否含 libc 格式化 + 是否含 VFS”。

### 1.8 工程化与文档

- 根目录没有 `Makefile` / `CMakeLists.txt` / `tests/` / `.github/`。
- `README.md` 仍是 1.x：`xcmd_init`、`xcmd_task`、`xcmd_key_register`、`XCMD_EXPORT_CMD`、`xcmd_config.h`，与 dev 完全脱节。
- `AGENTS.md` 仍描述 `src/xcmd.c`、`src/xcmd_default_keys.c` 和运行期按键注册。
- `.sisyphus/boulder.json` 的 active plan 仍指向已被 `55d1b4a` 删除的 `complete-event-migration`。
- `test_vfs.sh` 硬编码 `/media/hqm/...`，不可移植。

---

## 2. 竞品对照

### 2.1 项目坐标（2026-11-29 API 实测）

| 项目 | Star | 最后 push | Open issues | 定位 | 对 xcmd 的启示 |
|---|---:|---|---:|---|---|
| **xcmd** | Gitee 245 / GitHub 16 | 2026-04-13 | 2 + 1 | 国产 MCU shell，类 Linux 手感 | 有真实用户，但两年没发版；反馈集中在中文/二级命令 |
| letter-shell | 1,948 | 2024-08-20 | 122 | 功能最全的国产 shell | 功能多不等于体验好；链接段导出是坑，不要回头 |
| lwshell | 220 | 2026-10-24 | 1 | 轻量、无堆、静态命令表 | “小核 + 可选”有市场；但只有基础退格/删除 |
| MicroShell | 366 | 2024-06-20 | 8 | 极简、异步、多实例、静态根树 | 多实例/异步是真实差异点；xcmd 目前全局状态 |
| TinyCLI | 11 | 2026-08-12 | 1 | 无堆、日志安全、历史、Telnet、参数校验 | 功能取舍最值得参考：先解决“日志不打断提示符” |
| Zephyr shell | 17,206（Zephyr） | 活跃 | 5,010（全仓） | 多实例、多后端、命令树、getopt、日志复用 | 成熟 shell 的“标配清单”，也是复杂度上限 |
| ESP-IDF console | 19,631（ESP-IDF） | 活跃 | 1,876（全仓） | linenoise + argv + argtable3 | 行编辑/解析/分发分层是正确方向 |

### 2.2 能力对照（以官方 README 为准，未逐项实测）

| 能力 | xcmd dev（实测） | letter-shell | lwshell | MicroShell | TinyCLI | Zephyr / ESP-IDF |
|---|---|---|---|---|---|---|
| 零动态分配 | 核心是；`ex_list` 示例否 | 默认是 | 是 | 是 | 是 | 可配 |
| 命令注册 | 显式表，但改表/重复注册死循环 | 链接段 + 显式 | 静态/运行期 | 静态 | 显式 | 链接段/显式 |
| 历史 | 有，但配置不生效 | 有 | 无 | 无（issue） | 环形缓冲 | 有 |
| 左右/Home/End | 有，UTF-8 会坏 | 有 | 基础退格/删除 | 无（issue） | 有 | 有 |
| Tab 补全 | 命令 + 路径；二级靠回调 | 有，支持二级 | 命令 | 路径/命令 | 有，上下文相关 | 有 |
| UTF-8 行编辑 | **无**（>126 字节直接丢弃） | 文档未提 | 无 | 无 | 无 | 有 |
| 多实例 | **否**（全局 `g_current_session`/`g_cmd_list`） | 有 shell 对象 | 是（无全局） | 是 | 每连接一个 | 是 |
| 日志安全打印 | **无** | 尾行模式（有风险） | 无 | 无 | **有** | 有 |
| VFS | 可选，类 Linux | 初步 | 无 | 静态根树 | 无 | 有 |
| Telnet | 无 | 无 | 无 | 无 | **有** | 有 |
| 测试 / CI | **无** | 未见 GitHub Actions | 有 build-and-test | Travis badge | 有 ci/examples | 大量 |

### 2.3 xcmd 应该打什么、不打什么

**应该打的差异化（也是 MVP 的核心）：**

1. **类 Linux 行编辑 + 明确的手感**：history、左右、Home/End、Tab 补全、提示符。lwshell/MicroShell 在这一层是空的，xcmd 已经领先，不能退回去。
2. **零 malloc + 显式注册**：不走 letter-shell 的链接段导出，不踩 Keil/ESP-IDF 的坑。这是已经被验证的优势。
3. **真 UTF-8**：不是“parser 放过 0x80 以上”，而是光标、删除、历史、补全、提示符宽度都对。竞品普遍没做好，issue #ICHYFI 就是证据。
4. **可选 VFS**：类 Linux 的 `ls/cd/cat/mount` 是特色，但必须可裁剪、可不编进核心。
5. **10 分钟移植**：两个回调 + 一个 session；这是当前最大的缺口，也是最能建立信任的一条。

**不应该打的：**

- 不要在“功能数量”上跟 letter-shell/Zephyr 竞争。
- 不要为了“二级命令”把 `realloc` 命令树整回来；用“扁平命令 + 子命令约定 + 一个补全 helper”。
- 不要在没有测试的情况下先做 Telnet/权限/变量。
- 不要把 VFS 当核心卖点；它会让用户以为 xcmd 有 80 KB。

---

## 3. MVP 定义

### 3.1 一句话

> **给 MCU 的、零动态分配、10 分钟可移植的类 Linux shell；核心约 13 KB（`-Os`），VFS 可选，中文输入不破坏行编辑。**

### 3.2 MVP 必须同时成立（8 条）

| # | 能力 | 验收标准 |
|---|---|---|
| 1 | **移植契约** | `xcmd_session_init_simple(sess, get_char, put_char, term_ops)` 可用；最小示例 ≤ 10 行；不依赖 VFS/FatFS |
| 2 | **行编辑（ASCII）** | 插入、退格、Delete、左右、Home/End、历史、Tab 补全、自定义 prompt；空行/纯空格不崩 |
| 3 | **解析** | 双引号、`\"`/`\\`/`\ ` 转义、空参数 `""`、参数上限明确报错；不静默截断 |
| 4 | **命令组织** | 显式注册、const 命令表、重复注册返回错误、`help` 只列一级、`help <cmd>` 与 `cmd ?` 同源 |
| 5 | **会话正确性** | `task`/`exec` 共用一条路径；设置/恢复 current session；`PRE_EXEC`；prompt 真正生效 |
| 6 | **配置** | `xcmd_confg.h` 真正生效；128/16 可验证；`HISTORY=0` 真的省 RAM；宏名统一 |
| 7 | **工程化** | `make test` 绿；ASan/UBSan 干净；Linux 示例一次编译；至少一个 MCU 示例可编译；README 代码可跑 |
| 8 | **UTF-8（差异化）** | 中文输入/删除/左右/Home/End/历史回放/提示符重绘正确；`XCMD_USE_UTF8=0` 可退化为 ASCII |

> **MVP-Core = 1–7；MVP-Wedge = 8。**
> 没有 8，xcmd 只是“另一个 lwshell”；没有 1–7，8 只是一个会崩的 demo。
> 2.0.0 的发布门槛是 1–8 全绿；如果只能投入 3 天，只做 1–7，打 `2.0.0-rc1`，不要打 2.0.0。

### 3.3 明确不做（2.0）

- Telnet / 远程 shell（2.1）
- 完整命令树 / 参数类型系统（`XCMD_PARAM_TYPE_PATH/ENUM`）
- 用户 / 权限 / 密码
- 变量导出 / 代理函数
- GBK / 代码页转换（只做 UTF-8）
- 动态分配（核心不引入；`ex_list` 移出默认构建）
- 多会话并发（文档明确“单会话主循环”；2.1 再收敛全局状态）
- 日志安全打印（2.1 的旗舰；2.0 只预留 `xcmd_le_is_active`/重绘原语）

### 3.4 成功指标

- 新克隆仓库，按 README 在 Linux 上 `make` 一次通过。
- `make test` 在 host 上全绿；CI 覆盖 `gcc -Wall -Wextra` + ASan/UBSan。
- 中文验收 10 条全过（见 6.2）。
- 核心 `-Os` text ≤ 19 KB（含 key/UTF-8，host 参考）；`min` profile 另测 ≤ 8 KB。
- Gitee/GitHub 同步发布 `v2.0.0` Release，附迁移说明。
- #ICHYFI 下有可下载的测试固件/复现步骤，并得到提问者确认。

---

## 4. 修订后的迭代路线

> 原计划的 Epic A–D 方向正确；本文新增 **Iteration 0**，把 B 中的几个行为修复提升为 P0，把 VFS 从 2.0 主线降为可选扩展。
> 具体的五边界、接口草图、profile 矩阵和删除测试见 [`doc/architecture-model.md`](architecture-model.md)。
> 总工期约 10–12 个工作日；如果只有 3 天，做 Iteration 0 + 1，打 `2.0.0-rc1`。

### Iteration 0：能编译（1.5–2 天）

**目标：让“改坏了”立刻被发现，让 README 的 Quick Start 真实可跑。**

- 新增 `xcmd_session_init_simple()` + `xcmd_io_simple_t`（见 5.1）。
- 修复 Linux + 5 个 MCU 示例：
  - Linux / QEMU / ESP-IDF 改用 `xcmd_session_init_simple`；
  - 删除 `test_keys_init()` 声明与调用（按键已表驱动，没有运行期注册）；
  - Arduino / STM32F4 / STM32F1 改用 `xcmd_session_init/task`；
  - QEMU 删除 `#include "ex_keys.h"`；
  - 没有工具链的 MDK 工程至少做源码级修正，并在文档标记“社区维护”。
- 根 `Makefile`：`make test`、`make core`、`make example-linux`、`make size`。
- `tests/` 骨架：`test_line_editor.c`、`test_session.c`、`test_cmd.c`、`test_utf8.c`。
- GitHub Actions：Ubuntu + `gcc -Wall -Wextra` + ASan/UBSan；可选 `arm-none-eabi-gcc` 只编译核心。
- 删除空宏 `XCMD_EXPORT_CMD`（或改成 `#error`，强制迁移）。
- 修 `linux_write()` 返回值；`xcmd_cmd_register()` 加重复检测（先止血，Iteration 1 再重构）。

**验收：** `make test` 绿；`make example-linux` 一次通过；`nm` 检查公共头文件无“声明未定义”；ESP-IDF/QEMU 至少在一个 CI job 里编译（没有工具链则先用 host stub 编译核心）。

### Iteration 1：不崩（3 天）

**目标：把 P0 行为问题全部关掉。**

- 配置：`XCMD_CONFG_FILE` 显式入口；`XCMD_LE_*` 改为别名；删除 `#ifdef XCMD_CONFG_H` 循环；验证 128/16 与 `HISTORY=0`。
- 会话：
  - `task`/`exec` 共用 `session_run_line()`：设置/恢复 current、`PRE_EXEC`、重定向恢复；
  - `set_prompt` 真正复制到 session buffer；`task` 使用 `sess->prompt`；
  - `session_cmd_match` 增加 `argc < 1 || !argv[0]` 保护；`help` 判空。
- 解析：重写 `session_strtok`，支持 `"..."`、`\"`、`\\`、`\ `、空参数；参数超限返回明确错误。
- 命令：改为 const 指针表（见 5.3）；重复注册返回错误；不再修改调用者数组。
- 公共 API：实现或删除 `xcmd_le_get_line/cursor/length`、`xcmd_session_set_complete_hook`、`xcmd_session_init_legacy`。
- 清理 16 个 `-Wall -Wextra` 警告（函数指针类型转换、未使用参数、sign-compare）。

**验收：** 空行/纯空格/`""`/`"a b"`/`a\ b` 全有测试；`exec("logo")` 有输出；自定义 prompt 生效；配置 128/16 有 `sizeof` 断言；ASan/UBSan 干净。

### Iteration 2：中文能用（3 天）

**目标：把 #ICHYFI 变成卖点，而不是“改一半把历史/左键弄坏”。**

- 新增 `xcmd_utf8.c/h`：`decode/encode/width/prev/next/valid_len`。
- 行编辑：
  - buffer 仍按字节存，`length` 是字节数；`cursor` 始终在码点边界；
  - 输入状态机累积 1–4 字节，非法序列丢 `?`；
  - 左/右/Home/End/Backspace/Delete 走码点；
  - 刷新按“显示列”计算，`\b`/`CHA` 用显示宽度；
  - prompt 宽度剥离 ANSI，按可见宽度计算。
- 历史按整行字节存；补全按字节前缀匹配；`word` 缓冲按行长度分配（不再固定 64）。
- `XCMD_USE_UTF8` 默认 1；关闭时纯 ASCII，便于极小 ROM。
- 测试：`中文`、`a中b`、删除中间字符、Home/End、历史回放、粘贴多字节、非法字节、dumb/ANSI 两种 term。

**验收：** 6.2 的 10 条中文用例全过；核心 text 增量 ≤ 1.5 KB（ARM `-Os`）。

### Iteration 3：可发布（2 天）

**目标：文档可信、VFS 不丢人、Release 可发。**

- README 重写：Quick Start、Porting（两个回调）、Configuration、Commands、VFS（可选）、Migration 1.x→2.0、FAQ、体积表、真实截图。
- `AGENTS.md` 更新为六层架构 + 测试命令；归档 `.sisyphus/plans/complete-event-migration.md`，重置 `boulder.json`。
- VFS：
  - `rm -r` 真递归；
  - 根路径补全 `dir_path` 判空；
  - `ls` 颜色按 term 能力；
  - 修 `vfs_redirect_init` 注册时机（或 2.0 文档明确“实验性”）；
  - 删除 `xcmd_vfs_join_path` 死声明与非 ASCII 形参；
  - 核心/VFS 分离构建，README 给两个体积。
- `CHANGELOG.md`、`doc/migration-1.x-to-2.0.md`、tag `v2.0.0`、Gitee/GitHub Release。
- 处理 PR/Issue：GitHub #3、Gitee #11、#ICHYFI、#I91EGD。

**验收：** 干净容器按 README 一次通过；`make test` 绿；Release 附件含迁移说明；#ICHYFI 有复测步骤。

---

## 5. 关键技术决策

### 5.1 简单移植入口（最重要）

恢复 1.x 的“两个回调”体验，但保留新 IO 抽象：

```c
typedef struct {
    xcmd_io_t io;
    int (*get_char)(uint8_t *ch);   /* >0=读到, 0=暂无, <0=错误 */
    int (*put_char)(uint8_t ch);
} xcmd_io_simple_t;

int xcmd_io_simple_init(xcmd_io_simple_t *sio,
                        int (*get_char)(uint8_t *),
                        int (*put_char)(uint8_t));

int xcmd_session_init_simple(xcmd_session_t *sess,
                             int (*get_char)(uint8_t *),
                             int (*put_char)(uint8_t),
                             const xcmd_term_ops_t *ops);
```

`xcmd_session_t` 内嵌一个 `xcmd_io_simple_t`（32 位 MCU 约 +32 B），`init_simple` 填好后复用 `init_full`。

最小示例：

```c
static xcmd_session_t sh;

void main(void) {
    xcmd_session_init_simple(&sh, uart_getc, uart_putc, xcmd_term_get_dumb_ops());
    for (;;) xcmd_session_task(&sh);
}
```

移植契约写进 README：

- `get_char` 必须非阻塞：有数据返回 1，无数据返回 0，错误返回负值。
- `put_char` 必须发送完整字节；返回值仅用于错误统计。
- 不强制 ANSI；不强制 RTOS；不强制堆。

### 5.2 配置入口

```c
/* inc/xcmd_default_confg.h */
#ifdef XCMD_CONFG_FILE
#include XCMD_CONFG_FILE
#endif
```

构建时定义：

```make
CFLAGS += -DXCMD_CONFG_FILE='"xcmd_confg.h"'
```

Arduino 在 `.ino` 顶部：

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"
```

同时：

```c
/* inc/xcmd_line_editor.h */
#include "xcmd_default_confg.h"
#ifndef XCMD_LE_LINE_MAX_LEN
#define XCMD_LE_LINE_MAX_LEN XCMD_LINE_MAX_LENGTH
#endif
#ifndef XCMD_LE_HISTORY_MAX_NUM
#define XCMD_LE_HISTORY_MAX_NUM XCMD_HISTORY_MAX_NUM
#endif
```

删除 `#ifdef XCMD_CONFG_H` 循环；删除未使用的 `XCMD_DEFAULT_PROMPT_COLOR`、`XCMD_SESSION_LOCK/UNLOCK`（或明确标注“2.1 再实现”）。

### 5.3 命令表：const + 指针数组

当前实现把 `next` 写进调用者数组，导致：

- 命令表不能 `const`，只能放 RAM；
- 重复注册形成环；
- 注册顺序依赖全局链表。

建议 2.0 改为：

```c
#ifndef XCMD_CMD_MAX_NUM
#define XCMD_CMD_MAX_NUM 32
#endif

int xcmd_cmd_register(const xcmd_cmd_t *cmds, int count);
const xcmd_cmd_t *xcmd_cmd_find(const char *name);
const xcmd_cmd_t *xcmd_cmd_first(void);
const xcmd_cmd_t *xcmd_cmd_next(const xcmd_cmd_t *cmd);
```

内部：

```c
static const xcmd_cmd_t *g_cmds[XCMD_CMD_MAX_NUM];
static int g_cmd_count;
```

收益：

- `static const xcmd_cmd_t cmds[]` 可放 flash；
- 重复注册可返回 `XCMD_ERR_EXIST`；
- 遍历/查找不再有环；
- RAM 成本 4 B/命令（32 条 = 128 B），比复制结构体省。

这是破坏性变更，但 2.0 本来就是破坏性版本；迁移文档写清楚即可。

### 5.4 会话统一执行路径

```c
static int session_run_line(xcmd_session_t *sess, char *line) {
    xcmd_session_t *prev = g_current_session;
    g_current_session = sess;

    char *argv[XCMD_PARAM_MAX_NUM];
    int argc = xcmd_parse_args(line, argv, XCMD_PARAM_MAX_NUM);
    int ret = 0;
    if (argc > 0) {
        int new_argc = argc;
        xcmd_evt_t evt = {
            .type = XCMD_EVT_PRE_EXEC,
            .data.pre_exec = { argc, argv, &new_argc }
        };
        xcmd_ext_emit(sess, &evt);
        ret = session_cmd_match(sess, new_argc, argv);
    }
    session_restore_stdout(sess);
    g_current_session = prev;
    return ret;
}
```

`task` 和 `exec` 都只调用它；`exec` 的入参改为 `const char *`，内部复制到 `XCMD_LINE_MAX_LENGTH` 的临时缓冲。

### 5.5 UTF-8 行编辑模型

不要只改 `IS_PRINT`。按下面做：

| 层 | 规则 |
|---|---|
| 存储 | `buffer` 字节数组；`length` 字节数；`cursor` 字节偏移，始终落在码点边界 |
| 输入 | 状态机累积 1–4 字节；完整合法才插入；非法丢 `?` |
| 移动 | `cursor_left/right` 走“前一个/后一个码点” |
| 删除 | Backspace 删除前一个码点；Delete 删除后一个码点；ANSI `DCH(width)` |
| 刷新 | 后缀 `\b` 次数 = 后缀显示宽度；`CHA` 位置 = prompt 可见宽度 + 前缀显示宽度 |
| prompt | 剥离 `\x1B[...m` 等 CSI，再按内置宽度表近似求和（不依赖 libc `wcwidth`） |
| 宽度 | CJK/全角 2；组合字符 0；其余 1 |
| 历史 | 整行字节存储，不按码点截断 |
| 补全 | 字节前缀匹配；候选缓冲按行长度，不固定 64 |
| 关闭 | `XCMD_USE_UTF8=0` 回到 ASCII 路径，省 ROM |

### 5.6 VFS 定位

- 核心目标不链接 VFS；`XCMD_USE_VFS` 只控制扩展。
- Linux 示例拆两个 target：
  - `make example-linux-min`：核心 + 默认命令，展示真实体积；
  - `make example-linux-full`：VFS + FatFS + proc/dev/redirect，展示能力。
- README 体积表分三行：核心、核心+VFS（LFN off）、核心+VFS（LFN on）。
- 2.0 不把 `ex_list`（malloc）放进默认构建。

---

## 6. 测试矩阵与验收

### 6.1 Host 测试

| 层级 | 用例 | 工具 |
|---|---|---|
| 单元 | 按键表、UTF-8 边界、参数解析、注册/查找/重复注册 | gcc + ASan/UBSan |
| 集成 | 空行、纯空格、引号、转义、空参数、未知命令、`exec`、prompt、历史 | mock IO + session |
| 示例 | Linux `make`；QEMU/ESP-IDF 至少编译；Arduino 源码迁移 | CI + 手动 |
| 硬件 | UART 中文输入、Tab、历史、`ls/cd/cat` | 一块 STM32/ESP32 |
| 体积 | `size` 对比基线 | CI 报告 |

### 6.2 中文验收 10 条

1. 输入 `中文`，回车后命令/参数原样收到。
2. 输入 `a中b`，左移两次，光标落在 `中` 前。
3. 在 `中` 后按 Backspace，删除整个 `中`，不留下半个字节。
4. 在 `中` 前按 Delete，删除整个 `中`。
5. Home/End 后光标位置正确，提示符不重叠。
6. 输入 `中文命令 参数`，命令名/参数按字节匹配成功。
7. 历史回放中文行，内容与光标正确。
8. `Tab` 补全含中文的文件名，不崩、不乱码。
9. 提示符含中文/ANSI 颜色时，刷新不漂移。
10. 输入非法 UTF-8 字节，替换为 `?`，不崩。

### 6.3 发布前检查

- `make test` 绿；`make example-linux-min` 绿；`make example-linux-full` 绿。
- `nm` 无“声明未定义”的公共符号。
- `sizeof` 断言：128/16 生效；`HISTORY=0` 降至 360 B 左右。
- README 每一段代码在 CI 中编译。
- `git status` 干净；`CHANGELOG`/迁移文档齐全。

---

## 7. 对原计划的 9 处修正

| # | 原计划 | 复核结果 | 建议 |
|---|---|---|---|
| 1 | “ESP-IDF、QEMU、F1 已迁移” | 三个都引用已删除的 `XCMD_IO_TERM_STATIC` | 新增 Iteration 0 统一修示例 |
| 2 | 阻断问题 #8 “rm -r 不递归” | 属实 | 保留，Iteration 3 修 |
| 3 | 阻断问题 #10 “没有测试/CI” | 属实 | 提前到 Iteration 0 |
| 4 | “`session_strtok` 不支持空引号” | 空引号 `""` 实际可用；转义 `a\ b` 不可用 | 测试按实际行为写，别误删好行为 |
| 5 | “`xcmd_session_exec` 不设置 current” | 属实，且影响所有 `print_current` 命令 | 提升为 P0，Iteration 1 第一项 |
| 6 | “`xcmd_session_set_prompt` 空实现” | 属实；`task` 还硬编码 prompt | 与 exec 一起修 |
| 7 | “`xcmd_cmd_register` 不查重” | 属实；重复注册会**死循环**，不只是“形成环” | 提升为 P0，先止血再重构 |
| 8 | 公共 API 变更清单 | 漏了 5 个“声明未定义”的函数 | 全部实现或删除，写进迁移文档 |
| 9 | VFS 默认 | 计划建议“核心默认不启用” | 同意；再拆 Linux min/full 两个 target |

另外两点计划没提，但必须收：

- `XCMD_SESSION_LOCK/UNLOCK`、`XCMD_DEFAULT_PROMPT_COLOR` 是“看起来支持”的假承诺，2.0 要么实现要么删。
- `.sisyphus` 的 active plan 已过期，会误导后续 AI/协作者；发布前归档并重置。

---

## 8. 版本与发布建议

| 节点 | 版本 | 条件 |
|---|---|---|
| Iteration 0+1 完成 | `v2.0.0-rc1` | 能编译、不崩、配置生效、Linux 示例可跑；中文尚未完成 |
| Iteration 2 完成 | `v2.0.0-rc2` | 中文 10 条验收通过；VFS 待收尾 |
| Iteration 3 完成 | `v2.0.0` | 文档/迁移/Release/Issue 回复全部完成 |
| 2.1 | `v2.1.0` | 日志安全打印、Telnet、RTOS 非阻塞示例、多会话收敛 |

**为什么不建议现在直接发 2.0.0：** dev 的 API 已经破坏，但“中文可用/示例可编译/配置可改”还没兑现；直接发 2.0.0 会把“重构版”坐实成“半成品”。`rc1` 既能给社区一个可测版本，又保留修正空间。

**如果只能投入 3 天：** 只做 Iteration 0 + 1，发 `v2.0.0-rc1`；不要为了赶时间把 UTF-8 做一半。半成品中文比没有更伤用户——#ICHYFI 的评论已经证明了这一点（改完中文后历史/左键坏掉，只能回滚）。

---

## 9. 需要拍板

1. **范围**：Iteration 0+1 先发 `rc1`（推荐），还是一次做 0–3 发 2.0.0？
2. **版本**：`2.0.0-rc1 → 2.0.0`（推荐），还是核心先发 2.0.0、UTF-8 放 2.1？
3. **示例**：Linux + QEMU/ESP-IDF 作为“已验证”，Arduino/STM32F4/F1 更新但标记社区维护（推荐），还是强行把 5 个 MCU 示例都纳入 CI？
4. **VFS**：核心默认不启用、Linux 拆 min/full 两个 target（推荐），还是继续默认全量？

拍板后，下一步直接按 **Iteration 0** 开始：先加 `xcmd_session_init_simple` 和根 `Makefile`/`tests/`，再迁示例；每完成一个 Iteration 跑一次全量测试，不把问题留到发布前。

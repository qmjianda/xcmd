# xcmd 迭代升级方案（2026-11）

> 结论：当前 dev 不是“缺功能”，而是**重构做完了大半、收口没做完**。这一轮不要再加 Telnet/命令树，先把 2.0.0 做成一个“能编译、能配置、中文能用、文档可信”的版本；Telnet、日志共存、权限系统放到 2.1。
>
> 版本建议：**2.0.0**。dev 已经删除旧 `xcmd_init/xcmd_task/xcmd_key_register` API，本身就是破坏性变更；继续叫 1.2.0 会让迁移者误以为可以无痛升级。

---

## 1. 现状体检

### 1.1 项目坐标

数据截至 2026-11，来源为 Gitee/GitHub API。

| 维度 | 现状 | 判断 |
|---|---|---|
| Gitee | 245 stars、64 forks、138 commits、2 open issues、1 open PR | 有真实用户，但社区规模不大，反馈很集中 |
| GitHub | 16 stars、7 forks、0 issues、1 open PR | 主要是镜像，不是主战场 |
| 默认分支 | master 停在 2023-12（8729ad1） | 两年没有把 dev 的重构发出去 |
| dev | 13 个提交，176 files，+8014/−9110 | 重构幅度大于功能增量 |
| 版本 | `VERSION "1.2.0"`，tag 只有 V1.0.0/V1.0.1 | 代码版本、tag、文档三者不一致 |
| 工程化 | 无 CI、无单元测试、无 Release | 这是当前最大的短板 |

`xcmd_new`（`D:\Project\xcmd_new`）只是同一仓库的旧快照，HEAD 为 3bdedee，比当前 dev 少 12 个提交。它不是独立项目，不建议在那边继续开发。

### 1.2 架构现状

dev 已经把原来的单文件解释器拆成六层：

```text
xcmd_session        会话、命令分发、参数解析、PRE_EXEC 事件
 ├─ xcmd_line_editor   按键、光标、历史、补全、刷新
 ├─ xcmd_term          终端能力抽象（ansi / dumb）
 ├─ xcmd_io            字节流读写抽象
 ├─ xcmd_cmd           扁平命令表
 ├─ xcmd_ext           PRE_EXEC 扩展点
 └─ extensions/vfs     挂载、FatFS/proc/dev 后端、输出重定向
```

核心 `src/` 9 个 `.c` 共 1,463 行，`inc/` 11 个头文件共 788 行。分层方向是对的，表驱动按键也比旧实现清晰；问题集中在**边界条件、配置、示例和文档**，不是架构本身。

### 1.3 必须先修的阻断性问题

| # | 问题 | 证据 | 影响 |
|---|---|---|---|
| 1 | 示例里的 `xcmd_confg.h` 根本没被包含 | [xcmd_default_confg.h](inc/xcmd_default_confg.h#L16-L18) 用 `#ifdef XCMD_CONFG_H` 包住 `#include "xcmd_confg.h"`，而 `XCMD_CONFG_H` 正是配置文件自己的宏；示例在包含 `xcmd.h`/`xcmd_session.h` 等核心头之前都没有先包含配置，所以永远进不去；`example/linux/Makefile` 也没有 `-include` | 用户改 `XCMD_LINE_MAX_LENGTH=128`、`XCMD_HISTORY_MAX_NUM=16` 全部无效，实际仍是 64/8；Arduino 配置写的是 32/0（想省 RAM），实际仍按 64/8 分配 |
| 2 | 纯空格回车会读未初始化的 `argv[0]` | [xcmd_session.c](src/xcmd_session.c#L194-L208) 在 `session_get_param` 返回 0 后仍调用 `session_cmd_match(0, argv)`；[xcmd_session.c](src/xcmd_session.c#L117-L143) 直接 `strcmp(p->name, argv[0])` | 可能 HardFault，属于 shell 主循环的必现路径 |
| 3 | `xcmd_session_exec()` 不设置当前会话 | [xcmd_session.c](src/xcmd_session.c#L227-L244) 不设 `g_current_session`、不发 `PRE_EXEC`、不处理重定向 | `xcmd_session_exec(sess, "logo")` 静默无输出；若另一个 session 正在跑，会打印到错误的会话 |
| 4 | `xcmd_session_set_prompt()` 是空实现 | [xcmd_session.c](src/xcmd_session.c#L282-L285) 是 `(void)sess; (void)prompt;`；[xcmd_session.c](src/xcmd_session.c#L191) 始终传 `XCMD_DEFAULT_PROMPT` | 自定义提示符 API 完全无效 |
| 5 | Linux 示例的写回调返回错误 | [linux_main.c](example/linux/linux_main.c#L71-L79) `while (len--)` 后 `return len;`，`size_t` 下溢成 `SIZE_MAX` | 所有写操作在错误处理路径上都被当成失败；当前显示“碰巧”还能工作 |
| 6 | Arduino / STM32F4 示例仍在调用旧 API | [arduino.ino](example/arduino/arduino.ino)、[main.c](example/stm32/MDK/stm32f4xx/user/main.c) 仍用 `xcmd_init/xcmd_task` | 这两个示例现在必然编译失败 |
| 7 | `XCMD_EXPORT_CMD` 是空宏 | [xcmd_cmd.h](inc/xcmd_cmd.h#L18) 定义为空，旧代码会“编译通过但命令不存在” | 最危险的兼容性问题：静默失效 |
| 8 | `rm -r` 并不递归 | [xcmd_vfs_cmds.c](extensions/vfs/xcmd_vfs_cmds.c#L89-L105) 只是把 `-r` 剥掉再调 `cmd_rm` | 行为与帮助文本不符；对非空目录会失败 |
| 9 | 根路径补全可能越界读 | [xcmd_vfs_complete.c](extensions/vfs/xcmd_vfs_complete.c#L47) 对空 `dir_path` 执行 `strlen(dir_path)-1` | 补全 `/foo` 这类绝对路径时可能读到 `dir_path[-1]` |
| 10 | 没有测试/CI | 根目录无 `.github/`、无 `tests/` | 上面这些问题本来一个 20 行的 host 测试就能挡住 |

### 1.4 二级问题（不阻断，但应在 2.0 收掉）

| 问题 | 证据 | 建议 |
|---|---|---|
| 配置宏两套并存 | `XCMD_LINE_MAX_LENGTH`/`XCMD_HISTORY_MAX_NUM` 与 `XCMD_LE_LINE_MAX_LEN`/`XCMD_LE_HISTORY_MAX_NUM` 各一套 | 统一为 `XCMD_*`，`XCMD_LE_*` 做别名并加 `#warning` 过渡 |
| `xcmd_ext_register` 忽略 `sess` | [xcmd_ext.c](src/xcmd_ext.c#L14-L36)，全局数组默认只有 2 个槽 | 把扩展挂到 session；或明确文档写“全局扩展，仅初始化时注册” |
| `xcmd_ext_emit` 在第一个 `handled` 后 break | [xcmd_ext.c](src/xcmd_ext.c#L24-L37) | 与“多处理器累积”的预期冲突；要么改累积，要么文档写清 |
| 命令重复注册会形成环 | [xcmd_cmd.c](src/xcmd_cmd.c#L11-L18) 直接把调用者数组的 `next` 改掉，不查重 | 注册时查重；返回 `-1`，不要静默覆盖 |
| `help` 不判空、不支持 `help <cmd>` | [xcmd_default_cmds.c](src/xcmd_default_cmds.c#L21-L29) | 判 `p->help`；支持 `help <cmd>` 与 `cmd ?` |
| `XCMD_DEFAULT_PROMPT_COLOR` 定义了但没用 | [xcmd_default_confg.h](inc/xcmd_default_confg.h#L47-L49) | 要么实现，要么删掉，避免“看起来支持” |
| `XCMD_SESSION_LOCK/UNLOCK` 没有调用点 | [xcmd_default_confg.h](inc/xcmd_default_confg.h#L55-L60) | 2.0 不要假装线程安全；文档明确“单线程主循环”，或给出 RTOS 适配示例 |
| 非 ASCII 形参名 | [xcmd_vfs.h](extensions/vfs/xcmd_vfs.h#L177) `const char *追加`，且没有定义 | 删除这个死声明；部分嵌入式编译器不接受 |
| `ls` 无条件输出 ANSI 蓝色 | [xcmd_vfs_cmds.c](extensions/vfs/xcmd_vfs_cmds.c#L41) | 通过当前 session 的 term 能力判断；dumb 终端不输出颜色 |
| `XCMD_PRINT_BUF_MAX_LENGTH` 固定 128B | [xcmd_default_confg.h](inc/xcmd_default_confg.h#L26-L28) | 长行会被截断；至少文档说明，后续考虑可配置 |

### 1.5 体积基线

用现有 `gcc -O0` 对象和 `llvm-size` 测得：

| 部分 | text | 说明 |
|---|---:|---|
| 核心 9 个 `.o` | 22,139 B | line_editor 11,004；session 6,314；cmd 1,096；default_cmds 771；term_ansi 1,339；ext 430；io 486；term 538；dumb 161 |
| `ff.o` | 34,795 B | FatFS 本体 |
| `ffunicode.o` | 176,126 B | LFN/Unicode 表，是体积大头 |
| `xcmd_vfs.o` | 7,523 B | VFS 核心 |
| 完整 `xcmder` | .text 82,852 B / .rodata 179,017 B / .bss 192,640 B | 含 128 KB RAM disk，不代表 MCU 最小配置 |

结论：**核心并不大，VFS/FatFS 才是体积和移植复杂度来源**。2.0 应把“核心”和“VFS 可选”在文档、构建和体积报告里彻底分开，避免用户以为 xcmd 本体有 80 KB。

`ffconf.h` 当前是 `FF_USE_LFN=1`、`FF_MAX_LFN=255`、`FF_LFN_UNICODE=0`、`FF_FS_RPATH=2`、`FF_VOLUMES=2`、`FF_MAX_SS=4096`。如果 2.0 要做 FatFS 中文文件名，需要把 `FF_LFN_UNICODE` 与 `FF_CODE_PAGE` 一起评估，不要只改 shell。

### 1.6 文档与示例

- [README.md](README.md) 仍是旧版：`XCMD_EXPORT_CMD`、`xcmd_key_register`、`xcmd_init(cmd_get_char, cmd_put_char)`、`xcmd_config.h`，与 dev 的 API 完全脱节。
- [AGENTS.md](AGENTS.md) 仍描述 `src/xcmd.c`、`src/xcmd_default_keys.c` 和运行期按键注册，会误导后续 AI/协作者。
- [.sisyphus/plans/complete-event-migration.md](.sisyphus/plans/complete-event-migration.md) 目标是 `XCMD_EVT_COMPLETE`/子命令/参数类型，但 55d1b4a 已经把这一套删掉，计划事实上废弃。
- [test_vfs.sh](test_vfs.sh) 硬编码 `/media/hqm/...`，不可移植，不能当测试。
- `example/arduino`、`example/stm32/MDK/stm32f4xx` 未迁移到新 API；`example/esp_idf`、`stm32/qemu`、`stm32/MDK/stm32f1xx` 已迁移。

---

## 2. 社区到底在要什么

### 2.1 直接反馈

| 来源 | 诉求 | 判断 |
|---|---|---|
| [Gitee #ICHYFI](https://gitee.com/two_salted_eggs/xcmd/issues/ICHYFI) | 中文输入；评论里进一步提出“中文命令/参数、Tab 补全二级命令、help 只列一级命令” | 真实、可复现、与代码缺陷对得上；应作为 2.0 的核心卖点 |
| [Gitee #I91EGD](https://gitee.com/two_salted_eggs/xcmd/issues/I91EGD) | Telnet/远程 shell | 作者已回复“暂时没有时间”；需求真实，但不适合塞进 2.0 |
| [Gitee PR #11](https://gitee.com/two_salted_eggs/xcmd/pulls/11) | MCU 上 `ssize_t` 宏不可用 | 对 dev 已过时（当前 `src/inc` 无 `ssize_t`），但说明“工具链可移植性”是实际痛点 |
| [Gitee PR #10](https://gitee.com/two_salted_eggs/xcmd/pulls/10) | 回退 Keil MDK 的 `ENABLE_XCMD_EXPORT` 修复 | 链接段导出在 Keil 上不可靠；7bfd86c 彻底移除它是正确方向 |
| [GitHub PR #3](https://github.com/qmjianda/xcmd/pull/3) | “历史命令功能修正”，+1364/−1510，base master | 基于旧架构，已无法直接合并；应在 2.0 发布后礼貌关闭并说明 |

### 2.2 反馈的“可信度分层”

- **高**：Gitee issue 里的中文输入/二级命令诉求——有具体操作路径，且评论里已经有人改崩过历史/左键，说明这不是“锦上添花”，而是会破坏基础体验的深水区。
- **中**：Telnet、日志共存、权限——竞品都有，但 xcmd 用户没有直接提；2.0 不做，2.1 再评估。
- **低**：star 数、fork 数本身不能证明需求；只能说明“有人关注”，不能说明“愿意为哪个功能付费/提 PR”。

一个值得注意的信号：公开 issue 里**没有**“太大/太慢”的抱怨。说明“小巧、类 Linux 手感”的定位是被认可的，不要为了功能数量把核心做重。

---

## 3. 竞品与共性痛点

### 3.1 竞品坐标

| 项目 | 约 star | 活跃度 | 定位 | 对 xcmd 的启示 |
|---|---:|---|---|---|
| [letter-shell](https://github.com/NevermindZZT/letter-shell) | 1,948 | 最后 push 2024-08 | 功能最全的国产嵌入式 shell：权限、变量、代理参数、补全 | 功能多不等于体验好；122 个 open issue 里大量是基础问题 |
| [lwshell](https://github.com/MaJerle/lwshell) | 220 | 2026-10 仍活跃 | 轻量、无堆、运行期/静态命令表 | 说明“小核 + 可选扩展”有市场；但只有基础退格/删除 |
| [MicroShell](https://github.com/marcinbor85/microshell) | 366 | 2024-06 | 极简、无堆 | 连历史/左右光标都还是 feature request，说明基础行编辑仍是空白 |
| [TinyCLI](https://github.com/dpse/tcli) | 11 | 2026-08 仍活跃 | 无动态分配、日志安全、Telnet、参数校验 | 功能取舍最值得参考：先解决“日志不打断提示符”和“每连接一个实例” |
| Zephyr shell | 17k（Zephyr） | 活跃 | 多实例、多后端、命令树、getopt、日志复用 | 成熟 shell 的“标配”清单，但也是复杂度上限 |
| ESP-IDF console | 19k（ESP-IDF） | 活跃 | linenoise + argv 分割 + argtable3 | 行编辑/解析/分发分层是正确方向；ANSI 不能假设 |

### 3.2 反复出现的痛点

1. **行编辑只做了一半**：MicroShell 的 issue #5/#6 仍是“加左右光标/历史”；很多 shell 连“粘贴一串字符”都会丢。
2. **链接段导出不可靠**：letter-shell 的 `SHELL_EXPORT_CMD` 在 ESP-IDF 被优化掉、GCC 下 `_shell_command_start/end` undefined；xcmd 自己也因 Keil 问题回退了 `ENABLE_XCMD_EXPORT`。**xcmd 已经改用显式注册，这是优势，不要走回头路。**
3. **UTF-8 是分水岭**：xcmd 的 #ICHYFI 说明中文输入不是“改个 parser”那么简单；光标、删除、历史、补全都按字节做，改一半就会把历史/左键弄坏。
4. **引号/参数解析**：letter-shell 有“双引号参数丢最后一个引号”的 issue；xcmd 的 `session_strtok` 也是手写移字符串，不支持转义/空引号。
5. **日志与提示符打架**：letter-shell 的尾行模式有死锁/死机风险；TinyCLI 用输出缓冲解决。xcmd 目前没有日志 API，2.0 至少要提供“安全打印/重绘”的原语，否则用户一加日志就花屏。
6. **阻塞 read 与 RTOS**：letter-shell 在 FreeRTOS 下 read 阻塞会导致其他任务得不到响应；xcmd 的 `xcmd_le_readline` 也是每次读 1 字节的阻塞循环。2.0 应至少把 `XCMD_IO_AGAIN/BUSY` 用起来，或明确“单线程主循环”的边界。
7. **多会话/远程连接**：Zephyr 多实例、TinyCLI 每 Telnet 连接一个实例；xcmd 有 session 抽象，但 `g_current_session`、`g_cmd_list`、`g_path_complete_cb` 都是全局，多会话还不成立。
8. **配置与移植**：xcmd 的配置包含 bug、`ssize_t`、非 ASCII 标识符、Keil 段导出，都是“代码能跑但移植失败”的典型。

### 3.3 对 xcmd 的含义

xcmd 不应该在“功能数量”上跟 letter-shell/Zephyr 竞争。它的差异化应该是：

- **零动态分配、固定缓冲**，适合 MCU；
- **5 分钟移植**：两个 I/O 回调 + 一个 session；
- **中文可用**：UTF-8 行编辑是竞品普遍没做好的空白；
- **可选 VFS**：类 Linux 的 `ls/cd/cat/mount` 是现有特色，但必须可裁剪；
- **分层清晰**：term/line editor/session/io 可独立替换。

---

## 4. 2.0 的定位与 MVP

### 4.1 一句话定位

> 给 MCU 的、零动态分配、5 分钟可移植的类 Linux shell；核心小，VFS 可选，中文能真正用起来。

### 4.2 MVP 必须同时满足

1. **移植契约稳定**：实现 `read/write` 两个回调即可跑；不强制 ANSI；不强制 RTOS。
2. **行编辑完整**：插入、删除、左右、Home/End、历史、Tab 补全、提示符、UTF-8 中文输入/删除/移动不崩。
3. **解析可预期**：双引号、反斜杠转义、空参数；纯空格行不崩。
4. **命令可组织**：扁平命令 + “子命令约定”，`help` 只列一级，`help <cmd>`/`cmd ?` 看用法。
5. **示例可信**：Linux 示例必须按 README 一次编译通过；Arduino/STM32F4/ESP-IDF/QEMU 至少再有一个 MCU 示例通过；CI 覆盖 host。
6. **文档可信**：README 的每一段代码都能跑；AGENTS.md 与新架构一致。

### 4.3 明确不做（2.0）

- Telnet/远程 shell（2.1）
- 完整命令树/参数类型系统（`XCMD_PARAM_TYPE_PATH/ENUM` 那套）
- 用户/权限/密码
- 变量导出/代理函数
- GBK/中文编码转换（只做 UTF-8，不碰代码页）
- 动态分配（扩展示例如 `ex_list` 的 `malloc` 逐步收敛，核心不引入）

### 4.4 成功指标

- 新克隆仓库，按 README 在 Linux 上 `make` 一次通过。
- `make test` 在 host 上全绿；CI 至少 Ubuntu + 一个 ARM 交叉编译。
- 中文验收用例全过（见 5.6）。
- 以同一编译选项（建议 `-Os`）记录基线，核心 text 增幅 ≤ 10%；当前 `-O0` 的 22,139 B 仅作参考。UTF-8 增量单独 ≤ 1.5 KB（ARM `-Os` 实测）。
- Gitee/GitHub 同步发布 v2.0.0 Release，附迁移说明。
- #ICHYFI 下有可下载的测试固件/可复现步骤，并得到提问者确认。

---

## 5. 实施计划

### 5.1 Epic A：工程基线（P0，先做）

**目标**：让“改坏了”立刻被发现。

- 新增 `tests/`：
  - `test_line_editor.c`：按键序列 → 缓冲/光标断言；
  - `test_session.c`：空行、纯空格、引号、转义、未知命令、`exec`；
  - `test_cmd.c`：注册/查找/重复注册/补全；
  - `test_utf8.c`：中文插入/删除/移动/宽度。
- 新增根 `Makefile` 或 `CMakeLists.txt`，提供 `make test`、`make example-linux`。
- 新增 GitHub Actions：Ubuntu 上 `gcc -Wall -Wextra -Werror` + ASan/UBSan；可选 `arm-none-eabi-gcc` 只编译核心。
- 修复所有示例编译：Arduino、STM32F4 迁移到 `xcmd_session_init/task`；`extensions/test/test.c` 清掉旧 `xcmd_print` 宏。
- 记录 size 基线（脚本输出 `size`），CI 挂报告，不阻塞合并。

**验收**：干净克隆 → `make test` 绿；Linux 示例必过，另至少一个 MCU 示例能在 CI 或文档给定工具链下编译。

### 5.2 Epic B：配置、会话与解析正确性（P0）

- 配置包含：
  - 让 `xcmd_confg.h` 在默认宏之前生效。推荐显式入口 `XCMD_CONFG_FILE`：示例构建里定义 `-DXCMD_CONFG_FILE='"xcmd_confg.h"'`，由 `xcmd.h` 在包含 default 之前 `#include XCMD_CONFG_FILE`；不定义则使用内置默认，保证库用户仍可零配置编译。不要再用“配置文件自己定义 `XCMD_CONFG_H`”这种循环判断。
  - 统一宏名：`XCMD_LINE_MAX_LENGTH`/`XCMD_HISTORY_MAX_NUM` 作为唯一入口；`XCMD_LE_*` 改为别名，保留一个版本并 `#warning`。
  - 修 `example/*/xcmd_confg.h`，确保 128/16 真的生效；更新 `XCMD_PRINT_BUF_MAX_LENGTH` 的自动推导。
- 会话：
  - `xcmd_session_exec` 与 `task` 共用一个 `session_run_line()`：设置 current、发 `PRE_EXEC`、执行、恢复重定向、清 current。
  - `set_prompt` 真正复制到 session 自己的 buffer；`task` 使用 `sess->prompt`，不再硬编码。
  - `session_cmd_match` 增加 `argc < 1 || !argv[0]` 保护；`help` 判空。
  - `xcmd_session_init_full` 的 `first_init` 改为“默认命令只注册一次”的显式 flag，并提供 `xcmd_session_deinit` 或明确不可重入。
- 解析：
  - 重写 `session_strtok`：支持 `"..."`、`\"`、`\\`、空参数 `""`；不移动原字符串，用输出缓冲。
  - 参数上限可配置；超出时返回明确错误，不静默丢弃。
- 命令/扩展：
  - `xcmd_cmd_register` 查重、查 NULL、返回错误码；不再修改调用者数组的 `next`（内部复制节点或要求静态表只注册一次）。
  - `xcmd_ext_register` 按 session 存储，或删掉 `sess` 参数并明确全局语义；二选一，不要像现在这样“有参数但不用”。
  - 删除空宏 `XCMD_EXPORT_CMD`，README 同步删除相关段落。

**验收**：空行/纯空格/`""`/`"a b"`/`a\ b` 都有测试；`exec("logo")` 有输出；自定义 prompt 生效；配置改 128/16 后 `sizeof`/行为断言通过。

### 5.3 Epic C：UTF-8 行编辑（P1，核心卖点）

不要“把 `IS_PRINT` 放宽到 0x80 以上”就结束，那会把光标/删除/历史全部弄坏。按下面做：

1. **输入状态机**
   - 增加 `utf8_len/utf8_decode/utf8_encode`（只接受合法 1–4 字节序列）。
   - 非法序列丢弃或替换为 `?`；不把半个字符写进 buffer。
   - `XCMD_USE_UTF8` 默认开启；关闭时保持纯 ASCII 行为，便于极小 ROM。

2. **存储模型**
   - buffer 仍按字节存，`length` 是字节数；新增“码点边界”遍历函数。
   - 光标位置仍用字节偏移，但所有移动/删除以“前一个/后一个码点”为单位。
   - 不引入动态数组。

3. **显示宽度**
   - 新增 `xcmd_utf8_width(cp)`：CJK/全角返回 2，组合字符返回 0，其余返回 1。
   - 刷新时按“显示列”计算，而不是字节数；`\b` 次数用显示列差。
   - prompt 宽度用“可见宽度”计算，剥离 ANSI 转义；这同时修掉现在 `prompt_len=strlen(prompt)` 的颜色错位。

4. **按键/历史/补全**
   - 左/右/Home/End/Backspace/Delete 全部走码点边界。
   - 历史按整行字节存储，不按码点截断。
   - 补全候选按字节前缀匹配；中文文件名补全先保证不崩，再谈排序。

5. **测试**
   - `中文`、`a中b`、`中` 删除、光标在中间插入、Home/End、粘贴多字节、非法字节。
   - 在 ANSI 和 dumb 两种 term 下都跑。

**验收**：中文输入/删除/左右移动/历史回放/提示符重绘全部正确；核心 text 增量 ≤ 1.5 KB（-Os，ARM 实测）。

### 5.4 Epic D：子命令、帮助、文档与发布（P1）

**子命令不引入命令树**，用约定 + 一个补全 helper。旧 `xcmd_cmd_tree_t` 用 `realloc` 在运行期建树，既有泄漏风险又把 API 做复杂，55d1b4a 删掉它是对的；不要为了“二级命令”把它整回来。

```c
static int cmd_flash(int argc, char **argv)
{
    if (argc < 2 || !strcmp(argv[1], "?")) {
        xcmd_session_print_current("usage: flash [-info|-read|-write|-erase]\r\n");
        return 0;
    }
    if (!strcmp(argv[1], "-info"))  return flash_info();
    if (!strcmp(argv[1], "-read"))  return flash_read(argc - 2, argv + 2);
    if (!strcmp(argv[1], "-write")) return flash_write(argc - 2, argv + 2);
    if (!strcmp(argv[1], "-erase")) return flash_erase(argc - 2, argv + 2);
    return -1;
}

static int complete_flash(xcmd_line_editor_t *le, const char *word, int word_id,
                          char *matches[], int max)
{
    static const char *subs[] = {"-info", "-read", "-write", "-erase"};
    (void)le; (void)word_id;
    return xcmd_complete_list(word, subs, sizeof(subs) / sizeof(subs[0]), matches, max);
}

static xcmd_cmd_t cmds[] = {
    {"flash", cmd_flash, "flash [-info|-read|-write|-erase]", complete_flash},
};
```

配套：

- `xcmd_complete_list()`：公共前缀、候选去重、最多 `max` 个。
- `help` 只列一级命令；`help flash` 与 `flash ?` 输出同一份 usage。
- 在 `example/linux` 增加 `flash` 假命令，演示二级补全；README 用同一份代码。
- README 重写：Quick Start（Linux）、Porting（两个回调）、Configuration、Commands、VFS、Migration 1.x→2.0、FAQ。
- AGENTS.md 更新为当前六层架构和测试命令。
- 归档 `.sisyphus/plans/complete-event-migration.md` 到 `doc/archive/`，标注“已被 55d1b4a 取代”。

**验收**：`help` 输出不超过一屏；`flash -i<Tab>` 能补全；README 的 Quick Start 在干净 Linux 容器里一次通过。

### 5.5 API 变更清单

| API/宏 | 2.0 变更 | 兼容性 |
|---|---|---|
| `xcmd_session_exec` | 参数改 `const char *`；内部设置 current、发 `PRE_EXEC`、处理 redirect | 源码兼容（`char *` 可传）；行为修复 |
| `xcmd_session_set_prompt` | 真正复制字符串；`get_prompt` 返回 session 自己的 buffer | 行为修复 |
| `xcmd_session_task` | 使用 `sess->prompt`，不再硬编码 | 行为修复 |
| `xcmd_cmd_register` | 签名仍是 `int`，但查重/查 NULL 并返回具体错误码；不再改写调用者数组的 `next` | 行为变严格：重复注册从“形成环”变为返回错误 |
| `xcmd_ext_register` | 绑定 session，或删掉 `sess` 参数 | 破坏性变更，需迁移说明 |
| `XCMD_EXPORT_CMD` | 删除空宏 | 直接删除，README 说明“改用显式注册” |
| `xcmd_complete_list` | 新增 | 纯增量 |
| `XCMD_LE_*` | 改为 `XCMD_*` 的别名，保留一个版本 | 过渡期兼容 |

### 5.6 测试矩阵

| 层级 | 用例 | 工具 |
|---|---|---|
| 单元 | 按键表、UTF-8 边界、参数解析、注册/查找 | host gcc + ASan/UBSan |
| 集成 | 空行、纯空格、引号、转义、未知命令、`exec`、prompt | host 测试程序 |
| 示例 | Linux `make`；Arduino 编译；STM32F4/QEMU/ESP-IDF 至少编译 | CI + 手动 |
| 硬件 | UART 中文输入、Tab、历史、`ls/cd/cat/mount` | 一块 STM32/ESP32 |
| 体积 | `size` 对比基线 | CI 报告 |

### 5.7 排期（10 个工作日）

| 天 | 内容 | 产出 |
|---|---|---|
| D1–D2 | Epic A：tests、CI、示例编译 | `make test` 绿；CI 跑起来 |
| D3–D4 | Epic B：配置、session、解析、命令注册 | P0 问题全关 |
| D5–D7 | Epic C：UTF-8 行编辑 + 测试 | 中文验收通过 |
| D8 | Epic D：子命令 helper、help、README/AGENTS | 文档可信 |
| D9 | 全量回归、体积、硬件验证 | 发布候选 |
| D10 | 版本号、CHANGELOG、tag、Release | v2.0.0 |

如果只能投入 3 天：**只做 Epic A + B，不要打 2.0 tag**，先发一个稳定版（版本号按最终策略定）。半成品的中文支持比没有更伤用户。

---

## 6. 发布与社区动作

1. **分支**：从 `dev` 切 `release/2.0`，CI 绿后合并到 `master`；不要直接在 master 上改。
2. **版本**：`VERSION "2.0.0"`；打 tag `v2.0.0`；Gitee/GitHub 同步 Release。
3. **迁移说明**：单独 `doc/migration-1.x-to-2.0.md`，列出 `xcmd_init`→`xcmd_session_init`、`xcmd_print`→`xcmd_session_print`、`XCMD_EXPORT_CMD` 删除、配置宏改名。
4. **PR 处理**：
   - GitHub #3：评论“基于旧架构，2.0 已重写历史/行编辑，感谢贡献；如仍需要请基于 dev 重开”。
   - Gitee #11：评论“dev 已无 `ssize_t`，该补丁只影响旧 master；2.0 不需要”。
5. **Issue 处理**：
   - #ICHYFI：贴 2.0 测试固件/操作步骤，请提问者复测；把“二级命令/help 分组”作为已实现项回复。
   - #I91EGD：回复“2.1 评估 Telnet，2.0 先把 session/IO 抽象稳定”。
   - 新建 issue：日志与提示符共存、RTOS 非阻塞 read、自定义按键表，作为 2.1 候选。
6. **社区验证**：在 Gitee 发一个“2.0 测试招募”issue，明确要 STM32/ESP32/Arduino 三类板子；给测试者列出 10 条验收命令。
7. **文档**：README 顶部放 3 行 Quick Start、1 张真实终端截图（含中文）、1 个“核心约 22 KB（`-O0`）/ VFS 可选”的体积表，并注明编译选项。

---

## 7. 风险与应对

| 风险 | 影响 | 应对 |
|---|---|---|
| UTF-8 显示宽度因终端而异 | 中文对齐仍可能错 | 先支持常见 CJK 宽字符；文档写“依赖终端 wcwidth 近似”；保留 `XCMD_USE_UTF8=0` |
| API 破坏性变更 | 老用户升级失败 | 2.0.0 + 迁移文档 + 一个过渡头文件（宏映射旧 API） |
| 没有本地编译链 | 改完无法自测 | CI 先行；本地用 Docker/WSL 或 GitHub Actions；不要在未编译的情况下合并 |
| 范围蔓延到 Telnet/命令树 | 2.0 再次延期 | 明确 4.3 的非目标；Telnet 只开 issue，不写代码 |
| VFS/FatFS 体积 | 用户误以为核心很大 | 核心/VFS 构建目标分离；README 体积表；核心不依赖 VFS，Linux 示例用独立 target 开启 |
| 多会话全局状态 | 远程 shell 仍不安全 | 2.0 文档明确“单会话主循环”；2.1 再把 `g_cmd_list/g_current_session` 收敛到 context |
| 示例配置改大导致 RAM 涨 | 小 MCU 放不下 | 默认仍 64/8；示例显式说明“128/16 需要多少 RAM” |

---

## 8. 需要拍板

1. **版本号**：2.0.0（推荐）还是继续 1.2.x？
2. **范围**：A+B+C+D 全做（推荐，10 天），还是先 A+B 发稳定版？
3. **Telnet**：确认 2.0 不做、2.1 评估？
4. **VFS 默认**：核心默认不启用 VFS（推荐），Linux 示例显式开启？

拍板后，下一步直接按 Epic A 开始：先写 `tests/` 和 CI，再动核心代码；每完成一个 Epic 跑一次全量测试，不把问题留到发布前。

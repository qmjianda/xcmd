# Changelog

## 2.0.0-rc2（2026-11）

### 工程

- ARM32/ARM64 QEMU user-mode 测试：`make qemu-test`，CI 增加 `qemu` job
- GitHub Actions 启用并跑绿：host / ARM 交叉 / QEMU 三组
- Linux 构建兼容新工具链：`termio.h` → `termios.h`
- 修复 CI 脚本可执行位、layering 检查
- 新增 `doc/release-2.0.0-rc2.md`

### 修复

- 本轮无核心行为变更；rc1 的架构与 VFS 修复保持不变

---

## 2.0.0-rc1（2026-11）

### 架构

- 五边界模型：kernel / input / output / transport / service
- `xcmd_io_simple_t` + `xcmd_session_init_simple()`：两个回调即可移植
- parser 抽成纯函数 `xcmd_parse_argv()`（引号/转义/空参数/超限/未闭合）
- key decoder + keymap 抽出（`xcmd_key.c` / `xcmd_keymap.c`）
- UTF-8 行编辑：码点光标、删除、历史、显示宽度、ANSI prompt 宽度
- 命令表支持 `static const`；注册表只存指针，重复注册返回 `-1`
- `xcmd_ext` hook 移入 session；redirect 不再依赖全局 current session
- `XCMD_ENABLE_INTERACTIVE=0` 的 `min` profile（exec-only，约 8.7 KB）
- `XCMD_ENABLE_UTF8=0` 的 ASCII-only 构建

### 修复

- 纯空格回车读未初始化 `argv[0]` 崩溃
- `exec()` 不设置 current session，命令输出丢失
- `xcmd_session_set_prompt()` 空实现
- `xcmd_confg.h` 不生效；`XCMD_LE_*` 与 `XCMD_*` 两套宏不一致
- `xcmd_cmd_register()` 重复注册形成环/死循环
- Linux 示例 `write` 返回值下溢
- 空行回车无新提示符
- `cat de<Tab>` 显示 `cat de/dev/`
- `/dev` 目录补全失败（dir handle 未初始化）
- 根路径补全 `dir_path[-1]` 越界
- Ctrl+U/A/E/K/C/L 因 mods 不匹配失效
- `rm -r` 不递归
- redirect 从未注册
- `ls` 在 dumb 终端输出 ANSI 颜色
- `cp`/redirect 覆盖旧文件时尾部残留（新增 `TRUNCATE`）

### 工程

- 根 `Makefile`：`test` / `sanitize` / `check-symbols` / `check-layering` / `min-size` / `arm-core` / `size`
- host 测试 + ASan/UBSan + VFS completion/rm 测试
- GitHub Actions：host + ARM 交叉编译
- 公共符号检查（112 个公共函数）
- Linux core-only / full 两个示例
- README / AGENTS / 架构模型 / 迁移文档

### 已知限制

- 单会话；无 Telnet/权限/变量/命令树/日志安全打印（2.1 候选）
- VFS 仍为实验性扩展
- MCU 示例未全部进入 CI 交叉编译

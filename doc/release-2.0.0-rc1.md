# 2.0.0-rc1 发布清单（历史）

## 发布前

- [ ] `make test`
- [ ] `make sanitize`
- [ ] `make check-symbols`
- [ ] `make check-layering`
- [ ] `make example-linux-min`
- [ ] `make example-linux`
- [ ] `make min-size`
- [ ] `make arm-core`（或 CI ARM job 绿）
- [ ] `make qemu-test`（ARM32/ARM64 user-mode）
- [ ] `VERSION` = `2.0.0-rc1`
- [ ] README / CHANGELOG / migration 文档同步
- [ ] `git status` 干净
- [ ] `.sisyphus` 过期计划已归档（可选）

## 发布

1. 从 `dev` 切 `release/2.0`。
2. 打 tag `v2.0.0-rc1`。
3. Gitee/GitHub 同步 Release，附：
   - 迁移说明链接
   - 体积表（min / shell / full）
   - 已知限制
4. 发布后把 `dev` 合回 `master`（CI 绿后）。

## Issue / PR 回复草稿

### Gitee #ICHYFI（中文输入）

> 2.0.0-rc1 已支持 UTF-8 行编辑：中文输入、删除、左右/Home/End、历史回放、提示符宽度。
> 请用 `example/linux-min` 或最新固件复测；如果仍有问题，请附终端类型和操作步骤。
> 二级命令/help 分组也已支持（扁平命令 + 子命令约定）。

### Gitee #I91EGD（Telnet）

> 2.0 先把 session / IO 抽象稳定，Telnet 放在 2.1 评估。
> 现在 `xcmd_io_t` 已可作为 transport 适配器接入，欢迎基于 2.0 提 PR。

### GitHub #3（历史命令修正）

> 感谢贡献。该 PR 基于旧架构，2.0 已重写行编辑/历史/UTF-8。
> 如果仍有需求，请基于 `dev` 重新提交。

### Gitee #11（ssize_t）

> dev/2.0 已不依赖 `ssize_t`，该补丁只影响旧 master。
> 2.0 不需要此修改，感谢反馈。

## 已知限制

- 单会话；无 Telnet/权限/变量/命令树/日志安全打印。
- VFS 仍为实验性扩展。
- MCU 示例未全部进入 CI 交叉编译。
- `min` profile 仅 `exec`，无交互输入。

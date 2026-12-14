# Linux 完整示例

这是唯一需要“完整跑起来”的示例：raw 终端 + 行编辑 + VFS/FatFS/proc/dev/redirect。
xcmd 本体行为主要靠它和 host 测试验证。

## 构建与运行

从仓库根目录：

```bash
make example-linux
./example/linux/xcmder
```

或者在当前目录：

```bash
make
./xcmder
```

## 可以试的命令

```text
help
logo
ls
mkdir test
cd test
pwd
cat /test.txt
redirect_test > /test.txt
cat /test.txt
exit
```

## 结构

- `linux_main.c`：termios raw 模式、两个回调、VFS 挂载、命令注册。
- `xcmd_confg.h`：128 字节行宽 / 16 条历史。
- `fatfs_disk_ram.c`：128 KB RAM disk，方便直接跑文件命令。
- `xcmd_proc_confg.c`：`/proc/version`、`/proc/uptime` 等示例条目。
- `ex_redirect.c`：重定向测试命令。
- `extensions/vfs/`：VFS/FatFS/proc/dev 后端（可选，核心不引用）。

## 注意

- 程序会调用 `cfmakeraw()`，退出时恢复终端；用 `exit` 正常退出。
- 如果终端不支持 ANSI，把 `xcmd_term_get_ansi_ops()` 换成
  `xcmd_term_get_dumb_ops()`。
- 只需要核心、不要 VFS 时，用 [`../linux_min/`](../linux_min/)：
  `make example-linux-min`。
- 这里的 VFS 是实验性扩展；文件命令使用固定栈缓冲，不适合超大文件。

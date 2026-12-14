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
version
logo
echo -n 1 > /dev/null
history
history -c
ls
mkdir test
cd test
pwd
cat /test.txt
hexdump /test.txt
md 0x... 16
md -w 0x... 16
mw 0x... 0x12345678
log
redirect_test > /test.txt
cat /test.txt
rx /test.bin 10     # 等待 XMODEM-CRC 发送（可用 Python 工具 put）
tx /test.txt        # XMODEM-CRC 发送文件
exec 0x... 1 2      # 调试地址调用（本示例开启，量产关闭）
exit
```

配套的 Python 工具在仓库 `tools/`：

```bash
python3 -m pip install -e tools
xcmd-tool term /dev/ttyUSB0 --elf example/linux/xcmder
```

终端内按 `Ctrl-]` 使用 `put` / `get` / `call` / `mon` / `log` 等本地命令。
`example/linux/xcmder` 以 `-no-pie` 链接并开启 `XCMD_ENABLE_DEBUG_EXEC`，
方便在桌面演示 `call` 按 ELF 符号调用函数；真实 MCU 固件默认关闭该宏。

## 结构

- `linux_main.c`：termios raw 模式、两个回调、VFS 挂载、命令注册。
- `xcmd_confg.h`：128 字节行宽 / 16 条历史；演示启用 `logo`、`cp/mv`、`mw` 与 ASCII LFN。
- `fatfs_disk_ram.c`：128 KB RAM disk，方便直接跑文件命令。
- `xcmd_proc_confg.c`：`/proc/version`、`/proc/uptime` 等示例条目。
- `ex_redirect.c`：重定向测试命令。
- `extensions/debug_cmds/`：`md` / `mw` / `hexdump` 调试命令示例（本示例开启 `mw`，量产应关闭）。
- `extensions/log/`：ring buffer 日志扩展（`log` / `log -c`）。
- `extensions/xfer/`：XMODEM-CRC 文件传输扩展（`rx` / `tx`）。
- `demo/`：桌面演示命令（`test`、`ex_list`、`net_cmds`），不进入核心库。
- `extensions/vfs/`：VFS/FatFS/proc/dev 后端（可选，核心不引用）。

## 注意

- 程序会调用 `cfmakeraw()`，退出时恢复终端；用 `exit` 正常退出。
- 如果终端不支持 ANSI，把 `xcmd_term_get_ansi_ops()` 换成
  `xcmd_term_get_dumb_ops()`。
- 只需要核心、不要 VFS 时，用 [`../linux_min/`](../linux_min/)：
  `make example-linux-min`。
- 这里的 VFS 是实验性扩展；文件命令使用固定栈缓冲，不适合超大文件。

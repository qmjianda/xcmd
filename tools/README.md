# xcmd Python 辅助串口工具

`tools/xcmd_tool` 是 xcmd 的 PC 端辅助工具：把日志、后台监控、脚本、
符号表、函数地址调用和文件传输放在主机侧，固件只保留很小的可选扩展。

## 安装 / 运行

```bash
python3 -m pip install -e tools
# 或直接：
PYTHONPATH=tools python3 -m xcmd_tool --help
```

安装后入口命令为 `xcmd-tool`（`xcmd-term` 是同一入口的别名）。

依赖：`pyserial`（必选）；`pyelftools` 可选（没有时自动尝试 `nm` 解析 ELF）。

## 子命令

```bash
# 交互终端
xcmd-tool term /dev/ttyUSB0 -b 115200 --elf build/firmware.elf --match 'panic|assert'

# 无界面后台监控（持续写日志，命中规则时打印）
xcmd-tool monitor /dev/ttyUSB0 --match 'panic|assert' --log-dir xcmd-logs

# 查看/过滤日志
xcmd-tool log view xcmd-logs/session-*.log --grep 'panic' --tail 50
xcmd-tool log view xcmd-logs/session-*.log --strip-ansi

# 生成符号表 JSON（可选，也可以把 --elf 直接传给 term）
xcmd-tool symbols build/firmware.elf -o build/firmware.symbols.json

# 列出串口
xcmd-tool list
```

默认日志写在当前目录 `xcmd-logs/`，每会话产生带时间戳的 `.log`（可读文本）
和 `.raw`（原始 RX）。可用 `--log-dir`、`--no-log`、`--no-raw-log` 调整。

## 终端交互

连接后自动发送 `version` 读取固件能力行：

```text
caps: input=editor interactive=1 ...
caps: input=line interactive=0 ...
caps: input=none interactive=0 ...
```

- `input=editor`（完整固件）：透明透传，保留 MCU 自己的行编辑/ANSI/UTF-8；
- `input=line`（min + 极简收行）：Python 提供本地行编辑、历史、UTF-8、
  Tab 补全和提示符，按回车把完整一行发给固件；
- `input=none`（纯 exec min）：提示用户开启 `XCMD_ENABLE_LINE_INPUT`。

也可用 `--mode auto|editor|line|none` 手动指定；旧固件没有 `caps:` 行时
按 `--mode` 或版本输出回退。

按 `Ctrl-]` 进入本地命令模式（`xcmd> `）：

```text
help
put local.bin /data.bin     # XMODEM-CRC 上传（需要固件 rx）
get /log.txt ./log.txt      # XMODEM-CRC 下载（需要固件 tx）
call main 1 2               # 按符号/地址调用（需要固件 exec）
mon add panic|assert        # 添加终端内监控规则
mon                         # 查看规则与命中数
log                         # 查看当前日志路径
mode                        # 查看模式/能力
quit
```

本地命令模式下 `put`/`get` 支持进度显示；文件传输期间二进制协议字节不会
混入文本日志。

## 脚本 API

```python
from xcmd_tool import XcmdClient, SymbolTable

symbols = SymbolTable.load("build/firmware.elf")
with XcmdClient("/dev/ttyUSB0", baud=115200, symbols=symbols) as dev:
    dev.probe()
    print(dev.mode, dev.caps)
    assert dev.call("fixture_sum4", 1, 2, 3, 4) == 10
    dev.put_file("local.bin", "/data.bin", progress=lambda s, t: print(s, t))
    dev.get_file("/log.txt", "log.txt")
```

`XcmdClient` 主要方法：`probe()`、`write_line()`、`expect()`、`call()`、
`stat_size()`、`put_bytes/put_file()`、`get_bytes/get_file()`。
`expect(regex, timeout)` 返回 `(match, text)`，用于自定义交互流程。

## 固件侧最小配置

### 1. min profile 极简收行（让 Python 代替行编辑器）

```c
#define XCMD_ENABLE_INTERACTIVE 0
#define XCMD_ENABLE_LINE_INPUT  1   /* 只收完整行，不 echo/prompt/编辑 */
```

`XCMD_ENABLE_LINE_INPUT` 默认 0；它只做“累积字节 -> 遇到 CR/LF 执行”，
不链接 line editor/key/utf8。`version` 自动输出对应 `caps:` 行。

### 2. 文件传输（基于 VFS）

链接 `extensions/xfer/xcmd_xfer.c`，在应用初始化时调用：

```c
#include "xcmd_xfer.h"
xcmd_xfer_register_cmds();   /* rx <path> [size] / tx <path> */
```

使用 XMODEM-CRC 128 字节块，静态 128 字节缓冲。`rx` 的 `size` 参数用于
裁剪最后一块的 0x1A 填充；Python `put`/`get` 会自动处理。可通过
`XCMD_ENABLE_XFER_RX` / `XCMD_ENABLE_XFER_TX` 单独裁剪，可用
`XCMD_XFER_GET_TICK_MS()` 接入平台毫秒 tick，或使用默认轮询超时。
扩展依赖 VFS，单次传输会阻塞当前 shell 任务。

### 3. 按地址调用函数（调试用，默认关闭）

链接 `extensions/debug_cmds/xcmd_debug_cmds.c` 并设置：

```c
#define XCMD_ENABLE_DEBUG_EXEC 1
```

命令：`exec <addr> [arg0] [arg1] [arg2] [arg3]`。最多 4 个整数/指针参数，
返回 `ret=0x...`。Cortex-M 地址需保留 Thumb 位（ELF 符号表里的值通常已保留）。
不支持浮点/结构体/64 位参数。任意调用可能阻塞或让固件崩溃，**仅调试固件开启**。
构建时请保留符号（不要 strip；必要时关闭 LTO 或加 `used`），Python 工具用
`SymbolTable` 从 ELF/JSON 解析函数名并转换成地址发送。

## 测试

```bash
make tools-test
```

会编译 `build/tool_fixture`（min+line-input+VFS+XMODEM+exec 的 C 主机夹具），
运行 `tools/tests/` 下的 pytest：协议、caps、行编辑、日志、监控、符号、
以及通过管道对真实 C 夹具做端到端 `probe/call/put/get` 测试。

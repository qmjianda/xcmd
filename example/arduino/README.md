# Arduino 适配片段

这是一个最小 Arduino 适配：只用 `Serial` 实现 `get_char` / `put_char`，不包含任何
Arduino 核心库或厂商源码。xcmd 的 `src/`、`inc/` 由 `init.py` 复制到 sketch 目录。

## 快速开始

```bash
cd example/arduino
python3 init.py
```

然后用 Arduino IDE 打开 `arduino.ino`：

1. 选择开发板和端口。
2. 编译上传。
3. 打开串口监视器，波特率 **115200**。
4. 换行选择 `CR` 或 `CRLF`（两者 xcmd 都识别）。
5. 输入 `help`、`logo`。

## 为什么需要 init.py

Arduino IDE 只编译 sketch 目录内的源文件。`init.py` 会把仓库的 `src/*.c` 和
`inc/*.h` 复制到当前目录；`python3 init.py clean` 只删除这些复制过来的文件，
不会删除你自己添加的 `.ino`、`README.md`、`xcmd_confg.h` 等文件。

## 配置

`xcmd_confg.h` 默认：

```c
#define XCMD_LINE_MAX_LENGTH   32
#define XCMD_HISTORY_MAX_NUM   0
#define XCMD_PARAM_MAX_NUM     8
```

- Arduino Uno 只有 2 KB SRAM，`HISTORY=0`、行宽 32 是保守配置。
- 如果 RAM 够（Mega/ESP32），可以提高到 64/4 或 128/8。
- 配置通过 `.ino` 顶部的 `XCMD_CONFG_FILE` 显式包含；改完重新编译全部文件。

## 接线

- Uno/Nano/Mega：USB 线即可，`Serial` 就是硬件 UART。
- 使用 `Serial` 为 USB CDC 的板子（如 32u4、ESP32-S3）也可以，但注意上传/复位时
  串口会重新枚举。
- 只接 TX/RX 的外置 USB-TTL：TX→RX、RX→TX、GND 共地，电平 3.3 V/5 V 按板子要求。

## 验证结果

已用 `arduino-cli 1.6.0` + `arduino:avr 1.8.8` 对 Arduino Uno 目标编译通过：

```text
Sketch uses 12002 bytes (37%) of program storage space. Maximum is 32256 bytes.
Global variables use 1143 bytes (55%) of dynamic memory,
leaving 905 bytes for local variables. Maximum is 2048 bytes.
```

这是编译级验证；未在真实 Uno 上运行。需要交互验证时可用 Wokwi。

运行验证（simavr）：

```bash
sudo apt-get install libsimavr-dev libsimavrparts1
python3 scripts/verify_examples.py arduino \
  --arduino-cli "$(command -v arduino-cli)"
```

已通过：提示符、`help`、`logo`、UTF-8 输入回显、退格、Tab、长行。
Arduino 配置 `HISTORY=0`，因此不测历史。日志在 `build/verify/arduino_simavr.log`。

## 常见问题

| 现象 | 检查 |
|---|---|
| 串口无输出 | 波特率是否 115200；是否选对板子/端口 |
| 中文乱码 | 串口监视器是否 UTF-8；不要用 `& 0x7F` 处理接收字节 |
| 光标/颜色乱码 | 终端不支持 ANSI；把 `xcmd_term_get_ansi_ops()` 换成 `xcmd_term_get_dumb_ops()` |
| 编译找不到 `xcmd.h` | 是否先运行了 `python3 init.py` |
| 上传后不断重启 | 栈/RAM 不足；降低行宽或关闭历史 |

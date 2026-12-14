# 无开发板时的可选仿真指南

> **重要：xcmd 的正确性验证不需要 MCU 仿真。**
> parser、行编辑、历史、补全、UTF-8、session、命令注册都在 host 测试里验证；
> MCU 仿真只用于验证“适配层能否启动/收发”，属于可选的 smoke test，不是发布门槛。
>
> 本文件面向“没有开发板，但想看一眼真实串口控制台”的场景。
> 原则：xcmd 只依赖一条 UART 字节流，选仿真器时只看它能否提供可读可写的串口控制台。
>
> 仓库已把主机/仿真运行验证做成脚本：
> `make verify-all`（ESP-IDF QEMU、Arduino simavr、FreeRTOS POSIX、RT-Thread simulator），
> 结果记录在 [`example-verification.md`](example-verification.md)。

---

## 0. 先区分两种 QEMU

| 用法 | 当前仓库 | 能验证什么 | 不能验证什么 |
|---|---|---|---|
| QEMU user-mode | `make qemu-test`（`qemu-arm` / `qemu-aarch64`） | 在 ARM Linux 用户态跑 host 测试 | 不模拟 MCU、不模拟 UART |
| QEMU system-mode | `qemu-system-arm` | 模拟 Cortex-M 板级、UART | 外设模型有限，板型必须匹配 |

`make qemu-test` 不是 MCU 仿真。只有想做适配层 smoke test 时，才需要
**system-mode**、Renode 或 Wokwi；xcmd 本体验证不需要它们。

---

## 1. 可选组合

以下是“想跑一下适配层”时可用的组合，**不是必须项**：

| 平台 | 首选 | 备选 | UART | CI 友好度 |
|---|---|---|---|---|
| Linux | 原生运行 / pty / Docker | QEMU user-mode | 原生 | 高 |
| Arduino AVR | Wokwi（交互） | simavr + arduino-cli（CI）、Tinkercad、SimulIDE | 有 | 中 |
| ESP32 | Espressif QEMU | Wokwi | 有 | 高 |
| STM32F103 | Wokwi Blue Pill | Renode（RCC 模型较弱）、Keil Simulator、qemu_stm32 旧分支 | 有 | 中 |
| STM32F4 | Renode | QEMU `netduinoplus2`（F405，非原板）、Keil Simulator、Proteus | 有 | 高 |
| 通用 Cortex-M | QEMU `lm3s6965evb` / `mps2-an385` + semihosting | Arm FVP / Renode | 需移植 | 高 |

> 结论：**如果要做可选的适配层 smoke test，STM32F4 用 Renode，STM32F103 用 Wokwi，
> ESP32 用 Espressif QEMU，Arduino 用 Wokwi（交互）+ simavr（CI），Linux 用原生。**
> 这套组合可以免费用于开源项目（Wokwi 开源社区版 0 元，含 50 CI 分钟/月）。

---

## 2. Linux：不需要仿真器

xcmd 的完整示例本来就是 Linux 原生程序：

```bash
make example-linux
./example/linux/xcmder
```

CI 里直接在 Ubuntu runner 上跑即可。需要“干净终端”时用 Docker：

```bash
docker run --rm -it -v "$PWD:/work" -w /work ubuntu:24.04 \
  bash -lc 'apt-get update && apt-get install -y build-essential && make example-linux'
```

优点：最接近真实用户环境，行编辑/UTF-8/补全/VFS 都能验证。
缺点：验证不了 MCU 的 UART 中断、环形缓冲和栈大小。

---

## 3. Arduino：Wokwi / simavr

### 3.1 Wokwi（推荐交互验证）

Wokwi 支持 Arduino Uno、Nano、Mega，带串口监视器，可以直接输入 `help`、`logo`、
中文参数，观察 ANSI 光标移动。

步骤：

1. 先在本地执行 `python3 example/arduino/init.py`，把 `src/`、`inc/` 复制到 sketch 目录。
2. 打开 <https://wokwi.com/>，新建 Arduino Uno 项目，把 `arduino.ino` 和复制出来的 `.c/.h`
   一起放到项目中。
3. 串口监视器设为 **115200**，换行设为 `CR` 或 `CRLF`。
4. 输入 `help`、`logo`、`example -s 中文` 验证。

Wokwi 的串口监视器支持 ANSI 颜色；如果行编辑光标错位，把 `xcmd_term_get_ansi_ops()`
换成 `xcmd_term_get_dumb_ops()` 做对比。

### 3.2 simavr + arduino-cli（推荐 CI）

```bash
sudo apt-get install -y simavr
arduino-cli core install arduino:avr
arduino-cli compile --fqbn arduino:avr:uno --output-dir /tmp/uno example/arduino
simavr -m atmega328p -f 16000000 /tmp/uno/arduino.ino.elf
```

simavr 会把 UART 映射到 pty（启动日志里会打印 `/dev/pts/N`），用 `picocom` 连接即可：

```bash
picocom -b 115200 /dev/pts/N
```

注意：

- simavr 不模拟 USB CDC；请用 Uno/Nano 这类硬件 UART 板型。
- Arduino 示例配置是 `LINE=32 / HISTORY=0`，Uno 的 2 KB SRAM 比较紧；如果栈溢出，
  先用 Mega 或把行宽降到 24。
- Tinkercad Circuits 也能模拟 Uno 串口，但只适合单文件演示，不适合 xcmd 多文件工程。

---

## 4. ESP32：Espressif QEMU

Espressif 维护了官方 QEMU 分支，`idf.py` 已集成，能模拟 UART 控制台：

```bash
. $IDF_PATH/export.sh
python $IDF_PATH/tools/idf_tools.py install qemu-xtensa qemu-riscv32

cd example/esp_idf
idf.py set-target esp32
idf.py qemu monitor
```

`idf.py qemu monitor` 会构建、启动 QEMU，并把 IDF Monitor 接到模拟 UART 上；
可以直接输入 `help`、`logo`，验证 UTF-8 和行编辑。

CI 可用官方 Docker 镜像：

```yaml
container: espressif/idf:release-v5.4
steps:
  - run: idf.py -C example/esp_idf qemu
```

注意：

- 当前示例默认 `esp32` 目标；换 ESP32-S3/C3 时用 `idf.py set-target esp32s3`，
  并安装对应的 `qemu-xtensa` / `qemu-riscv32`。
- QEMU 对 Wi-Fi/蓝牙/BLE 的模拟不完整；xcmd 示例不依赖这些。
- Wokwi 也支持 ESP32/ESP-IDF，适合做浏览器里的交互 demo；CI 分钟数有限。

---

## 5. STM32F4：Renode（可选）

Renode 支持 `platforms/cpus/stm32f4.repl`，包含 USART、GPIO、RCC、NVIC 等模型，
可以加载你自己工程编译出的 `.elf`。

> 仓库不提供完整 STM32 工程。把 [`example/stm32/`](../example/stm32/) 的
> SPL/HAL 适配片段放进你的 CubeMX/Keil/SPL 工程，编译出 ELF 后再交给 Renode。

最小 `.resc`：

```text
mach create "stm32f4"
machine LoadPlatformDescription @platforms/cpus/stm32f4.repl
sysbus LoadELF @path/to/firmware.elf
sysbus.usart1 CreateTerminalBackend
start
```

运行：

```bash
renode -e "include @stm32f4.resc"
```

或用 Renode 的 Robot Framework 关键字做自动化：

```robotframework
*** Test Cases ***
Shell Boots
    Create Terminal Tester    sysbus.usart1
    Wait For Prompt On Uart   "-> "    timeout=5
    Write Line To Uart        "help"
    Wait For Line On Uart     "help"   timeout=2
```

GitHub Actions 直接用官方 action：

```yaml
- uses: antmicro/renode-test-action@v4
  with:
    tests-to-run: tests/renode/*.robot
```

优点：免费开源、可脚本化、可进 CI、能加载真实 ELF。
限制：外设模型是功能级，不保证时序/电气特性；STM32F4 的 RCC/USART 模型较完整，
但仍建议至少做一次真机 smoke test。

---

## 6. STM32F103：Wokwi Blue Pill（可选）

Wokwi 支持 **STM32F103C8（Blue Pill）**，已实现 RCC、GPIO、USART、EXTI 等 xcmd
需要的外设；USART1 对应 **PA9(TX) / PA10(RX)**，正好匹配
[`example/stm32/`](../example/stm32/) 的接线说明。

在线/VS Code 使用：

1. 新建 `board-stm32-bluepill` 项目。
2. 串口监视器接线：
   - `stm32:A9` → `$serialMonitor:RX`
   - `stm32:A10` → `$serialMonitor:TX`
3. 加载固件。Wokwi for VS Code 支持 STM32 的 `.elf/.hex/.bin`：
   ```toml
   [wokwi]
   version = 1
   elf = "build/firmware.elf"
   firmware = "build/firmware.hex"
   ```
4. 串口设为 **115200 8N1**，输入 `help`。

注意：

- Wokwi 在线项目通常走 Arduino/PlatformIO 工程；Keil 工程可以在本地编译后，
  用 VS Code 版加载 `.elf`（STM32 支持 `.elf/.hex/.bin`）。
- Wokwi 的 USART1（PA9/PA10）支持最好；USART2 重映射在历史上支持较弱。
- Wokwi 社区版对开源项目免费；CI 有 50 分钟/月额度。
- Renode 也有 `platforms/cpus/stm32f103.repl`，但 RCC 模型较弱，时钟初始化可能卡住；
  F103 优先 Wokwi，F4 优先 Renode。

---

## 7. STM32 的其它选择

| 工具 | 适用 | 优点 | 限制 |
|---|---|---|---|
| Keil µVision Simulator | 已有 MDK 工程 | 无需改工程；Serial Window 可收发 | 自动化弱；需 Keil 许可；外设模型有限 |
| QEMU `netduinoplus2` | STM32F405/F4 类 | 免费、快 | 不是 F427 原板，UART/引脚映射需改；不能直接跑 F103 |
| Proteus | 图形化演示 | 有虚拟终端/示波器 | 商业授权；模型版本滞后；不适合 CI |
| Renode F103 | 脚本化 F1 | ELF + UART + CI | RCC 模型弱，可能需要补 tag/模型 |

> 仓库不再保留完整 `stm32/qemu` 或 Keil 工程。STM32 只提供
> [`example/stm32/`](../example/stm32/) 下的 SPL/HAL 适配片段；需要仿真时，
> 把片段放进你自己的工程编译出 ELF，再交给 Renode/Wokwi。

---

## 8. 通用 Cortex-M：QEMU + semihosting

如果目标不是具体板子，而是“证明 xcmd 能在 Cortex-M 上跑”，可以用 QEMU 的通用机器：

```bash
qemu-system-arm -M lm3s6965evb -kernel firmware.elf -serial stdio
# 或
qemu-system-arm -M mps2-an385 -kernel firmware.elf -serial stdio
```

这两种机器都有 UART，但固件必须按对应板子的链接脚本和外设地址编译，不能直接把
STM32 的 `.bin` 丢进去。另一个办法是使用 **ARM semihosting**：把 `get_char/put_char`
映射到 `SYS_READ/SYS_WRITE`，在 QEMU 里用 `-semihosting-config` 跑，CI 很稳定。
代价是需要一个专门的“semihosting 移植文件”，适合架构测试，不适合当板级参考代码。

---

## 9. 建议的验证分级

给每个 example 标注验证级别，避免“能编译”被误解成“真机验证”：

| 级别 | 含义 | 工具 |
|---|---|---|
| L0 编译 | 头文件/API/链接脚本正确 | `arm-none-eabi-gcc`、Arduino CLI、`idf.py build` |
| L1 host 行为 | 解析/行编辑/历史/UTF-8 | Linux 原生 + host 测试 |
| L2 仿真启动 | 能启动、打印提示符、收发命令 | Renode / Wokwi / QEMU |
| L3 真机 | UART 中断、栈、时序、终端兼容 | 至少一块开发板 |

建议的 L2 自动验收用例（每个平台同一套）：

1. 启动后出现提示符 `-> `。
2. `help` 输出命令列表。
3. `logo` 输出版本信息。
4. `example -s 中文` 原样回显 UTF-8。
5. 输入 `a中b`，左移、Backspace/Delete、Home/End 不崩。
6. 上/下箭头回放历史。
7. Tab 补全命令。
8. 接近 `XCMD_LINE_MAX_LENGTH` 的长行不越界。
9. 非法 UTF-8 字节不崩。
10. 连续回车/纯空格行不崩。

---

## 10. 仿真验证不了什么

- UART 波特率误差、帧错误、溢出、DMA、FIFO 深度。
- NVIC 优先级、中断延迟、临界区时序。
- RCC/时钟树、低功耗、看门狗、USB CDC。
- 真实终端（SecureCRT、PuTTY、minicom、Windows Terminal）的 ANSI/UTF-8 差异。
- 电气电平、RS-232/RS-485 收发器、隔离。
- 栈深度和链接脚本在真实芯片上的边界。

因此最终仍建议至少做一次“每类一块板”的 smoke test：
STM32F103 最小系统板、STM32F4 Discovery/Nucleo、ESP32 DevKit、Arduino Uno/Nano
都不贵；社区也可以帮忙复测。

---

## 11. 对本仓库的建议

xcmd 本体继续以 host 测试为主，仿真只做可选补充：

1. **host 测试**：`make test` / `make sanitize` 是 xcmd 的正确性门槛。
2. **适配片段**：`example/arduino/`、`example/esp_idf/`、`example/stm32/` 只保留
   最小 `get_char`/`put_char` 适配，用官方 SDK 做编译检查。
3. **RTOS 适配**：FreeRTOS 用 POSIX port、RT-Thread 用 `bsp/simulator`（Linux），
   在主机上跑，不做 MCU 寄存器级仿真。
4. **可选运行验证**：`make verify-all` 跑 ESP-IDF QEMU、Arduino simavr、
   FreeRTOS POSIX、RT-Thread simulator；结果与限制见
   [`example-verification.md`](example-verification.md)。

Arduino 可用 `arduino-cli` 做编译检查；ESP-IDF 用 `idf.py build`；STM32 SPL/HAL
用你自己的工程编译。仿真不是必须项，也不进入发布门槛。

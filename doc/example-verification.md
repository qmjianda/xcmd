# 软件栈适配片段验证记录

> 目的：区分“语法检查”“真实 SDK 编译”“真机验证”，避免把编译通过说成硬件验证。
>
> 本文只验证 `example/` 下的适配片段；xcmd 本体的正确性由 `make test` / `make sanitize` 覆盖。

## 环境

- Linux: Ubuntu 22.04, gcc 11.4
- Arduino CLI: 1.6.0
- Arduino AVR core: 1.8.8
- STM32 SPL: STM32F10x StdPeriph V3.5.0 头文件（从 git 历史 `v2.0.0-rc2` 取出）
- STM32 HAL: STM32CubeF1 `Drivers/STM32F1xx_HAL_Driver`
- ESP-IDF: `release/v5.4`, target `esp32`
- FreeRTOS: FreeRTOS-Kernel `main`，POSIX port
- RT-Thread: RT-Thread `master`，`bsp/simulator`（Linux）
- simavr: 1.6+dfsg-3, libsimavr-dev / libsimavrparts1
- pexpect 4.9.0, pyserial 3.5
- ARM 语法检查: `arm-linux-gnueabi-gcc`
- 日期: 2026-12-13

> RTOS 适配优先跑该 RTOS 的 Linux/POSIX port，不在 MCU 仿真里验证寄存器配置。
> STM32 SPL/HAL 只做编译级检查；不把 QEMU/Renode 的寄存器行为当验收项。

---

## 1. Linux（真实构建）

```bash
make test
make example-linux
make example-linux-min
make example-minimal
make min-size
```

结果：

- `make test`：全部通过
- `make example-linux`：构建通过
- `make example-linux-min` / `make example-minimal`：构建通过
- `make min-size`：text 8,737 B

---

## 2. Arduino Uno（真实 SDK 编译）

```bash
cd example/arduino
python3 init.py
arduino-cli compile --fqbn arduino:avr:uno .
python3 init.py clean
```

结果：

```text
Sketch uses 12002 bytes (37%) of program storage space. Maximum is 32256 bytes.
Global variables use 1143 bytes (55%) of dynamic memory, leaving 905 bytes for local variables.
Maximum is 2048 bytes.
```

说明：

- 这是真实 `arduino-cli` + `arduino:avr` 编译，不是 stub。
- 配置为 `XCMD_LINE_MAX_LENGTH=32`、`XCMD_HISTORY_MAX_NUM=0`。
- 未在真实 Uno 上运行；Wokwi 可作为可选的交互验证。

---

## 3. STM32 SPL（真实头文件，语法检查）

```bash
arm-linux-gnueabi-gcc -std=c99 -mcpu=cortex-m3 -mthumb -fsyntax-only \
  -Iinc -Iexample/stm32 \
  -I<SPL>/Libraries/STM32F10x_StdPeriph_Driver/inc \
  -I<SPL>/Libraries/CMSIS/Include \
  -I<SPL>/User \
  -DUSE_STDPERIPH_DRIVER -DSTM32F10X_MD \
  -DXCMD_CONFG_FILE='"xcmd_confg.h"' \
  example/stm32/spl_port.c
```

结果：通过。

说明：

- 使用真实 SPL/CMSIS 头文件，不是手写 stub。
- 只做编译级检查，未链接、未烧录、未在 STM32 上运行。
- 真实工程请用 `arm-none-eabi-gcc` + 你自己的启动文件/链接脚本。

---

## 4. STM32 HAL（真实头文件，语法检查）

```bash
arm-linux-gnueabi-gcc -std=c99 -mcpu=cortex-m3 -mthumb -fsyntax-only \
  -Iinc -Iexample/stm32 \
  -I<CubeF1>/Drivers/STM32F1xx_HAL_Driver/Inc \
  -I<CubeF1>/Drivers/CMSIS/Device/ST/STM32F1xx/Include \
  -I<CubeF1>/Drivers/CMSIS/Include \
  -DSTM32F103xB -DUSE_HAL_DRIVER \
  -DXCMD_CONFG_FILE='"xcmd_confg.h"' \
  example/stm32/hal_port.c
```

结果：通过。

说明：

- 使用真实 STM32CubeF1 HAL 头文件。
- `main.h` 是测试用最小头文件，只声明 `huart1`。
- 未做 CubeMX 工程构建、链接、运行。

---

## 5. FreeRTOS（真实头文件，语法检查）

```bash
gcc -std=c99 -fsyntax-only -Wall -Wextra \
  -Iinc \
  -I<FreeRTOS-Kernel>/include \
  -I<FreeRTOS-Kernel>/portable/ThirdParty/GCC/Posix \
  -I<freertos-config> \
  example/freertos/port.c
```

结果：通过。

说明：

- 使用真实 FreeRTOS-Kernel `FreeRTOS.h` / `queue.h` / `task.h` 和 POSIX port 头文件。
- `board_uart_write()` 由用户实现；本检查只验证适配层类型和 API。
- 已在 FreeRTOS POSIX port 上运行验证，见 8.3。

---

## 6. RT-Thread（真实头文件，语法检查）

```bash
gcc -std=c99 -fsyntax-only -Wall -Wextra \
  -Iinc \
  -I<rt-thread>/include \
  -I<rt-thread>/components/drivers/include \
  -I<rtthread-config> \
  example/rt-thread/port.c
```

结果：通过。

说明：

- 使用真实 RT-Thread `rtthread.h` / `rtdevice.h`。
- 测试用最小 `rtconfig.h` 打开设备、IPC、串口等选项。
- 已在 RT-Thread Linux simulator 上运行验证，见 8.4。

---

## 7. ESP-IDF（真实构建）

使用官方 ESP-IDF `release/v5.4`：

```bash
cd /tmp/opencode/esp-idf
./install.sh esp32
. ./export.sh

cd /mnt/d/Project/xcmd/example/esp_idf
idf.py set-target esp32
idf.py build
```

结果：通过。

```text
Successfully created esp32 image.
Generated .../example/esp_idf/build/esp_idf.bin
esp_idf.bin binary size 0x2f200 bytes.
Smallest app partition is 0x100000 bytes.
0xd0e00 bytes (82%) free.
Project build complete.
```

> 不同 `sdkconfig` 下镜像大小会变化（另一次构建为 `0x2f650`，仍有约 81% 空闲），
> 但都远小于 app 分区。

说明：

- CMake 组件注册、跨目录 `SRCS`、`XCMD_CONFG_FILE` 都实际走通了。
- 构建中发现 `extensions/test/test.c` / `extensions/ex_cmds/ex_cmds.c` 的命令表少一个
  已弃用 `next` 字段初始化；已补 `NULL`，复验后无该警告。
- `idf.py set-target` 会改写 `sdkconfig`；验证后已恢复仓库原文件，避免把生成配置混入改动。
- 输出中仅有文件系统时钟偏移（clock skew）警告，不是代码问题。

---

## 8. 运行验证（QEMU / simavr / POSIX）

运行验证已脚本化：

```text
scripts/verify_examples.py       # 统一入口
scripts/simavr_uart_harness.c    # simavr UART pty harness
scripts/requirements-verify.txt  # pexpect / pyserial
```

```bash
pip install -r scripts/requirements-verify.txt

make verify-esp-idf
make verify-arduino
make verify-examples
```

日志写到 `build/verify/`。本次 `make verify-examples` 全部通过。

### 8.1 ESP-IDF QEMU

前置：

```bash
export IDF_PATH=/path/to/esp-idf
. $IDF_PATH/export.sh
python $IDF_PATH/tools/idf_tools.py install qemu-xtensa
```

执行：

```bash
python3 scripts/verify_examples.py esp-idf --idf-path "$IDF_PATH"
```

结果：全部通过。

```text
PASS  boot/prompt
PASS  help
PASS  logo
PASS  utf8
PASS  backspace
PASS  history
PASS  tab
PASS  ctrl-u
PASS  long-line
PASS  invalid-utf8
```

说明：

- 通过 `idf.py qemu` 的串口控制台驱动 REPL。
- `utf8` 用 `example -s 中文` 验证参数原样回显。
- `history` 在 ESP32 配置 `HISTORY=16` 下验证。
- 脚本会备份/恢复 `example/esp_idf/sdkconfig`，不会把生成配置留进仓库。
- 日志：`build/verify/esp_idf_qemu.log`。

### 8.2 Arduino simavr

前置：

```bash
arduino-cli core install arduino:avr
sudo apt-get install libsimavr-dev libsimavrparts1
```

执行：

```bash
python3 scripts/verify_examples.py arduino \
  --arduino-cli "$(command -v arduino-cli)"
```

结果：全部通过（Arduino Uno，未触发 Mega fallback）。

```text
PASS  help
PASS  logo
PASS  utf8
PASS  backspace
PASS  tab
PASS  long-line
```

说明：

- 官方 `simavr` 不暴露 UART pty；脚本用 `libsimavr` 编译一个最小 harness，连接
  `/dev/pts/N` 后驱动 REPL。
- Arduino 配置 `HISTORY=0`，因此不测历史；`utf8` 用 `help 中文` 验证输入回显
  （命令本身不存在，但 UTF-8 字节未损坏）。
- Uno 运行通过；脚本保留 Mega fallback（`arduino:avr:mega` + `atmega2560`），
  当前未触发。
- 日志：`build/verify/arduino_simavr.log`。

### 8.3 FreeRTOS POSIX port

这不是 MCU 仿真，而是 FreeRTOS 自己的 Linux/POSIX port：

```bash
export FREERTOS_PATH=/path/to/FreeRTOS-Kernel
make verify-freertos
```

结果：全部通过。

```text
PASS  freertos/boot-prompt
PASS  freertos/help
PASS  freertos/logo
PASS  freertos/utf8
PASS  freertos/backspace
PASS  freertos/history
PASS  freertos/tab
PASS  freertos/ctrl-u
PASS  freertos/long-line
PASS  freertos/invalid-utf8
```

说明：

- 真实 FreeRTOS-Kernel + POSIX port 在 Linux 上运行。
- 一个 feeder task 从 stdin 取字节，调用 `xcmd_freertos_rx_isr()`，模拟板上的 UART RX 中断。
- 不验证 STM32/NVIC/UART 寄存器。
- 日志：`build/verify/freertos_posix.log`。

### 8.4 RT-Thread Linux simulator

使用 RT-Thread 的 `bsp/simulator`（Linux 进程），不模拟 MCU 寄存器：

```bash
export RTTHREAD_PATH=/path/to/rt-thread
sudo apt-get install scons libsdl2-dev
make verify-rt-thread
```

结果：全部通过。

```text
PASS  rt-thread/boot-prompt
PASS  rt-thread/help
PASS  rt-thread/logo
PASS  rt-thread/utf8
PASS  rt-thread/backspace
PASS  rt-thread/history
PASS  rt-thread/tab
PASS  rt-thread/ctrl-u
PASS  rt-thread/long-line
PASS  rt-thread/invalid-utf8
```

说明：

- 脚本把 RT-Thread 需要的目录复制到 `build/verify/rtthread`，关闭 finsh，加入 xcmd
  application，再用 `scons` 构建、运行。
- 模拟器 BSP 的串口设备名是 `"console"`；真实板子上通常用 `"uart1"`。
- 不验证 UART/GPIO/时钟寄存器。
- 日志：`build/verify/rtthread_sim.log`。

### 8.5 运行验证边界

- 仍然是仿真/主机 port，不是真机：UART 时序、中断优先级、USB CDC、真实终端差异未覆盖。
- ESP-IDF QEMU 不模拟 Wi-Fi/蓝牙。
- simavr 只模拟 AVR 外设，不模拟 Arduino 的 USB 串口芯片。
- FreeRTOS POSIX / RT-Thread simulator 不验证 MCU 启动文件、链接脚本或寄存器配置。

---

## 9. 结论

| 软件栈 | 编译验证 | 运行验证 | 备注 |
|---|---|---|---|
| Linux | ✅ 真实构建 | ✅ `make test` | 最完整 |
| Arduino AVR | ✅ 真实 arduino-cli | ✅ simavr（Uno） | 历史关闭 |
| STM32 SPL | ✅ 真实头文件语法检查 | ❌ | 未链接/烧录 |
| STM32 HAL | ✅ 真实头文件语法检查 | ❌ | 未链接/烧录 |
| FreeRTOS | ✅ 真实头文件语法检查 | ✅ POSIX port | 非 MCU 仿真 |
| RT-Thread | ✅ 真实头文件语法检查 | ✅ Linux simulator | 非 MCU 仿真 |
| ESP-IDF | ✅ `idf.py build`（v5.4） | ✅ QEMU | 未烧录真机 |

后续如果要进 CI，建议按这个顺序补：

1. Arduino：`arduino-cli compile` + simavr（已手工验证）
2. ESP-IDF：`espressif/idf` 容器 + `idf.py build` / QEMU（已手工验证）
3. FreeRTOS/RT-Thread：Linux/POSIX port（已手工验证），可进 CI
4. STM32 SPL/HAL：`arm-none-eabi-gcc` + 官方头文件（只编译，不做寄存器级仿真）

这些检查只证明“适配片段能编译/能在主机 port 里跑”，不证明“在真实板子上能跑”。真机仍建议
每类至少一块板做 smoke test。

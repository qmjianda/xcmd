# ESP-IDF 适配片段

最小 ESP-IDF 适配：用标准输入输出（UART0）实现 `get_char` / `put_char`，
不复制 ESP-IDF 或 xcmd 以外的厂商源码。

## 快速开始

```bash
cd example/esp_idf
idf.py set-target esp32
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

退出 monitor：`Ctrl+]`。

## 接线与串口

- 默认 UART0：TX GPIO1、RX GPIO3，115200 8N1。
- 开发板通过 USB 转串口连接即可；`idf.py monitor` 会占用该串口。
- 如果板子使用 USB CDC（ESP32-S3/C3 等），在 `menuconfig` 里选择对应的
  console 输出；xcmd 仍然只依赖 stdin/stdout。

## 输入行为

ESP-IDF 默认 UART VFS 的读是**非阻塞**的，但 stdio 有缓冲。示例在 `app_main()`
里关闭了 stdin/stdout 缓冲：

```c
setvbuf(stdin, NULL, _IONBF, 0);
setvbuf(stdout, NULL, _IONBF, 0);
```

这样 `getc(stdin)` 每次只取一个字节，行编辑才能及时响应。

## 配置

`main/xcmd_confg.h` 默认：

```c
#define XCMD_LINE_MAX_LENGTH   128
#define XCMD_HISTORY_MAX_NUM   16
#define XCMD_PARAM_MAX_NUM     8
```

构建时通过 `XCMD_CONFG_FILE` 显式包含：

```cmake
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    XCMD_CONFG_FILE="xcmd_confg.h")
```

当前 `main/CMakeLists.txt` 直接把 `src/*.c` 和 `example/linux/demo/test/test.c` 编进
main 组件；这是为了示例简单。正式项目建议把 xcmd 做成独立 component。

## 可选：QEMU

没有板子时，可以用 Espressif QEMU 做适配层 smoke test：

```bash
python $IDF_PATH/tools/idf_tools.py install qemu-xtensa qemu-riscv32
idf.py qemu monitor
```

QEMU 只验证启动和 UART 收发，不验证 Wi-Fi/蓝牙/真实电气特性。详见
[`../../doc/simulation.md`](../../doc/simulation.md)。

## 验证状态

- 已用 ESP-IDF `release/v5.4`、target `esp32` 执行 `idf.py set-target esp32` + `idf.py build`，通过。
- `esp_idf.bin` 约 `0x2f200`–`0x2f650` 字节（取决于 `sdkconfig`）；app 分区剩余约 81–82%。
- CMake 组件注册、跨目录 `SRCS`、`XCMD_CONFG_FILE` 已实际走通。
- 已通过 `idf.py qemu` 运行验证：提示符、`help`、`logo`、UTF-8、退格、历史、Tab、
  Ctrl+U、长行、非法 UTF-8 全部通过。
- 未烧录、未运行真实 ESP32。
- 运行验证脚本：`make verify-esp-idf`（需要 `IDF_PATH` 和 `qemu-xtensa`）。
- `idf.py set-target` 会改写 `sdkconfig`；示例里的 `sdkconfig` 是仓库自带配置，构建后可按需恢复。

## 常见问题

| 现象 | 检查 |
|---|---|
| monitor 没有提示符 | 波特率、UART0 引脚、`idf.py flash` 是否成功 |
| 输入要按回车才响应 | stdin 是否仍有缓冲；确认 `setvbuf` 生效 |
| 日志打断提示符 | 降低 log level，或把 shell 放到单独 UART |
| 中文乱码 | 终端 UTF-8；不要屏蔽字节高位 |
| 编译找不到 `xcmd.h` | `main/CMakeLists.txt` 的 `INCLUDE_DIRS` 是否包含 `../../../inc` |

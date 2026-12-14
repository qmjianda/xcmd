# 最小移植骨架

这个示例只做一件事：用两个回调 + 一个 `xcmd_session_t` 跑起 xcmd。
它使用 host 的 `getchar()` / `putchar()`，方便在 Linux/macOS/WSL 上直接观察行编辑。

## 构建与运行

```bash
make example-minimal
./build/minimal
```

输入 `help`、`logo`；`Ctrl+C` 退出。

## 代码结构

```c
static xcmd_session_t session;

static int port_get_char(uint8_t *ch) { /* 1 = byte, 0 = none, <0 = error */ }
static int port_put_char(uint8_t ch) { /* >=0 = sent, <0 = error */ }

int main(void)
{
    xcmd_session_init_simple(&session, port_get_char, port_put_char,
                             xcmd_term_get_ansi_ops());
    for (;;) {
        xcmd_session_task(&session);
    }
}
```

## 移植到 MCU

1. 把 `port_get_char` 换成你的 UART 中断/环形缓冲读取；没有数据时返回 `0`。
2. 把 `port_put_char` 换成你的 UART 发送；成功返回 `>=0`。
3. 不要屏蔽字节高位（`& 0x7F` 会破坏 UTF-8）。
4. 终端不支持 ANSI 时，换成 `xcmd_term_get_dumb_ops()`。
5. 没有开发板时，不需要仿真也能验证 xcmd 本体：`make test` 已覆盖解析/行编辑/历史/UTF-8。

更完整的板级接法见 [`../stm32/`](../stm32/)、[`../freertos/`](../freertos/)、
[`../rt-thread/`](../rt-thread/)。

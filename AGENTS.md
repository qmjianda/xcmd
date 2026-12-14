# AGENTS.md

## Project Overview

xcmd is a lightweight embedded command-line tool for microcontrollers (MCUs). It provides a small shell with history, line editing, autocomplete, and optional VFS support.

Current branch: `master` (2.0.0-rc2). The old 1.x API (`xcmd_init` / `xcmd_task` / `xcmd_key_register` / `XCMD_EXPORT_CMD`) has been removed. Do not reintroduce it.

## Architecture

The long-term target is five boundaries (see `doc/architecture-model.md`):

```text
kernel   session / parser / cmd registry+dispatch / hooks
input    key decode + keymap + line editor + history/completion
output   term (ANSI/dumb) + character rendering
transport xcmd_io (UART / USB / socket)
service  VFS / logging / Telnet / redirect
```

Dependency rules:

- `input` must not include `xcmd_session.h` or `xcmd_cmd.h`.
- `parser` must not include `xcmd_session.h` or `xcmd_cmd.h`.
- `kernel` must not include anything under `extensions/`.
- `services` depend on the kernel, never the reverse.

Current core files:

- `src/xcmd_session.c` - session state, dispatch, prompt, exec/task, print
- `src/xcmd_key.c` / `xcmd_keymap.c` - byte→key events + key bindings
- `src/xcmd_utf8.c` - incremental UTF-8 decode, width, visible-width helpers
- `src/xcmd_line_editor.c` - line editing, history, completion (consumes key events)
- `src/xcmd_term.c` / `xcmd_term_ansi.c` / `xcmd_term_dumb.c` - terminal output
- `src/xcmd_io.c` - byte-stream transport + two-callback adapter
- `src/xcmd_cmd.c` - flat command registry
- `src/xcmd_ext.c` - PRE_EXEC hook (2 slots, global; being reworked)
- `inc/xcmd.h` - umbrella header
- `inc/xcmd_session.h` - primary public API

Extensions:

- `extensions/vfs/` - optional VFS + FatFS/proc/dev backends; core does not reference it
- `extensions/test/`, `extensions/ex_cmds/`, `extensions/ex_list/`, `extensions/net_cmds/` - examples/demo commands

## Porting Pattern

Use the two-callback API. `get_char` must be non-blocking: return `1` when a byte was read, `0` when no data is available, `<0` on error.

```c
#include "xcmd.h"

static xcmd_session_t shell;

int uart_get_char(uint8_t *ch) {
    /* 1 = byte read, 0 = no data, <0 = error */
    return 0;
}

int uart_put_char(uint8_t ch) {
    /* <0 = error, >=0 = sent */
    return 1;
}

void main(void) {
    xcmd_session_init_simple(&shell, uart_get_char, uart_put_char,
                             xcmd_term_get_ansi_ops());
    for (;;) {
        xcmd_session_task(&shell);
    }
}
```

For a full `xcmd_io_t` (redirect, files, sockets), use `xcmd_session_init()` or `xcmd_session_init_full()`.

## Configuration

User config file: `xcmd_confg.h` (note: NOT `xcmd_config.h`).

Enable it explicitly before including any xcmd header:

```c
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"
```

Or in a Makefile:

```make
CFLAGS += -DXCMD_CONFG_FILE='"xcmd_confg.h"'
```

All translation units must see the same config. GCC auto-detects `xcmd_confg.h` via `__has_include`; Keil/ARMCC and other preprocessors need the global define.

Key macros:

- `XCMD_LINE_MAX_LENGTH` - max command line bytes (default 64)
- `XCMD_HISTORY_MAX_NUM` - history entries (0 = disabled, default 8)
- `XCMD_PARAM_MAX_NUM` - max argv entries (default 8)
- `XCMD_PROMPT_MAX_LENGTH` - prompt buffer (default 32)
- `XCMD_CMD_MAX_NUM` - command registry capacity (default 32)
- `XCMD_DEFAULT_PROMPT` - default prompt (default `"-> "`)
- `XCMD_PRINT_BUF_MAX_LENGTH` - session print buffer (auto-raised to `XCMD_LINE_MAX_LENGTH + 32`)

`XCMD_LE_LINE_MAX_LEN` / `XCMD_LE_HISTORY_MAX_NUM` are deprecated aliases; use `XCMD_LINE_MAX_LENGTH` / `XCMD_HISTORY_MAX_NUM`.

## Command Registration

Command tables are flat and may be `static const`; the registry stores `const xcmd_cmd_t *` pointers and never mutates the table. Capacity is `XCMD_CMD_MAX_NUM` (default 32).

```c
static int cmd_echo(int argc, char *argv[]) {
    if (argc > 1) {
        xcmd_session_print_current("%s\r\n", argv[1]);
    }
    return 0;
}

static const xcmd_cmd_t cmds[] = {
    { .name = "echo", .func = cmd_echo, .help = "print anything" },
};

void echo_init(void) {
    xcmd_cmd_register(cmds, sizeof(cmds) / sizeof(cmds[0]));
}
```

- Duplicate names (and duplicate registration of the same table) return `-1`; the registry is not partially updated.
- `help` lists first-level commands; `help <cmd>` and `cmd ?` print the command's help.
- Key bindings are table-driven in `src/xcmd_line_editor.c`; there is no runtime `xcmd_key_register()` in 2.0.
- Do not use `XCMD_EXPORT_CMD`; it was removed.

## Build and Test

From the repository root:

```bash
make test              # host unit/smoke tests (gcc)
make check-symbols     # public functions declared vs defined
make check-layering    # kernel/input/parser dependency rules
make example-minimal   # build the two-callback porting skeleton
make min-size          # linked "core only" profile size (no editor/UTF-8)
make example-linux-min # core-only interactive Linux shell (no VFS)
make example-linux     # build the full Linux example with VFS
make arm-core          # syntax-check core with arm-none-eabi-gcc
make qemu-test         # ARM32/ARM64 user-mode tests under qemu-arm/qemu-aarch64
make size              # host object size report
```

For sanitizers:

```bash
make sanitize
```

Platform examples are organized by **software stack**, not by MCU model. They are
minimal adapters; vendor SDKs/BSPs are not vendored into this repository.

| Stack | Directory | Command |
|----------|-----------|---------|
| Linux / POSIX | `example/linux/` | `make` |
| Arduino | `example/arduino/` | `python3 init.py` then Arduino IDE |
| ESP-IDF | `example/esp_idf/` | `idf.py build` |
| STM32 SPL | `example/stm32/` | copy `spl_port.c` into your SPL project |
| STM32 HAL | `example/stm32/` | copy `hal_port.c` into your CubeMX project |
| FreeRTOS | `example/freertos/` | copy `port.c`; UART ISR feeds a queue |
| RT-Thread | `example/rt-thread/` | copy `port.c`; use `rt_device_read/write` |

## Important Notes

- Core is zero-malloc. Do not add `malloc/free` to `src/` or `inc/`.
- VFS is optional; do not make the core reference `extensions/`.
- UTF-8 line editing is implemented (codepoint cursor, width, history). `XCMD_ENABLE_UTF8=0` builds ASCII-only behavior.
- `XCMD_ENABLE_INTERACTIVE=0` builds the exec-only `min` profile (~8.7 KB linked); `make min-size` checks it.
- `xcmd_session_task()` is non-blocking only if the transport's `read` is non-blocking.
- Prompt/echo use `term_io` (interactive terminal); command output uses `stdout_io`, which may be redirected.
- Stale plans under `.sisyphus/` are not authoritative; use `doc/architecture-model.md` and `doc/iteration-review-2026-11.md`.
- CI covers `make test`, `make sanitize`, `make example-minimal`, `make example-linux`, and `make size` (see `.github/workflows/ci.yml`).
- Optional runtime checks: `make verify-esp-idf` / `make verify-arduino` / `make verify-freertos` / `make verify-rt-thread` / `make verify-all`; see `doc/example-verification.md`. These need external SDKs and are not part of the default CI.
- A "public symbols defined" check is still needed; several APIs were previously declared but not implemented.

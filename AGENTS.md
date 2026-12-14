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
- `src/xcmd_cmd.c` - flat command registry + tiny subcommand dispatch
- `src/xcmd_arg.c` - zero-malloc argument/option parsing helpers (no session dependency)
- `src/xcmd_printf.c` - built-in small formatter / bounded snprintf / IO streaming
- `src/xcmd_ext.c` - PRE_EXEC hook (2 slots, global; being reworked)
- `inc/xcmd.h` - umbrella header
- `inc/xcmd_session.h` - primary public API

Extensions:

- `extensions/vfs/` - optional VFS + FatFS/proc/dev backends; core does not reference it
- `extensions/ex_cmds/` - optional `run` command extension
- `extensions/debug_cmds/` - optional `md` / `mw` / `hexdump` / `exec` device-debug commands (register explicitly; `mw` / `exec` default off)
- `extensions/log/` - optional static ring-buffer log + `log` command (register explicitly)
- `extensions/xfer/` - optional XMODEM-CRC `rx` / `tx` file transfer over VFS (register explicitly)
- `example/linux/demo/` - desktop demo commands (`test`, `ex_list`, `net_cmds`); keep them out of the core library

Host-side Python tool:

- `tools/xcmd_tool/` - serial terminal, local line editor for min firmware,
  logging/log viewer, background monitor, script client, ELF symbol table,
  XMODEM file transfer and `call`/`put`/`get` commands. Keep it outside the C
  core library; it is tested with `make tools-test`.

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
- `XCMD_ENABLE_UTF8` - UTF-8 line editing (default follows `XCMD_ENABLE_INTERACTIVE`)
- `XCMD_ENABLE_LINE_INPUT` - line-only input when `XCMD_ENABLE_INTERACTIVE=0` (default 0); no echo/prompt/editing, lets the host tool provide line editing
- `XCMD_ENABLE_LOGO` - optional `logo` command with build date/time (default 0)
- `XCMD_USE_LIBC_PRINTF` - 0 = built-in `xcmd_printf` (default), 1 = libc `vsnprintf` fallback
- `XCMD_ENABLE_DEBUG_MEM_READ` / `XCMD_ENABLE_DEBUG_MEM_WRITE` - debug_cmds `md` / `mw` switches (write defaults 0)
- `XCMD_ENABLE_DEBUG_HEXDUMP` - `hexdump` (default 1 when `XCMD_USE_VFS`, else 0)
- `XCMD_ENABLE_DEBUG_EXEC` - debug_cmds `exec <addr> [a0..a3]` arbitrary-call switch (default 0; debug only)
- `XCMD_ENABLE_XFER_RX` / `XCMD_ENABLE_XFER_TX` - xfer extension command switches (default 1)
- `XCMD_LOG_BUF_SIZE` - ring log size (default 512); optional `XCMD_LOG_ENTER_CRITICAL()` / `XCMD_LOG_EXIT_CRITICAL()` hooks

`XCMD_LE_LINE_MAX_LEN` / `XCMD_LE_HISTORY_MAX_NUM` are deprecated aliases; use `XCMD_LINE_MAX_LENGTH` / `XCMD_HISTORY_MAX_NUM`.

VFS options (`XCMD_VFS_MAX_MOUNTS`, `XCMD_VFS_MAX_OPEN_FILES`, `XCMD_VFS_PATH_MAX`, `XCMD_VFS_NAME_MAX`, `XCMD_VFS_MAX_SESSIONS`, `XCMD_VFS_MAX_BACKENDS`, `XCMD_VFS_BACKEND_NAME_MAX`, `XCMD_ENABLE_VFS_COMPLETE`, `XCMD_VFS_COMPLETE_MAX`, `XCMD_VFS_COMPLETE_BUF_LEN`, `XCMD_ENABLE_VFS_CMD_BASIC`, `XCMD_ENABLE_VFS_CMD_MODIFY`, `XCMD_ENABLE_VFS_CMD_COPY`) can also be placed in `xcmd_confg.h`; `xcmd_vfs.h` includes the same config entry.

FatFS uses `XCMD_FATFS_PROFILE` in `xcmd_confg.h` (or CFLAGS): `0` = tiny 8.3/no LFN (default), `1` = ASCII LFN CP437 (~1.5 KB Unicode table), `2` = Chinese LFN CP936 (~176 KB table). Individual `FF_*` options such as `FF_USE_MKFS` can be overridden in `xcmd_confg.h` too.

## Command Registration

Command tables are flat and may be `static const`; `xcmd_cmd_t` is three fields (`name`, `func`, `help`). The registry stores `const xcmd_cmd_t *` pointers and never mutates the table. Capacity is `XCMD_CMD_MAX_NUM` (default 32).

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
- Built-in default commands are `help` / `clear` / `echo` / `history` / `version`; `logo` is optional (`XCMD_ENABLE_LOGO`).
- `version` prints the `xcmd <VERSION>` line followed by a machine-readable `caps:` line (`input=editor|line|none`, `interactive`, `utf8`, `history`, `completion`, `line_max`, `param_max`). Keep this line stable for host tooling.
- Command argument helpers live in `inc/xcmd_arg.h` / `src/xcmd_arg.c`: `xcmd_arg_u32/i32/size/addr/bool` and `xcmd_opt_parse()`. They are zero-allocation and avoid `strtol/atoi`; `xcmd_opt_parse()` returns `XCMD_OPT_ERR_*` and fills `xcmd_opt_status_t` instead of printing. Keep the `int cmd(int argc, char *argv[])` signature.
- `xcmd_subcmd_dispatch()` handles small multi-verb commands (calls handler with `(argc - 1, argv + 1)`).
- Per-command `-h` / `?` is reserved for help by session dispatch; do not use `-h` as a real option.
- `extensions/debug_cmds/` is optional; call `xcmd_debug_cmds_register()` and keep `mw` / `exec` disabled for production unless intentionally needed.
- `extensions/log/` is optional; call `xcmd_log_init()` / `xcmd_log_register_cmds()`.
- `extensions/xfer/` is optional and depends on VFS; call `xcmd_xfer_register_cmds()` for `rx`/`tx` XMODEM-CRC transfer.
- Do not use `XCMD_EXPORT_CMD`; it was removed.

## Build and Test

From the repository root:

```bash
make test              # host unit/smoke tests (gcc)
make check-symbols     # public functions declared vs defined
make check-layering    # kernel/input/parser dependency rules
make check-matrix      # compile feature-cut combinations
make example-minimal   # build the two-callback porting skeleton
make min-size          # linked "core only" profile size (no editor/UTF-8)
make example-linux-min # core-only interactive Linux shell (no VFS)
make example-linux     # build the full Linux example with VFS
make example-device-debug # minimal /dev+/proc device-debug host profile
make device-debug-size # report -Os device-debug binary size
make arm-core          # syntax-check core with arm-none-eabi-gcc
make qemu-test         # ARM32/ARM64 user-mode tests under qemu-arm/qemu-aarch64
make size              # host object size report
make size-budget       # fail if core host object text/bss exceeds budget
make tools-test        # Python tool tests + C tool_fixture integration
make symbols           # generate JSON symbol table for example/linux/xcmder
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
- `XCMD_ENABLE_INTERACTIVE=0` builds the exec-only `min` profile; `make min-size` checks it. Add `XCMD_ENABLE_LINE_INPUT=1` for line-only input that lets `tools/xcmd_tool` replace the line editor.
- `xcmd_session_task()` is non-blocking only if the transport's `read` is non-blocking.
- Prompt/echo use `term_io` (interactive terminal); command output uses `stdout_io`, which may be redirected.
- Stale plans under `.sisyphus/` are not authoritative; use `doc/architecture-model.md` and `doc/iteration-review-2026-11.md`.
- CI covers `make test`, `make sanitize`, `make check-matrix`, `make example-minimal`, `make example-linux`, `make example-device-debug`, `make size-budget`, `make device-debug-size`, and `make tools-test` (see `.github/workflows/ci.yml`).
- Optional runtime checks: `make verify-esp-idf` / `make verify-arduino` / `make verify-freertos` / `make verify-rt-thread` / `make verify-all`; see `doc/example-verification.md`. These need external SDKs and are not part of the default CI.

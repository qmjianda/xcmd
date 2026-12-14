#include "xcmd_debug_cmds.h"
#include "xcmd_arg.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"

#if XCMD_ENABLE_DEBUG_HEXDUMP
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#endif

#if XCMD_ENABLE_DEBUG_MEM_READ || XCMD_ENABLE_DEBUG_HEXDUMP
static void debug_dump_line(uintptr_t addr, const uint8_t *buf, uint32_t n)
{
    xcmd_session_print_current("%08lx:", (unsigned long)addr);
    for (uint32_t i = 0; i < 16; i++) {
        if (i < n) {
            xcmd_session_print_current(" %02x", (unsigned)buf[i]);
        } else {
            xcmd_session_print_current("   ");
        }
    }
    xcmd_session_print_current("  ");
    for (uint32_t i = 0; i < n; i++) {
        uint8_t c = buf[i];
        xcmd_session_print_current("%c",
                                   (c >= 0x20 && c < 0x7F) ? (char)c : '.');
    }
    xcmd_session_print_current("\r\n");
}
#endif

#if XCMD_ENABLE_DEBUG_MEM_READ || XCMD_ENABLE_DEBUG_MEM_WRITE
static void debug_opt_error(const xcmd_opt_status_t *st)
{
    if (!st) return;
    if (st->code == XCMD_OPT_ERR_UNKNOWN) {
        xcmd_session_print_current("Unknown option: %s\r\n",
                                   st->token ? st->token : "?");
    } else if (st->code == XCMD_OPT_ERR_MISSING) {
        xcmd_session_print_current("Missing value for -%c\r\n", st->opt);
    } else if (st->code == XCMD_OPT_ERR_VALUE) {
        xcmd_session_print_current("Invalid value for -%c: %s\r\n",
                                   st->opt, st->token ? st->token : "");
    }
}
#endif

#if XCMD_ENABLE_DEBUG_MEM_READ
static int cmd_md(int argc, char **argv)
{
    uintptr_t addr;
    uint32_t len = XCMD_DEBUG_MD_DEFAULT_LEN;
    uint8_t word_view = 0;
    int pos = 1;
    xcmd_opt_status_t ost;
    const xcmd_opt_t opts[] = {
        {'w', XCMD_ARG_FLAG, &word_view},
    };

    if (argc < 2) {
        xcmd_session_print_current("Usage: md [-w] <addr> [len]\r\n");
        return -1;
    }
    if (xcmd_opt_parse(argc, argv, opts, 1, &pos, &ost) != XCMD_OPT_OK) {
        debug_opt_error(&ost);
        xcmd_session_print_current("Usage: md [-w] <addr> [len]\r\n");
        return -1;
    }
    if (pos >= argc || pos < argc - 2 ||
        xcmd_arg_addr(argv[pos], &addr) != 0) {
        xcmd_session_print_current("Usage: md [-w] <addr> [len]\r\n");
        return -1;
    }
    if (pos + 1 < argc) {
        if (xcmd_arg_size(argv[pos + 1], &len) != 0 || len == 0) {
            xcmd_session_print_current("Invalid length: %s\r\n",
                                       argv[pos + 1]);
            return -1;
        }
    }
    if (len > XCMD_DEBUG_MD_MAX_LEN) {
        xcmd_session_print_current("Length too large (max %u)\r\n",
                                   (unsigned)XCMD_DEBUG_MD_MAX_LEN);
        return -1;
    }

    if (word_view) {
        if ((addr & (uintptr_t)(sizeof(uint32_t) - 1)) != 0) {
            xcmd_session_print_current("Unaligned address: 0x%08lx\r\n",
                                       (unsigned long)addr);
            return -1;
        }
        if ((len & (uint32_t)(sizeof(uint32_t) - 1)) != 0) {
            xcmd_session_print_current(
                "Length must be a multiple of 4 for -w\r\n");
            return -1;
        }
        for (uint32_t off = 0; off < len; off += 16) {
            xcmd_session_print_current("%08lx:",
                                       (unsigned long)(addr + off));
            for (uint32_t i = 0; i < 4 && off + i * 4 < len; i++) {
                uint32_t v = *(const volatile uint32_t *)(addr + off + i * 4);
                xcmd_session_print_current(" %08lx", (unsigned long)v);
            }
            xcmd_session_print_current("\r\n");
        }
        return 0;
    }

    for (uint32_t off = 0; off < len; off += 16) {
        uint8_t buf[16];
        uint32_t n = len - off;
        const volatile uint8_t *p = (const volatile uint8_t *)(addr + off);

        if (n > 16) n = 16;
        for (uint32_t i = 0; i < n; i++) {
            buf[i] = p[i];
        }
        debug_dump_line(addr + off, buf, n);
    }
    return 0;
}
#endif

#if XCMD_ENABLE_DEBUG_MEM_WRITE
static int cmd_mw(int argc, char **argv)
{
    uint8_t byte_mode = 0;
    uint8_t half_mode = 0;
    uint8_t word_mode = 0;
    int pos = 1;
    xcmd_opt_status_t ost;
    const xcmd_opt_t opts[] = {
        {'b', XCMD_ARG_FLAG, &byte_mode},
        {'s', XCMD_ARG_FLAG, &half_mode},
        {'w', XCMD_ARG_FLAG, &word_mode},
    };
    uintptr_t addr;
    uint32_t value;
    uint32_t width;

    if (xcmd_opt_parse(argc, argv, opts, 3, &pos, &ost) != XCMD_OPT_OK) {
        debug_opt_error(&ost);
        xcmd_session_print_current("Usage: mw [-b|-s|-w] <addr> <val>\r\n");
        return -1;
    }
    if (pos != argc - 2 ||
        (byte_mode + half_mode + word_mode) > 1 ||
        xcmd_arg_addr(argv[pos], &addr) != 0 ||
        xcmd_arg_u32(argv[pos + 1], &value) != 0) {
        xcmd_session_print_current("Usage: mw [-b|-s|-w] <addr> <val>\r\n");
        return -1;
    }

    width = byte_mode ? 1 : (half_mode ? 2 : 4);
    if ((addr & (uintptr_t)(width - 1)) != 0) {
        xcmd_session_print_current("Unaligned address: 0x%08lx\r\n",
                                   (unsigned long)addr);
        return -1;
    }

    switch (width) {
    case 1:
        *(volatile uint8_t *)addr = (uint8_t)value;
        value &= 0xFFu;
        break;
    case 2:
        *(volatile uint16_t *)addr = (uint16_t)value;
        value &= 0xFFFFu;
        break;
    default:
        *(volatile uint32_t *)addr = value;
        break;
    }

    xcmd_session_print_current("wrote 0x%0*lx to 0x%08lx\r\n",
                               (int)(width * 2), (unsigned long)value,
                               (unsigned long)addr);
    return 0;
}
#endif

#if XCMD_ENABLE_DEBUG_EXEC
typedef uintptr_t (*debug_exec_fn_t)(uintptr_t, uintptr_t, uintptr_t,
                                     uintptr_t);

static int cmd_exec(int argc, char **argv)
{
    uintptr_t addr;
    uintptr_t args[4] = {0, 0, 0, 0};
    union {
        uintptr_t addr;
        debug_exec_fn_t fn;
    } target;
    uintptr_t ret;

    if (argc < 2 || argc > 6) {
        xcmd_session_print_current(
            "Usage: exec <addr> [arg0] [arg1] [arg2] [arg3]\r\n");
        return -1;
    }
    if (xcmd_arg_addr(argv[1], &addr) != 0 || addr == 0) {
        xcmd_session_print_current("Invalid address: %s\r\n", argv[1]);
        return -1;
    }
    for (int i = 2; i < argc; i++) {
        if (xcmd_arg_addr(argv[i], &args[i - 2]) != 0) {
            xcmd_session_print_current("Invalid argument: %s\r\n", argv[i]);
            return -1;
        }
    }

    target.addr = addr;
    ret = target.fn(args[0], args[1], args[2], args[3]);
    xcmd_session_print_current("ret=0x%lx\r\n", (unsigned long)ret);
    return 0;
}
#endif

#if XCMD_ENABLE_DEBUG_HEXDUMP
static int cmd_hexdump(int argc, char **argv)
{
    xcmd_vfs_t *vfs;
    xcmd_vfs_file_t *file;
    uint32_t limit = (uint32_t)-1;
    uint32_t total = 0;
    uint8_t buf[16];

    if (argc < 2 || argc > 3) {
        xcmd_session_print_current("Usage: hexdump <file> [len]\r\n");
        return -1;
    }
    if (argc == 3 && xcmd_arg_size(argv[2], &limit) != 0) {
        xcmd_session_print_current("Invalid length: %s\r\n", argv[2]);
        return -1;
    }

    vfs = xcmd_vfs_get_current();
    file = xcmd_vfs_open(vfs, argv[1], XCMD_VFS_MODE_READ);
    if (!file) {
        xcmd_session_print_current("Cannot open file: %s\r\n", argv[1]);
        return -1;
    }

    for (;;) {
        uint32_t want = 16;
        int n;

        if (total >= limit) break;
        if (limit - total < want) want = limit - total;
        n = xcmd_vfs_read(file, buf, want);
        if (n < 0) {
            xcmd_session_print_current("Read error: %s\r\n", argv[1]);
            xcmd_vfs_close(file);
            return -1;
        }
        if (n == 0) break;
        debug_dump_line(total, buf, (uint32_t)n);
        total += (uint32_t)n;
    }

    xcmd_vfs_close(file);
    return 0;
}
#endif

#if XCMD_ENABLE_DEBUG_MEM_READ || XCMD_ENABLE_DEBUG_MEM_WRITE || \
    XCMD_ENABLE_DEBUG_HEXDUMP || XCMD_ENABLE_DEBUG_EXEC
static const xcmd_cmd_t debug_cmds[] = {
#if XCMD_ENABLE_DEBUG_MEM_READ
    {"md", cmd_md, "md [-w] <addr> [len] - dump memory"},
#endif
#if XCMD_ENABLE_DEBUG_MEM_WRITE
    {"mw", cmd_mw, "mw [-b|-s|-w] <addr> <val> - write memory"},
#endif
#if XCMD_ENABLE_DEBUG_HEXDUMP
    {"hexdump", cmd_hexdump, "hexdump <file> [len] - hex dump file"},
#endif
#if XCMD_ENABLE_DEBUG_EXEC
    {"exec", cmd_exec, "exec <addr> [a0..a3] - call function (debug)"},
#endif
};
#endif

int xcmd_debug_cmds_register(void)
{
#if XCMD_ENABLE_DEBUG_MEM_READ || XCMD_ENABLE_DEBUG_MEM_WRITE || \
    XCMD_ENABLE_DEBUG_HEXDUMP || XCMD_ENABLE_DEBUG_EXEC
    return xcmd_cmd_register(debug_cmds,
                             (int)(sizeof(debug_cmds) / sizeof(debug_cmds[0])));
#else
    return 0;
#endif
}

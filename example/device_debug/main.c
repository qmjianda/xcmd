/*
 * Minimal device-debug shell profile (host demo).
 *
 * Shows the recommended resource-constrained setup:
 *   - two-callback transport, no dynamic allocation
 *   - /dev + /proc via VFS, no FatFS
 *   - basic VFS commands + md/hexdump + ring log
 *   - mw disabled (enable only for controlled board debugging)
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#define XCMD_CONFG_FILE "xcmd_confg.h"
#include "xcmd.h"
#include "xcmd_debug_cmds.h"
#include "xcmd_log.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_vfs_dev.h"
#include "xcmd_vfs_proc.h"

static struct termios g_old_term;
static int g_raw;
static int g_exit;
static time_t g_startup;

static void term_raw(void)
{
    struct termios tm;
    if (tcgetattr(0, &tm) < 0) return;
    g_old_term = tm;
    cfmakeraw(&tm);
    if (tcsetattr(0, TCSANOW, &tm) == 0) g_raw = 1;
}

static void term_restore(void)
{
    if (g_raw) {
        tcsetattr(0, TCSANOW, &g_old_term);
        g_raw = 0;
    }
}

static int port_get_char(uint8_t *ch)
{
    uint8_t c;
    for (;;) {
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n == 1) {
            *ch = c;
            return 1;
        }
        if (n == 0) return -1;
        if (errno == EINTR) continue;
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    }
}

static int port_put_char(uint8_t ch)
{
    if (putchar(ch) == EOF || fflush(stdout) == EOF) return -1;
    return 1;
}

static int cmd_exit(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    xcmd_session_print_current("Goodbye!\r\n");
    g_exit = 1;
    return 0;
}

static int cmd_reboot(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    xcmd_session_print_current("reboot requested (platform hook)\r\n");
    return 0;
}

static const xcmd_cmd_t board_cmds[] = {
    {"exit", cmd_exit, "exit the shell"},
    {"reboot", cmd_reboot, "request a platform reboot"},
};

/* /proc/version */
static int proc_version_read(void *u, uint32_t offset, void *buf, uint32_t len)
{
    const char *s = "xcmd " VERSION " (device-debug profile)\n";
    size_t total = strlen(s);
    (void)u;
    if (offset >= total) return 0;
    if (len > total - offset) len = (uint32_t)(total - offset);
    memcpy(buf, s + offset, len);
    return (int)len;
}

static uint32_t proc_version_size(void *u)
{
    (void)u;
    return (uint32_t)strlen("xcmd " VERSION " (device-debug profile)\n");
}

static const xcmd_proc_ops_t version_ops = {
    .read = proc_version_read,
    .size = proc_version_size,
};

static xcmd_proc_entry_t version_entry = {
    .name = "version",
    .ops = &version_ops,
    .attr = XCMD_VFS_ATTR_READONLY,
};

/* /proc/uptime */
static uint32_t proc_uptime_format(char *buf, size_t size)
{
    int n = xcmd_snprintf(buf, size, "%lu\n",
                          (unsigned long)(time(NULL) - g_startup));
    if (n < 0) return 0;
    if ((size_t)n >= size) return (uint32_t)(size - 1);
    return (uint32_t)n;
}

static int proc_uptime_read(void *u, uint32_t offset, void *buf, uint32_t len)
{
    char tmp[24];
    uint32_t total;
    (void)u;
    total = proc_uptime_format(tmp, sizeof(tmp));
    if (offset >= total) return 0;
    if (len > total - offset) len = total - offset;
    memcpy(buf, tmp + offset, len);
    return (int)len;
}

static uint32_t proc_uptime_size(void *u)
{
    char tmp[24];
    (void)u;
    return proc_uptime_format(tmp, sizeof(tmp));
}

static const xcmd_proc_ops_t uptime_ops = {
    .read = proc_uptime_read,
    .size = proc_uptime_size,
};

static xcmd_proc_entry_t uptime_entry = {
    .name = "uptime",
    .ops = &uptime_ops,
    .attr = XCMD_VFS_ATTR_READONLY,
};

int main(void)
{
    static xcmd_session_t shell;
    xcmd_vfs_t *vfs;

    g_startup = time(NULL);

    xcmd_vfs_cmds_init();
    vfs = xcmd_vfs_get_global();

    if (xcmd_vfs_dev_mount(vfs, "/dev") != 0 ||
        xcmd_vfs_proc_mount(vfs, "/proc") != 0) {
        printf("Failed to mount /dev or /proc\r\n");
        return -1;
    }
    xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_null);
    xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_zero);
    xcmd_vfs_proc_register(&version_entry);
    xcmd_vfs_proc_register(&uptime_entry);

    if (xcmd_vfs_backend_register("dev", xcmd_vfs_dev_get_ops(), NULL, 0) != 0 ||
        xcmd_vfs_backend_register("proc", xcmd_vfs_proc_get_ops(), NULL, 0) != 0) {
        printf("Failed to register VFS backends\r\n");
        return -1;
    }

    if (xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        printf("xcmd init failed\r\n");
        return 1;
    }
    if (xcmd_vfs_register_cmds(&shell) != 0 ||
        xcmd_debug_cmds_register() != 0 ||
        xcmd_cmd_register(board_cmds,
                          sizeof(board_cmds) / sizeof(board_cmds[0])) != 0) {
        printf("command registration failed\r\n");
        return 1;
    }

    xcmd_log_init();
    xcmd_log_puts("boot: device-debug profile ready\r\n");
    if (xcmd_log_register_cmds() != 0) {
        printf("log command registration failed\r\n");
        return 1;
    }

    printf("xcmd device-debug profile. Try: help, ls /dev, cat /proc/version, log\r\n");
    xcmd_session_exec(&shell, "version");

    term_raw();
    atexit(term_restore);
    while (!g_exit) {
        xcmd_session_task(&shell);
    }
    term_restore();
    return 0;
}

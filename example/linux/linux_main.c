#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "xcmd_platform.h"
#include "xcmd_cmd.h"
#include "xcmd_io.h"
#include "xcmd_session.h"
#include "xcmd_term.h"
#include "xcmd_define.h"
#include "test.h"
#include "ex_cmds.h"
#include "ex_list.h"
#include "socket_cmds.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_vfs_fatfs.h"
#include "xcmd_vfs_proc.h"
#include "fatfs_disk_ram.h"
#include "xcmd_proc_confg.h"
#include "xcmd_vfs_dev.h"
#include "ex_redirect.h"
#include "xcmd_debug_cmds.h"
#include "xcmd_xfer.h"
#include "xcmd_log.h"

static volatile int g_exit_requested = 0;

static int cmd_exit(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    xcmd_session_print_current("Goodbye!\r\n");
    g_exit_requested = 1;
    return 0;
}

static const xcmd_cmd_t linux_cmds[] = {
    {"exit", cmd_exit, "exit the program"},
};

static struct termios g_old_term;
static int g_raw_mode = 0;

static void linux_term_raw(void)
{
    struct termios tm;

    if (tcgetattr(0, &tm) < 0) {
        return;
    }
    g_old_term = tm;
    cfmakeraw(&tm);
    if (tcsetattr(0, TCSANOW, &tm) == 0) {
        g_raw_mode = 1;
    }
}

static void linux_term_restore(void)
{
    if (g_raw_mode) {
        tcsetattr(0, TCSANOW, &g_old_term);
        g_raw_mode = 0;
    }
}

int linux_get_char(uint8_t *ch)
{
    uint8_t c;

    for (;;) {
        ssize_t n = read(STDIN_FILENO, &c, 1);
        if (n == 1) {
            *ch = c;
            return 1;
        }
        if (n == 0) {
            return -1; /* EOF: let xcmd stop instead of spinning. */
        }
        if (errno == EINTR) {
            continue;
        }
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    }
}

int linux_put_char(uint8_t ch)
{
    if (putchar(ch) == EOF || fflush(stdout) == EOF) {
        return -1;
    }
    return 1;
}

static xcmd_session_t session;

int main(void)
{
    if (ram_disk_init() != 0) {
        printf("Failed to initialize RAM disk\r\n");
        return -1;
    }

    // if (mmc_disk_init() != 0) {
    //     printf("Failed to initialize MMC disk\r\n");
    //     return -1;
    // }

    xcmd_vfs_cmds_init();
    
    static xcmd_vfs_fatfs_t fatfs_backend;
    xcmd_vfs_fatfs_init(&fatfs_backend, ram_disk_get_path());
    xcmd_vfs_t *vfs = xcmd_vfs_get_global();
    if (xcmd_vfs_mount(vfs, "/", &xcmd_vfs_fatfs_ops, &fatfs_backend, 0) != 0) {
        printf("Failed to mount FatFS to VFS\r\n");
        return -1;
    }
    
    if (xcmd_vfs_proc_mount(vfs, "/proc") != 0) {
        printf("Failed to mount proc to VFS\r\n");
        return -1;
    }
    
    xcmd_proc_confg_init();
    
    /* Mount /dev for device access (null, zero, etc.) */
    if (xcmd_vfs_dev_mount(vfs, "/dev") != 0) {
        printf("Failed to mount dev to VFS\r\n");
        return -1;
    }
    
    /* Register built-in devices */
    xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_null);
    xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_zero);

    /* Named backends used by the "mount" command */
    if (xcmd_vfs_backend_register("fatfs", &xcmd_vfs_fatfs_ops,
                                  &fatfs_backend, 0) != 0 ||
        xcmd_vfs_backend_register("proc", xcmd_vfs_proc_get_ops(),
                                  NULL, 0) != 0 ||
        xcmd_vfs_backend_register("dev", xcmd_vfs_dev_get_ops(),
                                  NULL, 0) != 0) {
        printf("Failed to register VFS backends\r\n");
        return -1;
    }
    
    const xcmd_term_ops_t *term_ops = xcmd_term_get_ansi_ops();
    if (!term_ops) {
        printf("Failed to get terminal operations\r\n");
        return -1;
    }

    xcmd_session_t *sess = &session;
    
    if (xcmd_session_init_simple(sess, linux_get_char, linux_put_char, term_ops) != 0) {
        printf("Failed to init xcmd session\r\n");
        return -1;
    }
    
    test_cmd_init();
    ex_cmds_init();
    socket_cmds_init();
    ex_list_init();
    if (xcmd_vfs_register_cmds(sess) != 0) {
        printf("Failed to register VFS commands\r\n");
        return -1;
    }
    ex_redirect_init();
    if (xcmd_debug_cmds_register() != 0) {
        printf("Failed to register debug commands\r\n");
        return -1;
    }
    if (xcmd_xfer_register_cmds() != 0) {
        printf("Failed to register xfer commands\r\n");
        return -1;
    }
    xcmd_log_init();
    xcmd_log_puts("xcmder boot\r\n");
    if (xcmd_log_register_cmds() != 0) {
        printf("Failed to register log command\r\n");
        return -1;
    }
    xcmd_cmd_register(linux_cmds, sizeof(linux_cmds)/sizeof(xcmd_cmd_t));
    
    printf("\r\nVFS initialized. Try 'ls', 'mount', 'stat /', 'mkdir test', 'touch file.txt'.\r\n");
    printf("Debug: 'md 0x... 16', 'mw 0x... 0x12345678', 'hexdump /test.txt', 'log'\r\n");
    printf("Redirect test: 'redirect_test > /test.txt' or 'redirect_test > /dev/null'\r\n\r\n");
    
    xcmd_session_exec(sess, "logo");

    linux_term_raw();
    atexit(linux_term_restore);
    while (!g_exit_requested)
    {
        xcmd_session_task(sess);
    }
    linux_term_restore();
    return 0;
}
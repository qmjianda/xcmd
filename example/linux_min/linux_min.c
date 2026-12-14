/*
 * Core-only Linux shell: no VFS, no FatFS, no extensions.
 * This is the smallest interactive xcmd build with line editing.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include "xcmd.h"

static struct termios g_old_term;
static int g_raw;
static int g_exit;

static void term_raw(void)
{
    struct termios tm;

    if (tcgetattr(0, &tm) < 0) return;
    g_old_term = tm;
    cfmakeraw(&tm);
    if (tcsetattr(0, TCSANOW, &tm) == 0) {
        g_raw = 1;
    }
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
        if (n == 0) return -1; /* EOF */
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

static const xcmd_cmd_t cmds[] = {
    { .name = "exit", .func = cmd_exit, .help = "exit the shell" },
};

int main(void)
{
    static xcmd_session_t shell;

    if (xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        printf("init failed\r\n");
        return 1;
    }
    xcmd_cmd_register(cmds, sizeof(cmds) / sizeof(cmds[0]));

    printf("xcmd core-only shell. Type 'help' or 'exit'.\r\n");
    xcmd_session_exec(&shell, "logo");

    term_raw();
    atexit(term_restore);
    while (!g_exit) {
        xcmd_session_task(&shell);
    }
    term_restore();
    return 0;
}

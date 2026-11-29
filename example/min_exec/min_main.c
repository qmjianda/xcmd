/*
 * Minimal "core only" profile: no line editor, no history, no key/UTF-8.
 * Build with XCMD_ENABLE_INTERACTIVE=0 (see `make min-size`).
 */
#include <stdint.h>

#include "xcmd.h"

static xcmd_session_t shell;
static int g_ping;

static int dummy_get_char(uint8_t *ch)
{
    (void)ch;
    return 0;
}

static int dummy_put_char(uint8_t ch)
{
    (void)ch;
    return 1;
}

static int cmd_ping(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    g_ping = 1;
    return 0;
}

static const xcmd_cmd_t cmds[] = {
    { .name = "ping", .func = cmd_ping, .help = "min profile smoke test" },
};

int main(void)
{
    if (xcmd_session_init_simple(&shell, dummy_get_char, dummy_put_char,
                                 xcmd_term_get_dumb_ops()) != 0) {
        return 1;
    }

    if (xcmd_cmd_register(cmds, sizeof(cmds) / sizeof(cmds[0])) != 0) {
        return 2;
    }

    if (xcmd_session_exec(&shell, "ping") != 0 || !g_ping) {
        return 3;
    }

    /* The min profile keeps the API but has no interactive input. */
    if (xcmd_session_task(&shell) != 0) {
        return 4;
    }

    return 0;
}

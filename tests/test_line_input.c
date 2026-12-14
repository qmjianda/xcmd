#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"

typedef struct {
    char out[4096];
    size_t out_len;
    const char *in;
    size_t in_len;
    size_t in_pos;
} harness_t;

static harness_t g_h;

static int h_get_char(uint8_t *ch)
{
    if (g_h.in_pos >= g_h.in_len) {
        return 0;
    }
    *ch = (uint8_t)g_h.in[g_h.in_pos++];
    return 1;
}

static int h_put_char(uint8_t ch)
{
    if (g_h.out_len + 1 < sizeof(g_h.out)) {
        g_h.out[g_h.out_len++] = (char)ch;
        g_h.out[g_h.out_len] = '\0';
    }
    return 1;
}

static void h_reset_out(void)
{
    g_h.out_len = 0;
    g_h.out[0] = '\0';
}

static void h_feed(const char *text)
{
    g_h.in = text;
    g_h.in_len = strlen(text);
    g_h.in_pos = 0;
}

static void h_run(xcmd_session_t *sess)
{
    size_t guard = 0;
    while (g_h.in_pos < g_h.in_len && guard++ < 4096) {
        (void)xcmd_session_task(sess);
    }
}

static int g_seen_argc;
static char g_seen_arg[32];

static int cmd_setval(int argc, char **argv)
{
    g_seen_argc = argc;
    g_seen_arg[0] = '\0';
    if (argc > 1) {
        strncpy(g_seen_arg, argv[1], sizeof(g_seen_arg) - 1);
        g_seen_arg[sizeof(g_seen_arg) - 1] = '\0';
    }
    xcmd_session_print_current("ok %s\r\n", g_seen_arg);
    return 0;
}

static const xcmd_cmd_t test_cmds[] = {
    {"setval", cmd_setval, "test command"},
};

int main(void)
{
    static xcmd_session_t sess;

    memset(&g_h, 0, sizeof(g_h));
    assert(xcmd_session_init_simple(&sess, h_get_char, h_put_char,
                                    xcmd_term_get_dumb_ops()) == 0);
    assert(xcmd_cmd_register(test_cmds, 1) == 0);

    /* A complete line is dispatched without prompt or echo. */
    h_reset_out();
    h_feed("setval hello\r");
    h_run(&sess);
    assert(g_seen_argc == 2);
    assert(strcmp(g_seen_arg, "hello") == 0);
    assert(strstr(g_h.out, "ok hello\r\n") != NULL);
    assert(strstr(g_h.out, "-> ") == NULL);
    assert(strstr(g_h.out, "setval hello") == NULL);

    /* LF works too, and CRLF does not run an extra empty command. */
    g_seen_argc = 0;
    h_reset_out();
    h_feed("setval world\r\n");
    h_run(&sess);
    assert(g_seen_argc == 2);
    assert(strcmp(g_seen_arg, "world") == 0);
    assert(strstr(g_h.out, "ok world\r\n") != NULL);

    /* Empty lines are ignored. */
    g_seen_argc = 0;
    h_reset_out();
    h_feed("\r\n\n\r");
    h_run(&sess);
    assert(g_seen_argc == 0);
    assert(g_h.out_len == 0);

    /* Split input across task() calls accumulates. */
    g_seen_argc = 0;
    h_reset_out();
    h_feed("set");
    h_run(&sess);
    assert(g_seen_argc == 0);
    h_feed("val split\n");
    h_run(&sess);
    assert(g_seen_argc == 2);
    assert(strcmp(g_seen_arg, "split") == 0);
    assert(strstr(g_h.out, "ok split\r\n") != NULL);

    /* No data available is idle and writes nothing. */
    h_reset_out();
    h_feed("");
    assert(xcmd_session_task(&sess) == 0);
    assert(g_h.out_len == 0);

    /* Overlong line is rejected and the next line still works. */
    {
        char longline[XCMD_LINE_MAX_LENGTH + 16];
        memset(longline, 'a', sizeof(longline) - 2);
        longline[sizeof(longline) - 2] = '\n';
        longline[sizeof(longline) - 1] = '\0';
        g_seen_argc = 0;
        h_reset_out();
        h_feed(longline);
        h_run(&sess);
        assert(g_seen_argc == 0);
        assert(strstr(g_h.out, "line too long") != NULL);
    }
    g_seen_argc = 0;
    h_reset_out();
    h_feed("setval after\n");
    h_run(&sess);
    assert(g_seen_argc == 2);
    assert(strcmp(g_seen_arg, "after") == 0);

    /* version reports machine-readable capabilities. */
    h_reset_out();
    h_feed("version\n");
    h_run(&sess);
    assert(strstr(g_h.out, "caps:") != NULL);
    assert(strstr(g_h.out, "input=line") != NULL);
    assert(strstr(g_h.out, "interactive=0") != NULL);
    assert(strstr(g_h.out, "line_max=64") != NULL);

    printf("line input tests passed\n");
    return 0;
}

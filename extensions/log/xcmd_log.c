#include "xcmd_log.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"
#include <string.h>

#if XCMD_LOG_BUF_SIZE < 1
#error "XCMD_LOG_BUF_SIZE must be at least 1"
#endif

typedef struct {
    char buf[XCMD_LOG_BUF_SIZE];
    size_t head;
    size_t tail;
    size_t count;
} xcmd_log_ctx_t;

static xcmd_log_ctx_t g_log;

void xcmd_log_clear(void)
{
    XCMD_LOG_ENTER_CRITICAL();
    g_log.head = 0;
    g_log.tail = 0;
    g_log.count = 0;
    XCMD_LOG_EXIT_CRITICAL();
}

void xcmd_log_init(void)
{
    xcmd_log_clear();
}

void xcmd_log_write(const char *data, size_t len)
{
    if (!data || len == 0) return;

    XCMD_LOG_ENTER_CRITICAL();
    for (size_t i = 0; i < len; i++) {
        g_log.buf[g_log.head] = data[i];
        g_log.head = (g_log.head + 1) % XCMD_LOG_BUF_SIZE;
        if (g_log.count < XCMD_LOG_BUF_SIZE) {
            g_log.count++;
        } else {
            g_log.tail = (g_log.tail + 1) % XCMD_LOG_BUF_SIZE;
        }
    }
    XCMD_LOG_EXIT_CRITICAL();
}

void xcmd_log_puts(const char *str)
{
    if (!str) return;
    xcmd_log_write(str, strlen(str));
}

size_t xcmd_log_size(void)
{
    size_t n;
    XCMD_LOG_ENTER_CRITICAL();
    n = g_log.count;
    XCMD_LOG_EXIT_CRITICAL();
    return n;
}

size_t xcmd_log_read(size_t offset, char *buf, size_t len)
{
    size_t n = 0;

    if (!buf || len == 0) return 0;

    XCMD_LOG_ENTER_CRITICAL();
    if (offset < g_log.count) {
        size_t avail = g_log.count - offset;
        if (len > avail) len = avail;
        for (size_t i = 0; i < len; i++) {
            size_t idx = (g_log.tail + offset + i) % XCMD_LOG_BUF_SIZE;
            buf[i] = g_log.buf[idx];
        }
        n = len;
    }
    XCMD_LOG_EXIT_CRITICAL();
    return n;
}

static int cmd_log(int argc, char **argv)
{
    size_t offset = 0;
    size_t total;
    char buf[32];

    if (argc > 1) {
        if (argc == 2 && strcmp(argv[1], "-c") == 0) {
            xcmd_log_clear();
            return 0;
        }
        xcmd_session_print_current("Usage: log [-c]\r\n");
        return -1;
    }

    total = xcmd_log_size();
    while (offset < total) {
        xcmd_session_t *sess = xcmd_session_get_current();
        xcmd_io_t *out = sess ? xcmd_session_get_stdout(sess) : NULL;
        size_t n = xcmd_log_read(offset, buf, sizeof(buf));
        if (n == 0 || !out) break;
        xcmd_io_write(out, buf, n);
        offset += n;
    }
    return 0;
}

static const xcmd_cmd_t log_cmds[] = {
    {"log", cmd_log, "show ring log; log -c clear"},
};

int xcmd_log_register_cmds(void)
{
    return xcmd_cmd_register(log_cmds, 1);
}

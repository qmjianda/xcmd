#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd.h"
#include "xcmd_log.h"

typedef struct {
    xcmd_io_t io;
    char buf[2048];
    size_t len;
} cap_t;

static int cap_write(xcmd_io_t *io, const void *buf, size_t len)
{
    cap_t *c = (cap_t *)io->user_data;
    if (c->len + len >= sizeof(c->buf)) return -1;
    memcpy(c->buf + c->len, buf, len);
    c->len += len;
    c->buf[c->len] = '\0';
    return (int)len;
}

static int cap_read(xcmd_io_t *io, void *buf, size_t len)
{
    (void)io;
    (void)buf;
    (void)len;
    return 0;
}

static int cap_readable(xcmd_io_t *io)
{
    (void)io;
    return 0;
}

static void cap_init(cap_t *c)
{
    memset(c, 0, sizeof(*c));
    c->io.read = cap_read;
    c->io.write = cap_write;
    c->io.readable = cap_readable;
    c->io.user_data = c;
}

int main(void)
{
    cap_t cap;
    xcmd_session_t sess;
    char buf[64];
    char big[XCMD_LOG_BUF_SIZE + 16];

    cap_init(&cap);
    assert(xcmd_session_init_full(&sess, &cap.io, &cap.io,
                                  xcmd_term_get_dumb_ops()) == 0);
    assert(xcmd_log_register_cmds() == 0);

    xcmd_log_init();
    assert(xcmd_log_size() == 0);

    xcmd_log_puts("abc");
    assert(xcmd_log_size() == 3);
    assert(xcmd_log_read(0, buf, sizeof(buf)) == 3);
    assert(memcmp(buf, "abc", 3) == 0);
    assert(xcmd_log_read(2, buf, sizeof(buf)) == 1 && buf[0] == 'c');
    assert(xcmd_log_read(3, buf, sizeof(buf)) == 0);
    assert(xcmd_log_read(0, NULL, 4) == 0);

    cap.len = 0;
    cap.buf[0] = '\0';
    assert(xcmd_session_exec(&sess, "log") == 0);
    assert(strstr(cap.buf, "abc") != NULL);

    cap.len = 0;
    cap.buf[0] = '\0';
    assert(xcmd_session_exec(&sess, "log -c") == 0);
    assert(xcmd_log_size() == 0);
    assert(xcmd_session_exec(&sess, "log bad") == -1);
    assert(strstr(cap.buf, "Usage: log") != NULL);

    /* Wrap-around keeps the newest bytes in order. */
    memset(big, 'A', sizeof(big));
    memcpy(big + sizeof(big) - 10, "0123456789", 10);
    xcmd_log_write(big, sizeof(big));
    assert(xcmd_log_size() == XCMD_LOG_BUF_SIZE);
    assert(xcmd_log_read(XCMD_LOG_BUF_SIZE - 10, buf, 10) == 10);
    assert(memcmp(buf, "0123456789", 10) == 0);
    assert(xcmd_log_read(0, buf, 1) == 1 && buf[0] == 'A');

    printf("log tests passed\n");
    return 0;
}

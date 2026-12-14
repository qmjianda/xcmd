#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_printf.h"

typedef struct {
    xcmd_io_t io;
    char buf[256];
    size_t len;
    int fail;
} cap_t;

static int cap_write(xcmd_io_t *io, const void *buf, size_t len)
{
    cap_t *c = (cap_t *)io->user_data;
    if (c->fail) return -1;
    if (c->len + len >= sizeof(c->buf)) return -1;
    memcpy(c->buf + c->len, buf, len);
    c->len += len;
    c->buf[c->len] = '\0';
    return (int)len;
}

static void cap_init(cap_t *c)
{
    memset(c, 0, sizeof(*c));
    c->io.write = cap_write;
    c->io.user_data = c;
}

int main(void)
{
    char buf[128];
    cap_t cap;

    xcmd_snprintf(buf, sizeof(buf), "%s", "abc");
    assert(strcmp(buf, "abc") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%d", -42);
    assert(strcmp(buf, "-42") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%i", 42);
    assert(strcmp(buf, "42") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%u", 3000000000u);
    assert(strcmp(buf, "3000000000") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%x", 0x2a);
    assert(strcmp(buf, "2a") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%X", 0x2a);
    assert(strcmp(buf, "2A") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%#x", 0x2a);
    assert(strcmp(buf, "0x2a") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%#o", 042);
    assert(strcmp(buf, "042") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%08lx", 0x1234UL);
    assert(strcmp(buf, "00001234") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%-5s", "ab");
    assert(strcmp(buf, "ab   ") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%5s", "ab");
    assert(strcmp(buf, "   ab") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%.2s", "abcdef");
    assert(strcmp(buf, "ab") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%*s", 5, "ab");
    assert(strcmp(buf, "   ab") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%-*s", 5, "ab");
    assert(strcmp(buf, "ab   ") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%+d", 5);
    assert(strcmp(buf, "+5") == 0);
    xcmd_snprintf(buf, sizeof(buf), "% d", 5);
    assert(strcmp(buf, " 5") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%ld", -1234567890L);
    assert(strcmp(buf, "-1234567890") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%lu", 4294967295UL);
    assert(strcmp(buf, "4294967295") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%zu", (size_t)42);
    assert(strcmp(buf, "42") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%c", 'A');
    assert(strcmp(buf, "A") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%3c", 'A');
    assert(strcmp(buf, "  A") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%-3c", 'A');
    assert(strcmp(buf, "A  ") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%%");
    assert(strcmp(buf, "%") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%p", (void *)(uintptr_t)0x1234);
    assert(strcmp(buf, "0x1234") == 0);
#if !XCMD_USE_LIBC_PRINTF
    xcmd_snprintf(buf, sizeof(buf), "%s", (char *)NULL);
    assert(strcmp(buf, "(null)") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%f", 1.5);
    assert(strcmp(buf, "%f") == 0);
    xcmd_snprintf(buf, sizeof(buf), "%llu", 1ULL);
    assert(strcmp(buf, "%llu") == 0);
#endif

    assert(xcmd_snprintf(buf, 4, "%s", "abcdef") == 6);
    assert(strcmp(buf, "abc") == 0);
    assert(xcmd_snprintf(buf, 1, "abc") == 3);
    assert(strcmp(buf, "") == 0);
    assert(xcmd_snprintf(NULL, 0, "%s", "abc") == 3);
    assert(xcmd_snprintf(buf, sizeof(buf), NULL) == -1);

    cap_init(&cap);
    assert(xcmd_format_io(&cap.io, "x=%d %s", 7, "ok") == 0);
    assert(strcmp(cap.buf, "x=7 ok") == 0);

    cap_init(&cap);
    cap.fail = 1;
    assert(xcmd_format_io(&cap.io, "x=%d", 7) == -1);

    printf("printf tests passed\n");
    return 0;
}

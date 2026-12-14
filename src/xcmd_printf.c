#include "xcmd_printf.h"
#include <string.h>
#include <limits.h>

#if XCMD_USE_LIBC_PRINTF

#include <stdio.h>

int xcmd_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    if (!fmt || (size > 0 && !buf)) return -1;
    return vsnprintf(buf, size, fmt, ap);
}

int xcmd_snprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    int ret;

    va_start(ap, fmt);
    ret = xcmd_vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return ret;
}

int xcmd_vformat_io(xcmd_io_t *io, const char *fmt, va_list ap)
{
    char buf[XCMD_PRINT_BUF_MAX_LENGTH];
    int n;

    if (!io || !fmt) return -1;
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    if (n < 0) return -1;
    if ((size_t)n >= sizeof(buf)) n = (int)sizeof(buf) - 1;
    return xcmd_io_write(io, buf, (size_t)n) < 0 ? -1 : 0;
}

int xcmd_format_io(xcmd_io_t *io, const char *fmt, ...)
{
    va_list ap;
    int ret;

    va_start(ap, fmt);
    ret = xcmd_vformat_io(io, fmt, ap);
    va_end(ap);
    return ret;
}

#else /* !XCMD_USE_LIBC_PRINTF */

typedef void (*fmt_out_fn)(void *ctx, const char *s, size_t n);

typedef struct {
    fmt_out_fn out;
    void *ctx;
    int error;
} fmt_t;

static void fmt_emit(fmt_t *f, const char *s, size_t n)
{
    if (!f || f->error || n == 0) return;
    f->out(f->ctx, s, n);
}

static void fmt_char(fmt_t *f, char c)
{
    fmt_emit(f, &c, 1);
}

static void fmt_repeat(fmt_t *f, char c, int count)
{
    char buf[16];

    if (count <= 0) return;
    memset(buf, c, sizeof(buf));
    while (count > 0) {
        int chunk = count > (int)sizeof(buf) ? (int)sizeof(buf) : count;
        fmt_emit(f, buf, (size_t)chunk);
        count -= chunk;
    }
}

static void fmt_number(fmt_t *f, unsigned long value, unsigned base,
                       int upper, int width, int left, int zero,
                       int precision, int alt, char sign)
{
    char tmp[32];
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    int n = 0;
    int zeros = 0;
    int prefix = 0;
    int total;
    int pad;

    if (value == 0) {
        if (precision != 0) tmp[n++] = '0';
    } else {
        while (value != 0) {
            tmp[n++] = digits[value % base];
            value /= base;
        }
    }

    if (precision > n) zeros = precision - n;
    if (alt) {
        if (base == 16 && (n > 0 || precision != 0)) {
            prefix = 2;
        } else if (base == 8 && (n == 0 || tmp[n - 1] != '0')) {
            prefix = 1;
        }
    }

    total = n + zeros + prefix + (sign ? 1 : 0);
    pad = width > total ? width - total : 0;

    if (!left && !zero) fmt_repeat(f, ' ', pad);
    if (sign) fmt_char(f, sign);
    if (prefix == 2) {
        fmt_char(f, '0');
        fmt_char(f, upper ? 'X' : 'x');
    } else if (prefix == 1) {
        fmt_char(f, '0');
    }
    if (!left && zero && precision < 0) fmt_repeat(f, '0', pad);
    fmt_repeat(f, '0', zeros);
    while (n > 0) fmt_char(f, tmp[--n]);
    if (left) fmt_repeat(f, ' ', pad);
}

static void fmt_signed(fmt_t *f, long value, int width, int left, int zero,
                       int precision, int plus, int space)
{
    unsigned long mag;
    char sign = 0;

    if (value < 0) {
        sign = '-';
        mag = (unsigned long)(-(value + 1)) + 1UL;
    } else {
        mag = (unsigned long)value;
        if (plus) sign = '+';
        else if (space) sign = ' ';
    }
    fmt_number(f, mag, 10, 0, width, left, zero, precision, 0, sign);
}

static void format_core(fmt_out_fn out, void *ctx, const char *fmt, va_list ap)
{
    fmt_t f;
    const char *p = fmt;

    f.out = out;
    f.ctx = ctx;
    f.error = 0;

    while (*p && !f.error) {
        const char *spec_start;
        int left = 0;
        int plus = 0;
        int space = 0;
        int zero = 0;
        int alt = 0;
        int width = 0;
        int precision = -1;
        int len = 0;
        int unsupported = 0;
        char conv;

        if (*p != '%') {
            const char *start = p;
            while (*p && *p != '%') p++;
            fmt_emit(&f, start, (size_t)(p - start));
            continue;
        }

        spec_start = p++;
        for (;;) {
            if (*p == '-') left = 1;
            else if (*p == '+') plus = 1;
            else if (*p == ' ') space = 1;
            else if (*p == '0') zero = 1;
            else if (*p == '#') alt = 1;
            else break;
            p++;
        }

        if (*p == '*') {
            int w = va_arg(ap, int);
            if (w < 0) {
                left = 1;
                w = -w;
            }
            width = w;
            p++;
        } else {
            while (*p >= '0' && *p <= '9') {
                width = width * 10 + (*p - '0');
                p++;
            }
        }

        if (*p == '.') {
            p++;
            if (*p == '*') {
                int pr = va_arg(ap, int);
                precision = (pr < 0) ? -1 : pr;
                p++;
            } else {
                precision = 0;
                while (*p >= '0' && *p <= '9') {
                    precision = precision * 10 + (*p - '0');
                    p++;
                }
            }
        }

        if (*p == 'h') {
            p++;
            if (*p == 'h') {
                p++;
                len = 3;
            } else {
                len = 2;
            }
        } else if (*p == 'l') {
            p++;
            if (*p == 'l') {
                unsupported = 1;
                p++;
            } else {
                len = 1;
            }
        } else if (*p == 'z') {
            len = 4;
            p++;
        } else if (*p == 'j' || *p == 't' || *p == 'L') {
            unsupported = 1;
            p++;
        }

        conv = *p;
        if (conv == '\0') {
            fmt_emit(&f, spec_start, (size_t)(p - spec_start));
            break;
        }
        p++;

        if (unsupported) {
            fmt_emit(&f, spec_start, (size_t)(p - spec_start));
            continue;
        }

        switch (conv) {
        case '%':
            fmt_char(&f, '%');
            break;

        case 'c': {
            char c = (char)va_arg(ap, int);
            int pad = width > 1 ? width - 1 : 0;
            if (!left) fmt_repeat(&f, ' ', pad);
            fmt_char(&f, c);
            if (left) fmt_repeat(&f, ' ', pad);
            break;
        }

        case 's': {
            const char *s = va_arg(ap, const char *);
            size_t n;
            int pad;
            if (!s) s = "(null)";
            n = strlen(s);
            if (precision >= 0 && (size_t)precision < n) {
                n = (size_t)precision;
            }
            pad = width > (int)n ? width - (int)n : 0;
            if (!left) fmt_repeat(&f, ' ', pad);
            fmt_emit(&f, s, n);
            if (left) fmt_repeat(&f, ' ', pad);
            break;
        }

        case 'p': {
            uintptr_t v = (uintptr_t)va_arg(ap, void *);
            fmt_number(&f, (unsigned long)v, 16, 0, width, left, zero,
                       precision, 1, 0);
            break;
        }

        case 'd':
        case 'i': {
            long v;
            if (len == 1) v = va_arg(ap, long);
            else if (len == 4) v = (long)va_arg(ap, size_t);
            else if (len == 2) v = (short)va_arg(ap, int);
            else if (len == 3) v = (signed char)va_arg(ap, int);
            else v = (long)va_arg(ap, int);
            fmt_signed(&f, v, width, left, zero, precision, plus, space);
            break;
        }

        case 'u':
        case 'o':
        case 'x':
        case 'X': {
            unsigned long v;
            unsigned base = 10;
            if (len == 1) v = va_arg(ap, unsigned long);
            else if (len == 4) v = (unsigned long)va_arg(ap, size_t);
            else if (len == 2) v = (unsigned short)va_arg(ap, unsigned int);
            else if (len == 3) v = (unsigned char)va_arg(ap, unsigned int);
            else v = (unsigned long)va_arg(ap, unsigned int);
            if (conv == 'o') base = 8;
            else if (conv == 'x' || conv == 'X') base = 16;
            fmt_number(&f, v, base, conv == 'X', width, left, zero,
                       precision, alt, 0);
            break;
        }

        default:
            fmt_emit(&f, spec_start, (size_t)(p - spec_start));
            break;
        }
    }
}

typedef struct {
    char *buf;
    size_t size;
    size_t len;
} buf_ctx_t;

static void buf_out(void *ctx, const char *s, size_t n)
{
    buf_ctx_t *b = (buf_ctx_t *)ctx;

    if (b->size > 0 && b->buf) {
        size_t pos = b->len < b->size - 1 ? b->len : b->size - 1;
        size_t space = b->size - 1 - pos;
        size_t copy = n < space ? n : space;
        if (copy > 0) memcpy(b->buf + pos, s, copy);
        b->buf[pos + copy] = '\0';
    }
    b->len += n;
}

int xcmd_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    buf_ctx_t ctx;

    if (!fmt || (size > 0 && !buf)) return -1;

    ctx.buf = buf;
    ctx.size = size;
    ctx.len = 0;
    if (size > 0) buf[0] = '\0';

    format_core(buf_out, &ctx, fmt, ap);
    return ctx.len > (size_t)INT_MAX ? INT_MAX : (int)ctx.len;
}

int xcmd_snprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    int ret;

    va_start(ap, fmt);
    ret = xcmd_vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return ret;
}

typedef struct {
    xcmd_io_t *io;
    int error;
} io_ctx_t;

static void io_out(void *ctx, const char *s, size_t n)
{
    io_ctx_t *c = (io_ctx_t *)ctx;

    if (c->error) return;
    if (xcmd_io_write(c->io, s, n) < 0) {
        c->error = 1;
    }
}

int xcmd_vformat_io(xcmd_io_t *io, const char *fmt, va_list ap)
{
    io_ctx_t ctx;

    if (!io || !fmt) return -1;
    ctx.io = io;
    ctx.error = 0;
    format_core(io_out, &ctx, fmt, ap);
    return ctx.error ? -1 : 0;
}

int xcmd_format_io(xcmd_io_t *io, const char *fmt, ...)
{
    va_list ap;
    int ret;

    va_start(ap, fmt);
    ret = xcmd_vformat_io(io, fmt, ap);
    va_end(ap);
    return ret;
}

#endif /* XCMD_USE_LIBC_PRINTF */

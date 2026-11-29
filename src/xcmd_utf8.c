#include "xcmd_utf8.h"

void xcmd_utf8_decoder_init(xcmd_utf8_decoder_t *dec)
{
    if (!dec) return;
    dec->need = 0;
    dec->len = 0;
    dec->cp = 0;
}

int xcmd_utf8_feed(xcmd_utf8_decoder_t *dec, uint8_t byte, uint32_t *cp)
{
    if (!dec) return -1;

    if (dec->need == 0) {
        dec->len = 0;
        dec->cp = 0;

        if (byte < 0x80) {
            if (cp) *cp = byte;
            return 1;
        }
        if (byte >= 0xC2 && byte <= 0xDF) {
            dec->need = 1;
            dec->cp = byte & 0x1F;
            dec->len = 1;
            return 0;
        }
        if (byte >= 0xE0 && byte <= 0xEF) {
            dec->need = 2;
            dec->cp = byte & 0x0F;
            dec->len = 1;
            return 0;
        }
        if (byte >= 0xF0 && byte <= 0xF4) {
            dec->need = 3;
            dec->cp = byte & 0x07;
            dec->len = 1;
            return 0;
        }
        dec->need = 0;
        dec->len = 0;
        return -1;
    }

    if ((byte & 0xC0) != 0x80) {
        dec->need = 0;
        dec->len = 0;
        return -1;
    }

    dec->cp = (dec->cp << 6) | (byte & 0x3F);
    dec->len++;
    dec->need--;

    if (dec->need != 0) {
        return 0;
    }

    /* Reject overlong forms, surrogates and out-of-range codepoints. */
    if ((dec->len == 2 && dec->cp < 0x80) ||
        (dec->len == 3 && dec->cp < 0x800) ||
        (dec->len == 4 && dec->cp < 0x10000) ||
        dec->cp > 0x10FFFF ||
        (dec->cp >= 0xD800 && dec->cp <= 0xDFFF)) {
        dec->len = 0;
        return -1;
    }

    if (cp) *cp = dec->cp;
    dec->len = 0;
    return 1;
}

int xcmd_utf8_decode(const char *s, uint32_t *cp)
{
    xcmd_utf8_decoder_t dec;
    int i;

    if (!s || !cp) return -1;

    xcmd_utf8_decoder_init(&dec);
    for (i = 0; s[i]; i++) {
        int r = xcmd_utf8_feed(&dec, (uint8_t)s[i], cp);
        if (r > 0) return i + 1;
        if (r < 0) return -1;
    }
    return -1;
}

int xcmd_utf8_encode(uint32_t cp, char *buf, size_t len)
{
    if (!buf) return -1;

    if (cp < 0x80) {
        if (len < 1) return -1;
        buf[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        if (len < 2) return -1;
        buf[0] = (char)(0xC0 | (cp >> 6));
        buf[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        if (len < 3) return -1;
        buf[0] = (char)(0xE0 | (cp >> 12));
        buf[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    if (cp <= 0x10FFFF) {
        if (len < 4) return -1;
        buf[0] = (char)(0xF0 | (cp >> 18));
        buf[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        buf[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
    return -1;
}

typedef struct {
    uint32_t first;
    uint32_t last;
} utf8_range_t;

static const utf8_range_t zero_width[] = {
    { 0x0300, 0x036F }, { 0x1AB0, 0x1AFF }, { 0x1DC0, 0x1DFF },
    { 0x20D0, 0x20FF }, { 0xFE20, 0xFE2F },
};

static const utf8_range_t double_width[] = {
    { 0x1100, 0x115F }, { 0x2329, 0x232A }, { 0x2E80, 0xA4CF },
    { 0xAC00, 0xD7A3 }, { 0xF900, 0xFAFF }, { 0xFE10, 0xFE19 },
    { 0xFE30, 0xFE6F }, { 0xFF00, 0xFF60 }, { 0xFFE0, 0xFFE6 },
    { 0x1F300, 0x1F64F }, { 0x1F900, 0x1F9FF }, { 0x20000, 0x3FFFD },
};

static int in_ranges(uint32_t cp, const utf8_range_t *r, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (cp >= r[i].first && cp <= r[i].last) {
            return 1;
        }
    }
    return 0;
}

int xcmd_utf8_width(uint32_t cp)
{
    if (in_ranges(cp, zero_width, sizeof(zero_width) / sizeof(zero_width[0]))) {
        return 0;
    }
    if (in_ranges(cp, double_width, sizeof(double_width) / sizeof(double_width[0]))) {
        return 2;
    }
    return 1;
}

int xcmd_utf8_prev(const char *buf, int pos)
{
    int i;
    if (!buf || pos <= 0) return 0;
    i = pos - 1;
    while (i > 0 && ((uint8_t)buf[i] & 0xC0) == 0x80) {
        i--;
    }
    return i;
}

int xcmd_utf8_next(const char *buf, int len, int pos)
{
    int i;
    if (!buf || pos >= len) return len;
    i = pos + 1;
    while (i < len && ((uint8_t)buf[i] & 0xC0) == 0x80) {
        i++;
    }
    return i;
}

int xcmd_utf8_str_width(const char *s, int len)
{
    int i = 0;
    int width = 0;

    if (!s || len <= 0) return 0;

    while (i < len && s[i]) {
        if ((uint8_t)s[i] == 0x1B && i + 1 < len && s[i + 1] == '[') {
            i += 2;
            while (i < len && !((uint8_t)s[i] >= 0x40 && (uint8_t)s[i] <= 0x7E)) {
                i++;
            }
            if (i < len) i++;
            continue;
        }

        if ((uint8_t)s[i] < 0x80) {
            width += ((uint8_t)s[i] >= 32) ? 1 : 0;
            i++;
        } else {
            uint32_t cp;
            int n = xcmd_utf8_decode(s + i, &cp);
            if (n > 0) {
                width += xcmd_utf8_width(cp);
                i += n;
            } else {
                width++;
                i++;
            }
        }
    }
    return width;
}

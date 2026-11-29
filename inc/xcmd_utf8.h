#ifndef XCMD_UTF8_H
#define XCMD_UTF8_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t need;
    uint8_t len;
    uint32_t cp;
} xcmd_utf8_decoder_t;

void xcmd_utf8_decoder_init(xcmd_utf8_decoder_t *dec);

/* 1 = complete codepoint, 0 = need more bytes, <0 = invalid */
int xcmd_utf8_feed(xcmd_utf8_decoder_t *dec, uint8_t byte, uint32_t *cp);

/* Returns consumed bytes, or <0 on invalid/incomplete */
int xcmd_utf8_decode(const char *s, uint32_t *cp);

/* Returns encoded bytes, or <0 if the buffer is too small */
int xcmd_utf8_encode(uint32_t cp, char *buf, size_t len);

/* 0 = combining, 1 = half-width, 2 = full-width/CJK */
int xcmd_utf8_width(uint32_t cp);

/* Codepoint boundary helpers; return byte offsets */
int xcmd_utf8_prev(const char *buf, int pos);
int xcmd_utf8_next(const char *buf, int len, int pos);

/* Visible width of a UTF-8 string, ignoring ANSI CSI sequences */
int xcmd_utf8_str_width(const char *s, int len);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_UTF8_H */

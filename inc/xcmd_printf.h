#ifndef XCMD_PRINTF_H
#define XCMD_PRINTF_H

#include "xcmd_default_confg.h"
#include "xcmd_io.h"
#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file xcmd_printf.h
 * @brief Small printf implementation for resource-constrained targets.
 *
 * Set XCMD_USE_LIBC_PRINTF=1 to fall back to the C library vsnprintf().
 * The built-in formatter supports:
 *   %s %c %d %i %u %o %x %X %p %%
 *   flags: - + space 0 #
 *   width: digits or *, precision: .digits or .*
 *   length: h hh l z
 *
 * Floating point and long long are intentionally unsupported; unsupported
 * specifiers are emitted verbatim so they are easy to spot.
 */

/** snprintf-like bounded formatting. Returns would-be length or -1. */
int xcmd_vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int xcmd_snprintf(char *buf, size_t size, const char *fmt, ...);

/** Streaming formatting directly to an xcmd_io_t. Returns 0 on success. */
int xcmd_vformat_io(xcmd_io_t *io, const char *fmt, va_list ap);
int xcmd_format_io(xcmd_io_t *io, const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_PRINTF_H */

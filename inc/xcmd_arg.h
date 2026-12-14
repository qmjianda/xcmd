#ifndef XCMD_ARG_H
#define XCMD_ARG_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file xcmd_arg.h
 * @brief Small zero-allocation helpers for command argument parsing.
 *
 * These helpers intentionally do not depend on strtol/atoi/scanf. They are
 * meant to keep command implementations short and predictable on MCUs.
 */

/** Parse an unsigned 32-bit integer (decimal or 0x-prefixed hex). */
int xcmd_arg_u32(const char *s, uint32_t *out);

/** Parse a signed 32-bit integer (decimal or 0x-prefixed hex, optional +/-). */
int xcmd_arg_i32(const char *s, int32_t *out);

/** Parse a byte size: decimal/hex with optional K/M/G suffix (1024-based). */
int xcmd_arg_size(const char *s, uint32_t *out);

/** Parse a pointer-sized address (decimal or 0x-prefixed hex). */
int xcmd_arg_addr(const char *s, uintptr_t *out);

/** Parse a boolean: 0/1, on/off, true/false, yes/no (case-insensitive). */
int xcmd_arg_bool(const char *s, uint8_t *out);

typedef enum {
    XCMD_ARG_FLAG = 0, /**< Option has no value; dst is uint8_t* (set to 1). */
    XCMD_ARG_STR,      /**< Option takes a string; dst is const char**. */
    XCMD_ARG_U32,      /**< Option takes a uint32_t; dst is uint32_t*. */
    XCMD_ARG_I32       /**< Option takes an int32_t; dst is int32_t*. */
} xcmd_arg_type_t;

typedef struct {
    char opt;          /**< Short option character, e.g. 'a' for -a. */
    uint8_t type;      /**< xcmd_arg_type_t. */
    void *dst;         /**< Caller-provided output storage (may be NULL). */
} xcmd_opt_t;

#define XCMD_OPT_OK          0
#define XCMD_OPT_ERR_UNKNOWN (-1)
#define XCMD_OPT_ERR_MISSING (-2)
#define XCMD_OPT_ERR_VALUE   (-3)
#define XCMD_OPT_ERR_ARGS    (-4)

/** Optional error detail for xcmd_opt_parse(). */
typedef struct {
    int code;          /**< XCMD_OPT_OK or XCMD_OPT_ERR_*. */
    char opt;          /**< Offending option character (if any). */
    const char *token; /**< Offending token/value (if any). */
} xcmd_opt_status_t;

/**
 * Parse short options from argv[1..]:
 *   -a, -al, -n 10, -n10, -s value, -s=value, --
 *
 * Parsing stops at the first non-option token or at "--". *first_pos receives
 * the index of the first positional argument (or argc if none). Returns 0 on
 * success or a negative XCMD_OPT_ERR_* code. This function never prints; pass
 * a status struct if you want to report the offending option/value.
 */
int xcmd_opt_parse(int argc, char *argv[],
                   const xcmd_opt_t *opts, int opt_count,
                   int *first_pos, xcmd_opt_status_t *status);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_ARG_H */

#include "xcmd_arg.h"

static int parse_uint_prefix(const char *s, uintptr_t *out, const char **end)
{
    const char *p = s;
    const char *digits;
    uintptr_t value = 0;
    uintptr_t max = (uintptr_t)-1;
    int base = 10;

    if (!s || !out) return -1;

    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        base = 16;
        p += 2;
    }
    digits = p;

    while (*p) {
        uintptr_t d;

        if (*p >= '0' && *p <= '9') {
            d = (uintptr_t)(*p - '0');
        } else if (base == 16 && *p >= 'a' && *p <= 'f') {
            d = (uintptr_t)(*p - 'a' + 10);
        } else if (base == 16 && *p >= 'A' && *p <= 'F') {
            d = (uintptr_t)(*p - 'A' + 10);
        } else {
            break;
        }
        if (d >= (uintptr_t)base) break;
        if (value > (max - d) / (uintptr_t)base) return -1;
        value = value * (uintptr_t)base + d;
        p++;
    }

    if (p == digits) return -1;
    *out = value;
    if (end) *end = p;
    return 0;
}

int xcmd_arg_u32(const char *s, uint32_t *out)
{
    uintptr_t value;
    const char *end;

    if (!s || !out) return -1;
    if (parse_uint_prefix(s, &value, &end) != 0 || *end != '\0') return -1;
    if (value > (uintptr_t)((uint32_t)-1)) return -1;
    *out = (uint32_t)value;
    return 0;
}

int xcmd_arg_i32(const char *s, int32_t *out)
{
    const char *p = s;
    const char *end;
    uintptr_t mag;
    int neg = 0;

    if (!s || !out) return -1;
    if (*p == '-') {
        neg = 1;
        p++;
    } else if (*p == '+') {
        p++;
    }
    if (parse_uint_prefix(p, &mag, &end) != 0 || *end != '\0') return -1;

    if (neg) {
        if (mag > (uintptr_t)0x80000000u) return -1;
        *out = (mag == (uintptr_t)0x80000000u)
                   ? INT32_MIN
                   : -(int32_t)mag;
    } else {
        if (mag > (uintptr_t)0x7FFFFFFFu) return -1;
        *out = (int32_t)mag;
    }
    return 0;
}

int xcmd_arg_addr(const char *s, uintptr_t *out)
{
    const char *end;
    uintptr_t value;

    if (!s || !out) return -1;
    if (parse_uint_prefix(s, &value, &end) != 0 || *end != '\0') return -1;
    *out = value;
    return 0;
}

int xcmd_arg_size(const char *s, uint32_t *out)
{
    const char *end;
    uintptr_t value;
    uint32_t mult = 1;
    uint32_t v;

    if (!s || !out) return -1;
    if (parse_uint_prefix(s, &value, &end) != 0) return -1;
    if (value > (uintptr_t)((uint32_t)-1)) return -1;
    v = (uint32_t)value;

    if (*end != '\0') {
        char c = *end;
        if (c == 'k' || c == 'K') {
            mult = 1024u;
            end++;
        } else if (c == 'm' || c == 'M') {
            mult = 1024u * 1024u;
            end++;
        } else if (c == 'g' || c == 'G') {
            mult = 1024u * 1024u * 1024u;
            end++;
        } else {
            return -1;
        }
        if (*end == 'b' || *end == 'B') end++;
        if (*end != '\0') return -1;
        if (v > ((uint32_t)-1) / mult) return -1;
        v *= mult;
    }

    *out = v;
    return 0;
}

static int str_eq_ci(const char *s, const char *lit)
{
    if (!s || !lit) return 0;
    while (*s && *lit) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = (char)(c + ('a' - 'A'));
        if (c != *lit) return 0;
        s++;
        lit++;
    }
    return *s == '\0' && *lit == '\0';
}

int xcmd_arg_bool(const char *s, uint8_t *out)
{
    if (!s || !out) return -1;

    if (str_eq_ci(s, "1") || str_eq_ci(s, "on") ||
        str_eq_ci(s, "true") || str_eq_ci(s, "yes")) {
        *out = 1;
        return 0;
    }
    if (str_eq_ci(s, "0") || str_eq_ci(s, "off") ||
        str_eq_ci(s, "false") || str_eq_ci(s, "no")) {
        *out = 0;
        return 0;
    }
    return -1;
}

static const xcmd_opt_t *opt_find(const xcmd_opt_t *opts, int count, char c)
{
    if (!opts) return NULL;
    for (int i = 0; i < count; i++) {
        if (opts[i].opt == c) return &opts[i];
    }
    return NULL;
}

static int opt_take_value(int *index, int argc, char *argv[],
                          const char *p, const char **value)
{
    if (p[1] != '\0') {
        *value = p + 1;
        if ((*value)[0] == '=') (*value)++;
        return 0;
    }
    if (*index + 1 >= argc) return -1;
    *index += 1;
    *value = argv[*index];
    return 0;
}

static void opt_set_status(xcmd_opt_status_t *status, int code,
                           char opt, const char *token)
{
    if (!status) return;
    status->code = code;
    status->opt = opt;
    status->token = token;
}

int xcmd_opt_parse(int argc, char *argv[],
                   const xcmd_opt_t *opts, int opt_count,
                   int *first_pos, xcmd_opt_status_t *status)
{
    opt_set_status(status, XCMD_OPT_OK, 0, NULL);

    if (!argv || argc < 0 || opt_count < 0 ||
        (opt_count > 0 && !opts)) {
        opt_set_status(status, XCMD_OPT_ERR_ARGS, 0, NULL);
        return XCMD_OPT_ERR_ARGS;
    }
    if (first_pos) *first_pos = 1;

    for (int i = 1; i < argc; i++) {
        const char *tok = argv[i];

        if (!tok || tok[0] != '-' || tok[1] == '\0') {
            if (first_pos) *first_pos = i;
            return XCMD_OPT_OK;
        }
        if (tok[1] == '-' && tok[2] == '\0') {
            if (first_pos) *first_pos = i + 1;
            return XCMD_OPT_OK;
        }
        if (tok[1] == '-') {
            opt_set_status(status, XCMD_OPT_ERR_UNKNOWN, 0, tok);
            return XCMD_OPT_ERR_UNKNOWN;
        }

        for (const char *p = tok + 1; *p; p++) {
            const xcmd_opt_t *spec = opt_find(opts, opt_count, *p);
            const char *value;

            if (!spec) {
                opt_set_status(status, XCMD_OPT_ERR_UNKNOWN, *p, tok);
                return XCMD_OPT_ERR_UNKNOWN;
            }

            if (spec->type == XCMD_ARG_FLAG) {
                if (spec->dst) *(uint8_t *)spec->dst = 1;
                continue;
            }

            if (opt_take_value(&i, argc, argv, p, &value) != 0) {
                opt_set_status(status, XCMD_OPT_ERR_MISSING, *p, NULL);
                return XCMD_OPT_ERR_MISSING;
            }

            switch (spec->type) {
            case XCMD_ARG_STR:
                if (spec->dst) *(const char **)spec->dst = value;
                break;
            case XCMD_ARG_U32: {
                uint32_t v;
                if (xcmd_arg_u32(value, &v) != 0) {
                    opt_set_status(status, XCMD_OPT_ERR_VALUE, *p, value);
                    return XCMD_OPT_ERR_VALUE;
                }
                if (spec->dst) *(uint32_t *)spec->dst = v;
                break;
            }
            case XCMD_ARG_I32: {
                int32_t v;
                if (xcmd_arg_i32(value, &v) != 0) {
                    opt_set_status(status, XCMD_OPT_ERR_VALUE, *p, value);
                    return XCMD_OPT_ERR_VALUE;
                }
                if (spec->dst) *(int32_t *)spec->dst = v;
                break;
            }
            default:
                opt_set_status(status, XCMD_OPT_ERR_ARGS, *p, tok);
                return XCMD_OPT_ERR_ARGS;
            }
            break; /* rest of token was the option value */
        }
    }

    if (first_pos) *first_pos = argc;
    return XCMD_OPT_OK;
}

#include "xcmd_parser.h"

static int parser_is_space(char c)
{
    return c == ' ' || c == '\t';
}

int xcmd_parse_argv(char *line, char *argv[], int max)
{
    char *src;
    char *dst;
    int argc = 0;

    if (!line || !argv || max <= 0) {
        return XCMD_PARSE_ERROR;
    }

    src = line;
    dst = line;

    for (;;) {
        char quote = 0;
        char c;

        while (*src && parser_is_space(*src)) {
            src++;
        }
        if (!*src) {
            break;
        }
        if (argc >= max) {
            return XCMD_PARSE_TOO_MANY;
        }

        argv[argc++] = dst;

        while (*src) {
            c = *src;

            if (quote) {
                if (c == quote) {
                    src++;
                    quote = 0;
                    continue;
                }
                if (c == '\\' && quote == '"') {
                    src++;
                    if (!*src) {
                        return XCMD_PARSE_ERROR;
                    }
                    c = *src;
                }
                *dst++ = c;
                src++;
            } else {
                if (parser_is_space(c)) {
                    break;
                }
                if (c == '"' || c == '\'') {
                    src++;
                    quote = c;
                    continue;
                }
                if (c == '\\') {
                    src++;
                    if (!*src) {
                        return XCMD_PARSE_ERROR;
                    }
                    c = *src;
                }
                *dst++ = c;
                src++;
            }
        }

        if (quote) {
            return XCMD_PARSE_ERROR;
        }

        /* Skip the delimiter before writing the terminator: when dst == src,
         * writing the terminator first would hide the rest of the line. */
        if (*src) {
            src++;
        }
        *dst++ = '\0';
    }

    return argc;
}

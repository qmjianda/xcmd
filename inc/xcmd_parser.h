#ifndef XCMD_PARSER_H
#define XCMD_PARSER_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a command line into argv
 *
 * The line is modified in place: quotes are removed, escapes are resolved,
 * and tokens are NUL-terminated. No memory is allocated.
 *
 * Supported syntax:
 *   - spaces / tabs separate arguments
 *   - "..." and '...' group an argument, including spaces
 *   - inside double quotes, \" \\ \  escape the next character
 *   - single quotes are literal (no escape processing)
 *   - "" / '' produce an empty argument
 *
 * @param line  mutable input line
 * @param argv  output token pointers (points into line)
 * @param max   maximum number of tokens
 * @return argc (>=0), XCMD_PARSE_TOO_MANY, or XCMD_PARSE_ERROR
 */
int xcmd_parse_argv(char *line, char *argv[], int max);

#define XCMD_PARSE_TOO_MANY  (-1)
#define XCMD_PARSE_ERROR     (-2)

#ifdef __cplusplus
}
#endif

#endif /* XCMD_PARSER_H */

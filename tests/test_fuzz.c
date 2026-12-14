#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_arg.h"
#include "xcmd_parser.h"

static uint32_t g_rng = 0x12345678u;

static uint32_t rnd(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

static void fuzz_parser(void)
{
    static const char chars[] = "ab  \t\"'\\#-0123456789xyz";
    char line[128];
    char *argv[8];

    for (int iter = 0; iter < 5000; iter++) {
        size_t len = rnd() % 96;
        char *end;
        int argc;

        for (size_t i = 0; i < len; i++) {
            line[i] = chars[rnd() % (sizeof(chars) - 1)];
        }
        line[len] = '\0';
        end = line + len;

        argc = xcmd_parse_argv(line, argv, 8);
        assert(argc >= XCMD_PARSE_ERROR && argc <= 8);
        if (argc > 0) {
            for (int i = 0; i < argc; i++) {
                assert(argv[i] >= line && argv[i] <= end);
                assert(memchr(argv[i], '\0', (size_t)(end - argv[i] + 1)) != NULL);
            }
        }
    }
}

static void fuzz_options(void)
{
    static const char *opts_names[] = {"-a", "-b", "-n", "-s", "-z", "--", "10",
                                "0x20", "abc", "-", "--long", ""};
    char storage[8][16];
    char *argv[8];
    const xcmd_opt_t opts[] = {
        {'a', XCMD_ARG_FLAG, NULL},
        {'n', XCMD_ARG_U32, NULL},
        {'s', XCMD_ARG_STR, NULL},
        {'b', XCMD_ARG_FLAG, NULL},
    };

    for (int iter = 0; iter < 5000; iter++) {
        int argc = 1 + (int)(rnd() % 7);
        int pos = 0;
        xcmd_opt_status_t st;
        int rc;

        for (int i = 0; i < argc; i++) {
            const char *t = opts_names[rnd() %
                                       (sizeof(opts_names) / sizeof(opts_names[0]))];
            size_t n = strlen(t);
            if (n >= sizeof(storage[i])) n = sizeof(storage[i]) - 1;
            memcpy(storage[i], t, n);
            storage[i][n] = '\0';
            argv[i] = storage[i];
        }
        rc = xcmd_opt_parse(argc, argv, opts, 4, &pos, &st);
        assert(rc == XCMD_OPT_OK || rc < 0);
        if (rc == XCMD_OPT_OK) {
            assert(pos >= 1 && pos <= argc);
        }
    }
}

int main(void)
{
    fuzz_parser();
    fuzz_options();
    printf("fuzz tests passed\n");
    return 0;
}

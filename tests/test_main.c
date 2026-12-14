#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "xcmd.h"
#include "xcmd_parser.h"
#include "xcmd_session.h"
#include "xcmd_cmd.h"
#include "xcmd_line_editor.h"
#include "xcmd_key.h"
#include "xcmd_utf8.h"
#include "xcmd_ext.h"

static int g_failures = 0;

#define TEST_ASSERT(cond) do { \
    if (!(cond)) { \
        printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

#define TEST_ASSERT_STR_EQ(a, b) do { \
    const char *_a = (a); \
    const char *_b = (b); \
    if (!_a || !_b || strcmp(_a, _b) != 0) { \
        printf("  FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, \
               _a ? _a : "(null)", _b ? _b : "(null)"); \
        g_failures++; \
    } \
} while (0)

/* -------------------------------------------------------------------------- */
/* Mock transport                                                             */
/* -------------------------------------------------------------------------- */

static char g_out[16384];
static size_t g_out_len;
static const char *g_in;
static size_t g_in_len;
static size_t g_in_pos;

static void out_reset(void)
{
    g_out_len = 0;
    g_out[0] = '\0';
}

static void in_set(const char *s)
{
    g_in = s;
    g_in_len = s ? strlen(s) : 0;
    g_in_pos = 0;
}

static int test_get_char(uint8_t *ch)
{
    if (!g_in || g_in_pos >= g_in_len) {
        return 0;
    }
    *ch = (uint8_t)g_in[g_in_pos++];
    return 1;
}

static int test_put_char(uint8_t ch)
{
    if (g_out_len + 1 < sizeof(g_out)) {
        g_out[g_out_len++] = (char)ch;
        g_out[g_out_len] = '\0';
    }
    return 1;
}

/* -------------------------------------------------------------------------- */
/* Test commands                                                              */
/* -------------------------------------------------------------------------- */

static int g_argc;
static char g_argv[8][32];

static void args_reset(void)
{
    g_argc = 0;
    memset(g_argv, 0, sizeof(g_argv));
}

static int cmd_args(int argc, char **argv)
{
    int i;

    g_argc = argc;
    for (i = 0; i < argc && i < 8; i++) {
        strncpy(g_argv[i], argv[i], sizeof(g_argv[i]) - 1);
        g_argv[i][sizeof(g_argv[i]) - 1] = '\0';
    }
    xcmd_session_print_current("argc=%d\r\n", argc);
    return 0;
}

static int cmd_noop(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    xcmd_session_print_current("noop\r\n");
    return 0;
}

static int cmd_opt_test(int argc, char **argv)
{
    uint8_t flag = 0;
    uint32_t num = 0;
    int32_t inum = 0;
    const char *str = NULL;
    int pos = 1;
    xcmd_opt_status_t ost;
    const xcmd_opt_t opts[] = {
        {'a', XCMD_ARG_FLAG, &flag},
        {'n', XCMD_ARG_U32, &num},
        {'i', XCMD_ARG_I32, &inum},
        {'s', XCMD_ARG_STR, &str},
    };

    if (xcmd_opt_parse(argc, argv, opts, 4, &pos, &ost) != XCMD_OPT_OK) {
        if (ost.code == XCMD_OPT_ERR_UNKNOWN) {
            xcmd_session_print_current("Unknown option: %s\r\n",
                                       ost.token ? ost.token : "?");
        } else if (ost.code == XCMD_OPT_ERR_MISSING) {
            xcmd_session_print_current("Missing value for -%c\r\n", ost.opt);
        } else {
            xcmd_session_print_current("Invalid value for -%c: %s\r\n",
                                       ost.opt,
                                       ost.token ? ost.token : "");
        }
        return -1;
    }
    xcmd_session_print_current("flag=%u n=%lu i=%ld s=%s pos=%d argc=%d\r\n",
                               (unsigned)flag, (unsigned long)num,
                               (long)inum, str ? str : "-", pos, argc);
    return 0;
}

static int cmd_sub_get(int argc, char **argv)
{
    xcmd_session_print_current("get %s\r\n", argc > 1 ? argv[1] : "-");
    return 0;
}

static int cmd_sub_set(int argc, char **argv)
{
    xcmd_session_print_current("set %s\r\n", argc > 1 ? argv[1] : "-");
    return 0;
}

static const xcmd_subcmd_t test_subcmds[] = {
    {"get", cmd_sub_get, "get value"},
    {"set", cmd_sub_set, "set value"},
};

static int cmd_sub(int argc, char **argv)
{
    return xcmd_subcmd_dispatch(argc, argv, test_subcmds, 2);
}

static const xcmd_cmd_t test_cmds[] = {
    {"args", cmd_args, "args test"},
    {"noop", cmd_noop, "noop test"},
    {"opt", cmd_opt_test, "option parse test"},
    {"sub", cmd_sub, "subcommand test"},
};

static const xcmd_cmd_t duplicate_cmd[] = {
    {"noop", cmd_noop, "duplicate"},
};

static const xcmd_cmd_t temp_cmd[] = {
    {"temp_cmd", cmd_noop, "temp"},
};

static const xcmd_cmd_t utf8_cmds[] = {
    { .name = "\xE4\xB8\xAD\xE6\x96\x87", .func = cmd_noop, .help = "utf8 cmd" },
};

/* -------------------------------------------------------------------------- */
/* Tests                                                                      */
/* -------------------------------------------------------------------------- */

static void test_io_simple(void)
{
    xcmd_io_simple_t sio;
    uint8_t b;

    TEST_ASSERT(xcmd_io_simple_init(&sio, test_get_char, test_put_char) == 0);

    in_set("ab");
    TEST_ASSERT(xcmd_io_read(&sio.io, &b, 1) == 1);
    TEST_ASSERT(b == 'a');

    out_reset();
    TEST_ASSERT(xcmd_io_write(&sio.io, "xy", 2) == 2);
    TEST_ASSERT_STR_EQ(g_out, "xy");
}

static void test_utf8(void)
{
    uint32_t cp;
    char buf[8];
    const char *ansi = "\x1B[32m\xE4\xB8\xAD\x1B[0m";

    TEST_ASSERT(xcmd_utf8_decode("\xE4\xB8\xAD", &cp) == 3);
    TEST_ASSERT(cp == 0x4E2D);
    TEST_ASSERT(xcmd_utf8_width('a') == 1);
    TEST_ASSERT(xcmd_utf8_width(0x4E2D) == 2);
    TEST_ASSERT(xcmd_utf8_width(0x0301) == 0);

    TEST_ASSERT(xcmd_utf8_encode(0x4E2D, buf, sizeof(buf)) == 3);
    TEST_ASSERT(memcmp(buf, "\xE4\xB8\xAD", 3) == 0);

    TEST_ASSERT(xcmd_utf8_prev("a\xE4\xB8\xAD", 4) == 1);
    TEST_ASSERT(xcmd_utf8_next("a\xE4\xB8\xAD", 4, 1) == 4);
    TEST_ASSERT(xcmd_utf8_str_width(ansi, (int)strlen(ansi)) == 2);
}

static void test_key_decoder(void)
{
    xcmd_key_decoder_t dec;
    xcmd_key_event_t evt;

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 'a', &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_CHAR && evt.ch == 'a');
    TEST_ASSERT(xcmd_key_decode(&dec, '\r', &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_ENTER);

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 0x1B, &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, '[', &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, 'A', &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_UP);

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 0x1B, &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, '[', &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, '1', &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, ';', &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, '5', &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, 'C', &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_RIGHT && evt.mods == XCMD_MOD_CTRL);

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 0xE4, &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, 0xB8, &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, 0xAD, &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_CHAR && evt.ch == 0x4E2D);

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 0xE4, &evt) == 0);
    TEST_ASSERT(xcmd_key_decode(&dec, 'x', &evt) < 0);

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 0x15, &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_CTRL_U && evt.mods == XCMD_MOD_CTRL);
    TEST_ASSERT(xcmd_keymap_lookup(&evt) == XCMD_ACT_DELETE_TO_START);

    xcmd_key_decoder_init(&dec);
    TEST_ASSERT(xcmd_key_decode(&dec, 0x17, &evt) == 1);
    TEST_ASSERT(evt.code == XCMD_KEY_CTRL_W && evt.mods == XCMD_MOD_CTRL);
    TEST_ASSERT(xcmd_keymap_lookup(&evt) == XCMD_ACT_DELETE_WORD);
}

static void test_editor_ctrl_keys(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);

    xcmd_le_set_line(&s.editor, "abc");
    evt.code = XCMD_KEY_CTRL_U;
    evt.ch = 0;
    evt.mods = XCMD_MOD_CTRL;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "");
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 0);

    xcmd_le_set_line(&s.editor, "abc");
    evt.code = XCMD_KEY_CTRL_A;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 0);

    evt.code = XCMD_KEY_CTRL_K;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "");
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 0);

    xcmd_le_set_line(&s.editor, "abc");
    evt.code = XCMD_KEY_CTRL_E;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 3);
}

static void test_editor_ctrl_w(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_le_set_line(&s.editor, "hello world");
    evt.code = XCMD_KEY_CTRL_W;
    evt.ch = 0;
    evt.mods = XCMD_MOD_CTRL;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "hello ");
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 6);

    xcmd_le_set_line(&s.editor, "hello   ");
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "");
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 0);
}

static void test_line_editor_utf8(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);

    evt.code = XCMD_KEY_CHAR; evt.ch = 0x4E2D; evt.mods = 0;
    xcmd_le_feed(&s.editor, &evt);
    evt.ch = 'a';
    xcmd_le_feed(&s.editor, &evt);
    evt.ch = 0x6587;
    xcmd_le_feed(&s.editor, &evt);

    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "\xE4\xB8\xAD" "a" "\xE6\x96\x87");
    TEST_ASSERT(xcmd_le_get_length(&s.editor) == 7);
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 7);

    evt.code = XCMD_KEY_LEFT; evt.ch = 0;
    xcmd_le_feed(&s.editor, &evt);
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 3);

    evt.code = XCMD_KEY_BACKSPACE;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "a" "\xE6\x96\x87");
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 0);

    evt.code = XCMD_KEY_END;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 4);

    evt.code = XCMD_KEY_HOME;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 0);

    xcmd_session_set_prompt(&s, "\x1B[32m\xE4\xB8\xAD\xE6\x96\x87> \x1B[0m");
    TEST_ASSERT(s.editor.prompt_width == 6);
}

static void test_exec_echo(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "echo hello world") == 0);
    TEST_ASSERT_STR_EQ(g_out, "hello world\r\n");
    TEST_ASSERT(xcmd_session_get_current() == NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "echo -n hi") == 0);
    TEST_ASSERT_STR_EQ(g_out, "hi\r\n");

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "echo -e 'a\\nb'") == 0);
    TEST_ASSERT_STR_EQ(g_out, "a\nb\r\n");

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "echo -e 'A\\x42'") == 0);
    TEST_ASSERT_STR_EQ(g_out, "AB\r\n");

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "echo -- -n") == 0);
    TEST_ASSERT_STR_EQ(g_out, "-n\r\n");

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "echo -x") == 0);
    TEST_ASSERT_STR_EQ(g_out, "-x\r\n");
}

static void test_arg_helpers(void)
{
    uint32_t u = 0;
    int32_t i = 0;
    uint8_t b = 0;
    uintptr_t addr = 0;

    TEST_ASSERT(xcmd_arg_u32("0", &u) == 0 && u == 0);
    TEST_ASSERT(xcmd_arg_u32("42", &u) == 0 && u == 42);
    TEST_ASSERT(xcmd_arg_u32("0x2a", &u) == 0 && u == 42);
    TEST_ASSERT(xcmd_arg_u32("0XFFFFFFFF", &u) == 0 && u == 0xFFFFFFFFu);
    TEST_ASSERT(xcmd_arg_u32("-1", &u) != 0);
    TEST_ASSERT(xcmd_arg_u32("12x", &u) != 0);
    TEST_ASSERT(xcmd_arg_u32("0x", &u) != 0);
    TEST_ASSERT(xcmd_arg_u32("4294967296", &u) != 0);
    TEST_ASSERT(xcmd_arg_u32(NULL, &u) != 0);
    TEST_ASSERT(xcmd_arg_u32("1", NULL) != 0);

    TEST_ASSERT(xcmd_arg_i32("0", &i) == 0 && i == 0);
    TEST_ASSERT(xcmd_arg_i32("-7", &i) == 0 && i == -7);
    TEST_ASSERT(xcmd_arg_i32("+12", &i) == 0 && i == 12);
    TEST_ASSERT(xcmd_arg_i32("-0x10", &i) == 0 && i == -16);
    TEST_ASSERT(xcmd_arg_i32("-2147483648", &i) == 0 && i == INT32_MIN);
    TEST_ASSERT(xcmd_arg_i32("2147483647", &i) == 0 && i == INT32_MAX);
    TEST_ASSERT(xcmd_arg_i32("2147483648", &i) != 0);
    TEST_ASSERT(xcmd_arg_i32("-2147483649", &i) != 0);

    TEST_ASSERT(xcmd_arg_size("64", &u) == 0 && u == 64);
    TEST_ASSERT(xcmd_arg_size("1K", &u) == 0 && u == 1024);
    TEST_ASSERT(xcmd_arg_size("2kb", &u) == 0 && u == 2048);
    TEST_ASSERT(xcmd_arg_size("1M", &u) == 0 && u == 1024u * 1024u);
    TEST_ASSERT(xcmd_arg_size("0x10", &u) == 0 && u == 16);
    TEST_ASSERT(xcmd_arg_size("1T", &u) != 0);
    TEST_ASSERT(xcmd_arg_size("4G", &u) != 0);

    TEST_ASSERT(xcmd_arg_addr("0x1234", &addr) == 0 && addr == 0x1234);
    TEST_ASSERT(xcmd_arg_addr("nope", &addr) != 0);

    TEST_ASSERT(xcmd_arg_bool("1", &b) == 0 && b == 1);
    TEST_ASSERT(xcmd_arg_bool("ON", &b) == 0 && b == 1);
    TEST_ASSERT(xcmd_arg_bool("true", &b) == 0 && b == 1);
    TEST_ASSERT(xcmd_arg_bool("0", &b) == 0 && b == 0);
    TEST_ASSERT(xcmd_arg_bool("Off", &b) == 0 && b == 0);
    TEST_ASSERT(xcmd_arg_bool("maybe", &b) != 0);
}

static void test_subcmd_dispatch(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "sub get x") == 0);
    TEST_ASSERT(strstr(g_out, "get x") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "sub set 7") == 0);
    TEST_ASSERT(strstr(g_out, "set 7") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "sub") == -1);
    TEST_ASSERT(strstr(g_out, "Usage: sub <subcommand>") != NULL);
    TEST_ASSERT(strstr(g_out, "get") != NULL);
    TEST_ASSERT(strstr(g_out, "set") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "sub nope") == -1);
    TEST_ASSERT(strstr(g_out, "Unknown subcommand: nope") != NULL);
}

static void test_arg_options(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt -a -n 42 -i -7 -s hello") == 0);
    TEST_ASSERT(strstr(g_out, "flag=1 n=42 i=-7 s=hello pos=8 argc=8") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt -a -n0x10 -- -x") == 0);
    TEST_ASSERT(strstr(g_out, "flag=1 n=16 i=0 s=- pos=4 argc=5") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt -s=abc") == 0);
    TEST_ASSERT(strstr(g_out, "flag=0 n=0 i=0 s=abc pos=2 argc=2") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt") == 0);
    TEST_ASSERT(strstr(g_out, "flag=0 n=0 i=0 s=- pos=1 argc=1") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt -z") == -1);
    TEST_ASSERT(strstr(g_out, "Unknown option: -z") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt -n") == -1);
    TEST_ASSERT(strstr(g_out, "Missing value for -n") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "opt -n nope") == -1);
    TEST_ASSERT(strstr(g_out, "Invalid value for -n: nope") != NULL);
}

static void test_whitespace_line(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "   ") == 0);
    TEST_ASSERT(strstr(g_out, "does not exist") == NULL);
}

static int mock_complete(xcmd_line_editor_t *le, const char *text,
                         int word_id, char *matches[], int max)
{
    (void)le;
    (void)word_id;
    (void)max;
    if (strcmp(text, "de") == 0) {
        matches[0] = "/dev/";
        return 1;
    }
    return 0;
}

static void test_completion_replace(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_le_set_line(&s.editor, "cat de");
    xcmd_le_set_complete_cb(&s.editor, mock_complete);

    out_reset();
    evt.code = XCMD_KEY_TAB;
    evt.ch = 0;
    evt.mods = 0;
    xcmd_le_feed(&s.editor, &evt);

    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "cat /dev/");
    TEST_ASSERT(xcmd_le_get_cursor(&s.editor) == 9);
    TEST_ASSERT(strstr(g_out, "cat /dev/") != NULL);
}

static void test_completion_command(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_le_set_line(&s.editor, "he");
    evt.code = XCMD_KEY_TAB;
    evt.ch = 0;
    evt.mods = 0;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "help ");
}

static int mock_complete_multi(xcmd_line_editor_t *le, const char *text,
                               int word_id, char *matches[], int max)
{
    (void)le;
    (void)word_id;
    (void)max;
    if (strcmp(text, "he") == 0 || strcmp(text, "hel") == 0) {
        matches[0] = "hello";
        matches[1] = "help";
        return 2;
    }
    return 0;
}

static void test_completion_common_prefix(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_le_set_line(&s.editor, "he");
    xcmd_le_set_complete_cb(&s.editor, mock_complete_multi);

    evt.code = XCMD_KEY_TAB;
    evt.ch = 0;
    evt.mods = 0;
    out_reset();
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "hel");
    TEST_ASSERT(strstr(g_out, "hello") == NULL);

    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT(strstr(g_out, "hello") != NULL);
    TEST_ASSERT(strstr(g_out, "help") != NULL);
}

static void test_empty_line(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    in_set("\r");
    out_reset();
    for (i = 0; i < 4; i++) {
        xcmd_session_task(&s);
    }
    TEST_ASSERT(strstr(g_out, "\r\n") != NULL);
    TEST_ASSERT(xcmd_session_get_current() == NULL);
}

static int g_hook1_calls;
static int g_hook2_calls;

static int hook1(xcmd_evt_t *evt)
{
    (void)evt;
    g_hook1_calls++;
    return 0;
}

static int hook2(xcmd_evt_t *evt)
{
    g_hook2_calls++;
    evt->handled = 1;
    return 0;
}

static void test_ext_hooks(void)
{
    static xcmd_session_t s1;
    static xcmd_session_t s2;
    xcmd_evt_t evt;

    TEST_ASSERT(xcmd_session_init_simple(&s1, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    TEST_ASSERT(xcmd_session_init_simple(&s2, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);

    g_hook1_calls = 0;
    g_hook2_calls = 0;
    TEST_ASSERT(xcmd_ext_register(&s1, hook1, NULL) == 0);
    TEST_ASSERT(xcmd_ext_register(&s1, hook2, NULL) == 0);

    memset(&evt, 0, sizeof(evt));
    evt.type = XCMD_EVT_PRE_EXEC;
    TEST_ASSERT(xcmd_ext_emit(&s1, &evt) == 0);
    TEST_ASSERT(g_hook1_calls == 1);
    TEST_ASSERT(g_hook2_calls == 1);
    TEST_ASSERT(evt.handled == 1);

    /* A different session must not see s1's hooks. */
    g_hook1_calls = 0;
    g_hook2_calls = 0;
    memset(&evt, 0, sizeof(evt));
    TEST_ASSERT(xcmd_ext_emit(&s2, &evt) == 0);
    TEST_ASSERT(g_hook1_calls == 0);
    TEST_ASSERT(g_hook2_calls == 0);

    /* Re-init clears the hook list. */
    TEST_ASSERT(xcmd_session_init_simple(&s1, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    g_hook1_calls = 0;
    g_hook2_calls = 0;
    memset(&evt, 0, sizeof(evt));
    xcmd_ext_emit(&s1, &evt);
    TEST_ASSERT(g_hook1_calls == 0);
    TEST_ASSERT(g_hook2_calls == 0);
}

static void test_prompt(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_session_set_prompt(&s, "test> ");
    TEST_ASSERT_STR_EQ(xcmd_session_get_prompt(&s), "test> ");
}

static void test_parser(void)
{
    char line[128];
    char *argv[8];
    int argc;

    strcpy(line, "a \"b c\" \"\" d\\ e");
    argc = xcmd_parse_argv(line, argv, 8);
    TEST_ASSERT(argc == 4);
    TEST_ASSERT_STR_EQ(argv[0], "a");
    TEST_ASSERT_STR_EQ(argv[1], "b c");
    TEST_ASSERT_STR_EQ(argv[2], "");
    TEST_ASSERT_STR_EQ(argv[3], "d e");

    strcpy(line, "a \"b");
    TEST_ASSERT(xcmd_parse_argv(line, argv, 8) == XCMD_PARSE_ERROR);

    strcpy(line, "a b c d");
    TEST_ASSERT(xcmd_parse_argv(line, argv, 3) == XCMD_PARSE_TOO_MANY);

    strcpy(line, "   ");
    TEST_ASSERT(xcmd_parse_argv(line, argv, 8) == 0);

    strcpy(line, "a 'b c' d");
    argc = xcmd_parse_argv(line, argv, 8);
    TEST_ASSERT(argc == 3);
    TEST_ASSERT_STR_EQ(argv[0], "a");
    TEST_ASSERT_STR_EQ(argv[1], "b c");
    TEST_ASSERT_STR_EQ(argv[2], "d");

    strcpy(line, "a 'b\\\"c'");
    argc = xcmd_parse_argv(line, argv, 8);
    TEST_ASSERT(argc == 2);
    TEST_ASSERT_STR_EQ(argv[1], "b\\\"c");

    strcpy(line, "a \"b'c\"");
    argc = xcmd_parse_argv(line, argv, 8);
    TEST_ASSERT(argc == 2);
    TEST_ASSERT_STR_EQ(argv[1], "b'c");

    strcpy(line, "a'b'\"c\"d");
    argc = xcmd_parse_argv(line, argv, 8);
    TEST_ASSERT(argc == 1);
    TEST_ASSERT_STR_EQ(argv[0], "abcd");

    strcpy(line, "a 'b");
    TEST_ASSERT(xcmd_parse_argv(line, argv, 8) == XCMD_PARSE_ERROR);
}

static void test_quoted_args(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    args_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "args \"a b\" \"\" c") == 0);
    TEST_ASSERT(g_argc == 4);
    TEST_ASSERT_STR_EQ(g_argv[1], "a b");
    TEST_ASSERT_STR_EQ(g_argv[2], "");
    TEST_ASSERT_STR_EQ(g_argv[3], "c");
}

static void test_duplicate_register(void)
{
    TEST_ASSERT(xcmd_cmd_register(duplicate_cmd, 1) == -1);
    TEST_ASSERT(xcmd_cmd_find("definitely_missing") == NULL);
    TEST_ASSERT(xcmd_cmd_find("noop") != NULL);
}

static void test_cmd_registry(void)
{
    TEST_ASSERT(xcmd_cmd_register(temp_cmd, 1) == 0);
    TEST_ASSERT(xcmd_cmd_find("temp_cmd") != NULL);
    TEST_ASSERT(xcmd_cmd_register(temp_cmd, 1) == -1);
    TEST_ASSERT(xcmd_cmd_unregister("temp_cmd") == 0);
    TEST_ASSERT(xcmd_cmd_find("temp_cmd") == NULL);
    TEST_ASSERT(xcmd_cmd_register(temp_cmd, 1) == 0);
    TEST_ASSERT(xcmd_cmd_unregister("temp_cmd") == 0);
}

static void test_exec_too_long(void)
{
    static xcmd_session_t s;
    char long_cmd[XCMD_LINE_MAX_LENGTH + 8];

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    memset(long_cmd, 'a', sizeof(long_cmd) - 1);
    long_cmd[sizeof(long_cmd) - 1] = '\0';
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, long_cmd) == -1);
    TEST_ASSERT(strstr(g_out, "line too long") != NULL);
}

static void test_too_many_args(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "args a b c d e f g h i") == -1);
    TEST_ASSERT(strstr(g_out, "too many arguments") != NULL);
}

static void test_task_whitespace(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    in_set("   \r");
    out_reset();
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }
    TEST_ASSERT(strstr(g_out, "does not exist") == NULL);
    TEST_ASSERT(xcmd_session_get_current() == NULL);
}

static void test_task_exec(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_session_set_prompt(&s, "p> ");
    in_set("noop\r");
    out_reset();
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }
    TEST_ASSERT(strstr(g_out, "noop") != NULL);
    TEST_ASSERT(xcmd_session_get_current() == NULL);
}

static void test_task_utf8(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    xcmd_session_set_prompt(&s, "u> ");

    in_set("\xE4\xB8\xAD\xE6\x96\x87\r");
    out_reset();
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }
    TEST_ASSERT(strstr(g_out, "noop") != NULL);

    args_reset();
    in_set("args \xE4\xB8\xAD\xE6\x96\x87\r");
    for (i = 0; i < 20; i++) {
        xcmd_session_task(&s);
    }
    TEST_ASSERT(g_argc == 2);
    TEST_ASSERT_STR_EQ(g_argv[1], "\xE4\xB8\xAD\xE6\x96\x87");
}

static void test_builtin_history(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    in_set("echo first\r");
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "history") == 0);
    TEST_ASSERT(strstr(g_out, "echo first") != NULL);
}

static void test_builtin_clear_version(void)
{
    static xcmd_session_t s;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "clear") == 0);
    TEST_ASSERT(strstr(g_out, "\033[2J") == NULL);
    TEST_ASSERT(strstr(g_out, "\r\n") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "version") == 0);
    TEST_ASSERT(strstr(g_out, VERSION) != NULL);
}

static void test_builtin_history_clear(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    in_set("echo first\r");
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "history") == 0);
    TEST_ASSERT(strstr(g_out, "   1  echo first") != NULL);

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "history -c") == 0);
    TEST_ASSERT_STR_EQ(g_out, "\r\n");
    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "history") == 0);
    TEST_ASSERT_STR_EQ(g_out, "\r\n");

    out_reset();
    TEST_ASSERT(xcmd_session_exec(&s, "history bad") == -1);
    TEST_ASSERT(strstr(g_out, "Usage: history") != NULL);
}

static void test_history_prefix_search(void)
{
    static xcmd_session_t s;
    xcmd_key_event_t evt;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);
    in_set("echo one\r");
    for (i = 0; i < 12; i++) xcmd_session_task(&s);
    in_set("help\r");
    for (i = 0; i < 12; i++) xcmd_session_task(&s);
    in_set("echo two\r");
    for (i = 0; i < 12; i++) xcmd_session_task(&s);

    xcmd_le_set_line(&s.editor, "echo");
    evt.code = XCMD_KEY_UP;
    evt.ch = 0;
    evt.mods = 0;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "echo two");

    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "help");

    evt.code = XCMD_KEY_DOWN;
    xcmd_le_feed(&s.editor, &evt);
    TEST_ASSERT_STR_EQ(xcmd_le_get_line(&s.editor), "echo two");
}

static void test_task_history(void)
{
    static xcmd_session_t s;
    int i;

    TEST_ASSERT(xcmd_session_init_simple(&s, test_get_char, test_put_char,
                                         xcmd_term_get_dumb_ops()) == 0);

    /* First command: "noop" */
    in_set("noop\r");
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }

    /* Up arrow -> history, then Enter */
    in_set("\x1B[A\r");
    out_reset();
    for (i = 0; i < 12; i++) {
        xcmd_session_task(&s);
    }
    TEST_ASSERT(strstr(g_out, "noop") != NULL);
}

int main(void)
{
    TEST_ASSERT(xcmd_cmd_register(test_cmds, 4) == 0);
    TEST_ASSERT(xcmd_cmd_register(utf8_cmds, 1) == 0);

    printf("test_io_simple\n");
    test_io_simple();
    printf("test_utf8\n");
    test_utf8();
    printf("test_key_decoder\n");
    test_key_decoder();
    printf("test_line_editor_utf8\n");
    test_line_editor_utf8();
    printf("test_editor_ctrl_keys\n");
    test_editor_ctrl_keys();
    printf("test_editor_ctrl_w\n");
    test_editor_ctrl_w();
    printf("test_exec_echo\n");
    test_exec_echo();
    printf("test_arg_helpers\n");
    test_arg_helpers();
    printf("test_arg_options\n");
    test_arg_options();
    printf("test_subcmd_dispatch\n");
    test_subcmd_dispatch();
    printf("test_whitespace_line\n");
    test_whitespace_line();
    printf("test_completion_command\n");
    test_completion_command();
    printf("test_completion_common_prefix\n");
    test_completion_common_prefix();
    printf("test_completion_replace\n");
    test_completion_replace();
    printf("test_empty_line\n");
    test_empty_line();
    printf("test_ext_hooks\n");
    test_ext_hooks();
    printf("test_prompt\n");
    test_prompt();
    printf("test_parser\n");
    test_parser();
    printf("test_quoted_args\n");
    test_quoted_args();
    printf("test_duplicate_register\n");
    test_duplicate_register();
    printf("test_cmd_registry\n");
    test_cmd_registry();
    printf("test_exec_too_long\n");
    test_exec_too_long();
    printf("test_too_many_args\n");
    test_too_many_args();
    printf("test_task_whitespace\n");
    test_task_whitespace();
    printf("test_task_exec\n");
    test_task_exec();
    printf("test_task_utf8\n");
    test_task_utf8();
    printf("test_builtin_clear_version\n");
    test_builtin_clear_version();
    printf("test_builtin_history\n");
    test_builtin_history();
    printf("test_builtin_history_clear\n");
    test_builtin_history_clear();
    printf("test_history_prefix_search\n");
    test_history_prefix_search();
    printf("test_task_history\n");
    test_task_history();

    if (g_failures) {
        printf("FAILED: %d assertion(s)\n", g_failures);
        return 1;
    }

    printf("ALL TESTS PASSED\n");
    return 0;
}

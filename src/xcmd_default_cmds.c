/*
 * @Author: your name
 * @Date: 2021-09-15 00:11:50
 * @Description: Built-in commands: help / clear / echo / history / version /
 * optional logo
 */
#include "xcmd_default_confg.h"
#include "xcmd_default_cmds.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"
#include <string.h>

static int cmd_clear(int argc, char* argv[])
{
    xcmd_session_t *sess = xcmd_session_get_current();

    (void)argc;
    (void)argv;
    if (!sess || !sess->term_io) return 0;
    if (sess->term.ops && sess->term.ops->clear_line) {
        xcmd_io_puts(sess->term_io, "\033[2J\033[H");
    } else {
        xcmd_io_puts(sess->term_io, "\r\n");
    }
    return 0;
}

static int cmd_help(int argc, char* argv[])
{
    const xcmd_cmd_t *p = NULL;

    if (argc > 1) {
        p = xcmd_cmd_find(argv[1]);
        if (!p) {
            xcmd_session_print_current("cmd \"%s\" does not exist\r\n", argv[1]);
            return -1;
        }
        xcmd_session_print_current("%s\r\n", p->help ? p->help : "");
        return 0;
    }

    XCMD_CMD_FOR_EACH(p)
    {
        if (p->name && p->help) {
            xcmd_session_print_current("%-20s %s\r\n", p->name, p->help);
        }
    }
    return 0;
}

static int echo_hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void echo_escaped(const char *s)
{
    xcmd_session_t *sess = xcmd_session_get_current();
    xcmd_io_t *out = sess ? xcmd_session_get_stdout(sess) : NULL;

    if (!out || !s) return;

    while (*s) {
        if (*s != '\\') {
            xcmd_io_putc(out, (uint8_t)*s++);
            continue;
        }
        s++;
        if (!*s) {
            xcmd_io_putc(out, '\\');
            break;
        }
        switch (*s) {
        case 'n': xcmd_io_putc(out, '\n'); s++; break;
        case 'r': xcmd_io_putc(out, '\r'); s++; break;
        case 't': xcmd_io_putc(out, '\t'); s++; break;
        case '\\': xcmd_io_putc(out, '\\'); s++; break;
        case '0': xcmd_io_putc(out, '\0'); s++; break;
        case 'x': {
            int hi = echo_hex_digit(s[1]);
            int lo = echo_hex_digit(s[2]);
            if (hi >= 0 && lo >= 0) {
                xcmd_io_putc(out, (uint8_t)((hi << 4) | lo));
                s += 3;
            } else {
                xcmd_io_putc(out, '\\');
                xcmd_io_putc(out, 'x');
                s++;
            }
            break;
        }
        default:
            xcmd_io_putc(out, '\\');
            xcmd_io_putc(out, (uint8_t)*s++);
            break;
        }
    }
}

static int cmd_echo(int argc, char* argv[])
{
    int no_newline = 0;
    int escapes = 0;
    int end_opts = 0;
    int i = 1;
    int first = 1;

    while (i < argc) {
        const char *arg = argv[i];

        if (!end_opts && arg[0] == '-' && arg[1] != '\0') {
            if (arg[1] == '-' && arg[2] == '\0') {
                end_opts = 1;
                i++;
                continue;
            }
            {
                int valid = 1;
                for (const char *p = arg + 1; *p; p++) {
                    if (*p == 'n') {
                        no_newline = 1;
                    } else if (*p == 'e') {
                        escapes = 1;
                    } else if (*p == 'E') {
                        escapes = 0;
                    } else {
                        valid = 0;
                        break;
                    }
                }
                if (valid) {
                    i++;
                    continue;
                }
                end_opts = 1;
            }
        }

        if (!first) {
            xcmd_session_print_current(" ");
        }
        if (escapes) {
            echo_escaped(arg);
        } else {
            xcmd_session_print_current("%s", arg);
        }
        first = 0;
        i++;
    }

    if (!no_newline) {
        xcmd_session_print_current("\r\n");
    }
    {
        xcmd_session_t *sess = xcmd_session_get_current();
        if (sess) {
            /* On a terminal, -n keeps prompt-after-output safe by letting the
             * session add a line break; redirected output stays exact. */
            sess->suppress_newline = no_newline ? 0 : 1;
        }
    }
    return 0;
}

#if XCMD_ENABLE_INTERACTIVE && XCMD_HISTORY_MAX_NUM > 0
static int cmd_history(int argc, char* argv[])
{
    xcmd_session_t *sess = xcmd_session_get_current();
    uint16_t count;

    if (!sess) return 0;

    if (argc > 1) {
        if (argc == 2 && strcmp(argv[1], "-c") == 0) {
            xcmd_le_history_clear(&sess->editor);
            return 0;
        }
        xcmd_session_print_current("Usage: history [-c]\r\n");
        return -1;
    }

    count = xcmd_le_history_count(&sess->editor);
    for (uint16_t i = 0; i < count; i++) {
        const char *line = xcmd_le_history_get(&sess->editor, i);
        if (line) {
            xcmd_session_print_current("%4u  %s\r\n",
                                       (unsigned)(i + 1), line);
        }
    }
    return 0;
}
#endif

static int cmd_version(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    xcmd_session_print_current("xcmd %s\r\n", VERSION);
#if XCMD_ENABLE_INTERACTIVE
    xcmd_session_print_current(
        "caps: input=editor interactive=1 utf8=%d history=%d completion=1 "
        "line_max=%d param_max=%d\r\n",
        XCMD_ENABLE_UTF8 ? 1 : 0, XCMD_HISTORY_MAX_NUM,
        XCMD_LINE_MAX_LENGTH, XCMD_PARAM_MAX_NUM);
#elif XCMD_ENABLE_LINE_INPUT
    xcmd_session_print_current(
        "caps: input=line interactive=0 utf8=0 history=0 completion=0 "
        "line_max=%d param_max=%d\r\n",
        XCMD_LINE_MAX_LENGTH, XCMD_PARAM_MAX_NUM);
#else
    xcmd_session_print_current(
        "caps: input=none interactive=0 utf8=0 history=0 completion=0 "
        "line_max=%d param_max=%d\r\n",
        XCMD_LINE_MAX_LENGTH, XCMD_PARAM_MAX_NUM);
#endif
    return 0;
}

#if XCMD_ENABLE_LOGO
static int cmd_logo(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    char *log = "\
 _  _  ___  __  __  ____  \r\n\
( \\/ )/ __)(  \\/  )(  _ \\ \r\n\
 )  (( (__  )    (  )(_) )\r\n\
(_/\\_)\\___)(_/\\/\\_)(____/\r\n ";
    xcmd_session_print_current("%s", log);
    xcmd_session_print_current("\r\n%-10s %s %s\r\n","Build" ,__DATE__,  __TIME__);
    xcmd_session_print_current("%-10s %s\r\n","Version", VERSION);
    return 0;
}
#endif

static const xcmd_cmd_t cmds[] = {
    {"clear", cmd_clear, "clear screen"},
    {"echo", cmd_echo, "print arguments; -n no line break, -e escapes"},
    {"help", cmd_help, "show this list; help <cmd> for details"},
#if XCMD_ENABLE_INTERACTIVE && XCMD_HISTORY_MAX_NUM > 0
    {"history", cmd_history, "show history; -c clear"},
#endif
    {"version", cmd_version, "show xcmd version"},
#if XCMD_ENABLE_LOGO
    {"logo", cmd_logo, "show logo"},
#endif
};

void default_cmds_init(void)
{
    xcmd_cmd_register(cmds, sizeof(cmds)/sizeof(xcmd_cmd_t));
}

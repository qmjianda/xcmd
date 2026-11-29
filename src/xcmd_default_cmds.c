/*
 * @Author: your name
 * @Date: 2021-09-15 00:11:50
 * @Description: Built-in commands: help / clear / logo
 */
#include "xcmd_default_confg.h"
#include "xcmd_default_cmds.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"
#include <stdlib.h>

static int cmd_clear(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    xcmd_session_print_current("\033c");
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

static const xcmd_cmd_t cmds[] = {
    {"clear", cmd_clear, "clear screen", NULL, NULL},
    {"help", cmd_help, "show this list; help <cmd> for details", NULL, NULL},
    {"logo", cmd_logo, "show logo", NULL, NULL},
};

void default_cmds_init(void)
{
    xcmd_cmd_register(cmds, sizeof(cmds)/sizeof(xcmd_cmd_t));
}

#include "xcmd_cmd.h"
#include "xcmd_session.h"
#include <string.h>

static const xcmd_cmd_t *g_cmds[XCMD_CMD_MAX_NUM];
static int g_cmd_count = 0;
static xcmd_complete_cb g_path_complete_cb = NULL;

void xcmd_register_path_complete(xcmd_complete_cb cb) {
    g_path_complete_cb = cb;
}

static int cmd_name_exists(const char *name) {
    int i;

    if (!name) return 1;
    for (i = 0; i < g_cmd_count; i++) {
        if (g_cmds[i]->name && strcmp(g_cmds[i]->name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

int xcmd_cmd_register(const xcmd_cmd_t *cmds, int count) {
    int i;
    int j;

    if (!cmds || count <= 0) return -1;
    if (g_cmd_count + count > XCMD_CMD_MAX_NUM) return -1;

    /* Validate first: never partially register a table. */
    for (i = 0; i < count; i++) {
        if (!cmds[i].name || !cmds[i].func) return -1;
        if (cmd_name_exists(cmds[i].name)) return -1;
        for (j = 0; j < i; j++) {
            if (strcmp(cmds[j].name, cmds[i].name) == 0) return -1;
        }
    }

    for (i = 0; i < count; i++) {
        g_cmds[g_cmd_count++] = &cmds[i];
    }
    return 0;
}

const xcmd_cmd_t* xcmd_cmd_find(const char *name) {
    int i;

    if (!name) return NULL;
    for (i = 0; i < g_cmd_count; i++) {
        if (g_cmds[i]->name && strcmp(g_cmds[i]->name, name) == 0) {
            return g_cmds[i];
        }
    }
    return NULL;
}

const xcmd_cmd_t* xcmd_cmd_first(void) {
    return g_cmd_count > 0 ? g_cmds[0] : NULL;
}

const xcmd_cmd_t* xcmd_cmd_next(const xcmd_cmd_t *cmd) {
    int i;

    if (!cmd) return NULL;
    for (i = 0; i < g_cmd_count; i++) {
        if (g_cmds[i] == cmd) {
            return (i + 1 < g_cmd_count) ? g_cmds[i + 1] : NULL;
        }
    }
    return NULL;
}

int xcmd_cmd_count(void) {
    return g_cmd_count;
}

const xcmd_cmd_t* xcmd_cmdlist_get(void) {
    return xcmd_cmd_first();
}

int xcmd_cmd_unregister(const char *name) {
    int i;

    if (!name) return -1;
    for (i = 0; i < g_cmd_count; i++) {
        if (g_cmds[i]->name && strcmp(g_cmds[i]->name, name) == 0) {
            for (int j = i; j < g_cmd_count - 1; j++) {
                g_cmds[j] = g_cmds[j + 1];
            }
            g_cmd_count--;
            g_cmds[g_cmd_count] = NULL;
            return 0;
        }
    }
    return -1;
}

int xcmd_unregister_cmd(const char *cmd) {
    return xcmd_cmd_unregister(cmd);
}

const char* xcmd_cmd_get_name(const xcmd_cmd_t *cmd) {
    return cmd ? cmd->name : NULL;
}

int xcmd_complete_default(const char *word, char *matches[], int max) {
    int count = 0;
    int i;
    size_t word_len;

    if (!word || !matches || max <= 0) return 0;

    word_len = strlen(word);
    for (i = 0; i < g_cmd_count && count < max; i++) {
        if (!g_cmds[i]->name) continue;
        if (word_len == 0 || strncmp(g_cmds[i]->name, word, word_len) == 0) {
            matches[count++] = (char*)g_cmds[i]->name;
        }
    }
    return count;
}

xcmd_complete_cb xcmd_get_path_complete(void) {
    return g_path_complete_cb;
}

int xcmd_subcmd_dispatch(int argc, char *argv[],
                         const xcmd_subcmd_t *cmds, int count)
{
    if (!argv || !cmds || count <= 0) return -1;

    if (argc < 2) {
        xcmd_session_print_current("Usage: %s <subcommand>\r\n",
                                   argv[0] ? argv[0] : "cmd");
        for (int i = 0; i < count; i++) {
            if (cmds[i].name) {
                xcmd_session_print_current("  %-12s %s\r\n",
                                           cmds[i].name,
                                           cmds[i].help ? cmds[i].help : "");
            }
        }
        return -1;
    }

    for (int i = 0; i < count; i++) {
        if (cmds[i].name && strcmp(cmds[i].name, argv[1]) == 0) {
            if (!cmds[i].func) return -1;
            return cmds[i].func(argc - 1, argv + 1);
        }
    }

    xcmd_session_print_current("Unknown subcommand: %s\r\n", argv[1]);
    return -1;
}

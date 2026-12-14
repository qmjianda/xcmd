#ifndef XCMD_CMD_H
#define XCMD_CMD_H

#include "xcmd_default_confg.h"
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef XCMD_CMD_MAX_NUM
#define XCMD_CMD_MAX_NUM 32
#endif

#define XCMD_CMD_MAX_NAME_LEN    32
#define XCMD_COMPLETION_MAX      16

typedef struct xcmd_cmd xcmd_cmd_t;

typedef int (*xcmd_cmd_func_t)(int argc, char *argv[]);

struct xcmd_line_editor;
typedef int (*xcmd_complete_cb)(struct xcmd_line_editor *le,
                                 const char *text,
                                 int word_id,
                                 char *matches[],
                                 int max);

struct xcmd_cmd {
    const char *name;
    int (*func)(int argc, char *argv[]);
    const char *help;
};

int xcmd_cmd_register(const xcmd_cmd_t *cmds, int count);
const xcmd_cmd_t* xcmd_cmd_find(const char *name);
const xcmd_cmd_t* xcmd_cmd_first(void);
const xcmd_cmd_t* xcmd_cmd_next(const xcmd_cmd_t *cmd);
int xcmd_cmd_count(void);
const xcmd_cmd_t* xcmd_cmdlist_get(void);
int xcmd_cmd_unregister(const char *name);
const char* xcmd_cmd_get_name(const xcmd_cmd_t *cmd);

/* Minimal subcommand dispatch table (no dynamic allocation, no tree). */
typedef struct xcmd_subcmd {
    const char *name;
    int (*func)(int argc, char *argv[]);
    const char *help;
} xcmd_subcmd_t;

/**
 * Dispatch argv[1] to a xcmd_subcmd_t entry. The selected handler is called
 * with (argc - 1, argv + 1), so its argv[0] is the subcommand name.
 * Prints usage/null errors to the current session when no subcommand matches.
 */
int xcmd_subcmd_dispatch(int argc, char *argv[],
                         const xcmd_subcmd_t *cmds, int count);

int xcmd_unregister_cmd(const char *cmd);

int xcmd_complete_default(const char *partial, char *matches[], int max);
void xcmd_register_path_complete(xcmd_complete_cb cb);
xcmd_complete_cb xcmd_get_path_complete(void);

#define XCMD_CMD_FOR_EACH(cmd) \
    for ((cmd) = xcmd_cmd_first(); (cmd); (cmd) = xcmd_cmd_next(cmd))

#ifdef __cplusplus
}
#endif

#endif

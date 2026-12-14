#include "xcmd_vfs_complete.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_cmd.h"
#include <string.h>
#include "xcmd_printf.h"

#if XCMD_ENABLE_VFS_COMPLETE

static char g_vfs_complete_buf[XCMD_VFS_COMPLETE_MAX][XCMD_VFS_COMPLETE_BUF_LEN];

int xcmd_vfs_complete_path(xcmd_line_editor_t *le, const char *word, int word_id, char *matches[], int max) {
    xcmd_vfs_t *vfs;
    char dir_path[XCMD_VFS_PATH_MAX];
    char prefix[XCMD_VFS_PATH_MAX];
    const char *filename;
    const char *last_slash;
    size_t filename_len;
    int count = 0;
    xcmd_vfs_dir_t dir;
    xcmd_vfs_stat_t st;

    (void)le;
    (void)word_id;
    if (!word || !matches || max <= 0) return 0;

    vfs = xcmd_vfs_get_current();
    if (!vfs) return 0;

    last_slash = strrchr(word, '/');
    if (last_slash) {
        size_t dir_len = (size_t)(last_slash - word);
        if (dir_len == 0) {
            dir_path[0] = '/';
            dir_path[1] = '\0';
        } else {
            if (dir_len >= sizeof(dir_path)) return 0;
            memcpy(dir_path, word, dir_len);
            dir_path[dir_len] = '\0';
        }
        {
            int pn = xcmd_snprintf(prefix, sizeof(prefix), "%s%s", dir_path,
                              dir_path[strlen(dir_path) - 1] == '/' ? "" : "/");
            if (pn < 0 || (size_t)pn >= sizeof(prefix)) return 0;
        }
        filename = last_slash + 1;
    } else {
        const char *cwd = xcmd_vfs_getcwd(vfs);
        size_t cwd_len;

        if (!cwd || cwd[0] == '\0') cwd = "/";
        cwd_len = strlen(cwd);
        if (cwd_len >= sizeof(dir_path)) return 0;
        memcpy(dir_path, cwd, cwd_len + 1);
        {
            int pn = (strcmp(cwd, "/") == 0)
                         ? xcmd_snprintf(prefix, sizeof(prefix), "/")
                         : xcmd_snprintf(prefix, sizeof(prefix), "%s/", cwd);
            if (pn < 0 || (size_t)pn >= sizeof(prefix)) return 0;
        }
        filename = word;
    }

    filename_len = strlen(filename);
    if (xcmd_vfs_opendir(&dir, vfs, dir_path) != 0) return 0;

    while (count < max && count < XCMD_VFS_COMPLETE_MAX &&
           xcmd_vfs_readdir(&dir, &st) == 0) {
        char entry_path[XCMD_VFS_PATH_MAX];
        int n;
        int is_dir = (st.attr & XCMD_VFS_ATTR_DIRECTORY) != 0;

        if (!st.name[0] || strcmp(st.name, ".") == 0 ||
            strcmp(st.name, "..") == 0) {
            continue;
        }
        if (filename_len > 0 &&
            strncmp(st.name, filename, filename_len) != 0) {
            continue;
        }

        n = xcmd_snprintf(entry_path, sizeof(entry_path), "%s%s%s",
                     prefix, st.name, is_dir ? "/" : "");
        if (n <= 0 || (size_t)n >= sizeof(entry_path)) {
            continue;
        }
        if ((size_t)n >= sizeof(g_vfs_complete_buf[count])) {
            continue;
        }
        memcpy(g_vfs_complete_buf[count], entry_path, (size_t)n + 1);
        matches[count] = g_vfs_complete_buf[count];
        count++;
    }

    xcmd_vfs_closedir(&dir);
    return count;
}

void xcmd_vfs_complete_init(void) {
    xcmd_register_path_complete(xcmd_vfs_complete_path);
}

#else

int xcmd_vfs_complete_path(xcmd_line_editor_t *le, const char *word, int word_id,
                           char *matches[], int max) {
    (void)le;
    (void)word;
    (void)word_id;
    (void)matches;
    (void)max;
    return 0;
}

void xcmd_vfs_complete_init(void) {
}

#endif

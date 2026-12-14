#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_vfs_complete.h"
#include "xcmd_vfs_redirect.h"
#include "xcmd_cmd.h"
#include "xcmd_arg.h"
#include "xcmd_session.h"
#include "xcmd_define.h"
#include <string.h>

typedef struct {
    char name[XCMD_VFS_BACKEND_NAME_MAX];
    const xcmd_vfs_ops_t *ops;
    void *fs_data;
    uint8_t mount_flags;
    uint8_t used;
} vfs_backend_t;

typedef struct {
    xcmd_session_t *sess;
    xcmd_vfs_t *vfs;
} vfs_binding_t;

static xcmd_vfs_t g_vfs;
static int g_vfs_initialized = 0;
static int g_cmds_registered = 0;
static vfs_backend_t g_backends[XCMD_VFS_MAX_BACKENDS];
static vfs_binding_t g_bindings[XCMD_VFS_MAX_SESSIONS];

xcmd_vfs_t* xcmd_vfs_get_global(void) {
    return &g_vfs;
}

void xcmd_vfs_cmds_init(void) {
    if (!g_vfs_initialized) {
        xcmd_vfs_init(&g_vfs);
        g_vfs_initialized = 1;
    }
}

static vfs_binding_t *binding_find(xcmd_session_t *sess) {
    if (!sess) return NULL;
    for (int i = 0; i < XCMD_VFS_MAX_SESSIONS; i++) {
        if (g_bindings[i].sess == sess) {
            return &g_bindings[i];
        }
    }
    return NULL;
}

static xcmd_vfs_t *vfs_for_session(xcmd_session_t *sess) {
    vfs_binding_t *b = binding_find(sess);
    return b ? b->vfs : &g_vfs;
}

int xcmd_vfs_bind_session(xcmd_session_t *sess, xcmd_vfs_t *vfs) {
    vfs_binding_t *b;

    if (!sess) return -1;
    b = binding_find(sess);
    if (b) {
        if (vfs) {
            b->vfs = vfs;
        } else {
            b->sess = NULL;
            b->vfs = NULL;
        }
        return 0;
    }
    if (!vfs) {
        return 0;
    }
    for (int i = 0; i < XCMD_VFS_MAX_SESSIONS; i++) {
        if (!g_bindings[i].sess) {
            g_bindings[i].sess = sess;
            g_bindings[i].vfs = vfs;
            return 0;
        }
    }
    return -1;
}

xcmd_vfs_t* xcmd_vfs_get_current(void) {
    return vfs_for_session(xcmd_session_get_current());
}

static vfs_backend_t *backend_find(const char *name) {
    if (!name) return NULL;
    for (int i = 0; i < XCMD_VFS_MAX_BACKENDS; i++) {
        if (g_backends[i].used && strcmp(g_backends[i].name, name) == 0) {
            return &g_backends[i];
        }
    }
    return NULL;
}

static vfs_backend_t *backend_find_fs(const xcmd_vfs_ops_t *ops,
                                      void *fs_data) {
    for (int i = 0; i < XCMD_VFS_MAX_BACKENDS; i++) {
        if (g_backends[i].used && g_backends[i].ops == ops &&
            g_backends[i].fs_data == fs_data) {
            return &g_backends[i];
        }
    }
    return NULL;
}

int xcmd_vfs_backend_register(const char *name, const xcmd_vfs_ops_t *ops,
                              void *fs_data, uint8_t mount_flags) {
    if (!name || name[0] == '\0' || !ops) return -1;
    if (strlen(name) >= XCMD_VFS_BACKEND_NAME_MAX) return -1;
    if (backend_find(name) != NULL) return -1;

    for (int i = 0; i < XCMD_VFS_MAX_BACKENDS; i++) {
        if (!g_backends[i].used) {
            memset(&g_backends[i], 0, sizeof(g_backends[i]));
            strncpy(g_backends[i].name, name,
                    sizeof(g_backends[i].name) - 1);
            g_backends[i].ops = ops;
            g_backends[i].fs_data = fs_data;
            g_backends[i].mount_flags = mount_flags;
            g_backends[i].used = 1;
            return 0;
        }
    }
    return -1;
}

int xcmd_vfs_backend_unregister(const char *name) {
    vfs_backend_t *b = backend_find(name);

    if (!b) return -1;
    memset(b, 0, sizeof(*b));
    return 0;
}

#if XCMD_ENABLE_VFS_CMD_BASIC
static int vfs_opt_error(const xcmd_opt_status_t *st, const char *usage)
{
    if (st) {
        if (st->code == XCMD_OPT_ERR_UNKNOWN) {
            xcmd_session_print_current("Unknown option: %s\r\n",
                                       st->token ? st->token : "?");
        } else if (st->code == XCMD_OPT_ERR_MISSING) {
            xcmd_session_print_current("Missing value for -%c\r\n", st->opt);
        } else if (st->code == XCMD_OPT_ERR_VALUE) {
            xcmd_session_print_current("Invalid value for -%c: %s\r\n",
                                       st->opt,
                                       st->token ? st->token : "");
        }
    }
    xcmd_session_print_current("Usage: %s\r\n", usage);
    return -1;
}

static void cmd_puts(const char *str) {
    xcmd_session_t *sess = xcmd_session_get_current();
    if (sess && str) {
        xcmd_session_put_str(sess, str);
    }
}

static int cmd_ls(int argc, char* argv[]) {
    xcmd_vfs_t *vfs;
    const char *path = NULL;
    uint8_t show_all = 0;
    uint8_t long_fmt = 0;
    int pos = 1;
    xcmd_opt_status_t ost;
    const xcmd_opt_t opts[] = {
        {'a', XCMD_ARG_FLAG, &show_all},
        {'l', XCMD_ARG_FLAG, &long_fmt},
    };
    xcmd_vfs_dir_t dir;
    xcmd_vfs_stat_t st;

    if (argc < 1) return -1;

    if (xcmd_opt_parse(argc, argv, opts, 2, &pos, &ost) != XCMD_OPT_OK) {
        return vfs_opt_error(&ost, "ls [-a] [-l] [path]");
    }
    if (pos < argc - 1) {
        return vfs_opt_error(NULL, "ls [-a] [-l] [path]");
    }
    (void)long_fmt; /* Long format is already the default (size shown). */

    if (pos < argc) {
        path = argv[pos];
    }

    vfs = xcmd_vfs_get_current();
    if (!path) {
        path = xcmd_vfs_getcwd(vfs);
    }

    if (xcmd_vfs_opendir(&dir, vfs, path) != 0) {
        xcmd_session_print_current("Cannot open directory: %s\r\n", path);
        return -1;
    }

    {
        xcmd_session_t *sess = xcmd_session_get_current();
        int ansi = sess && sess->term.ops == xcmd_term_get_ansi_ops();

        while (xcmd_vfs_readdir(&dir, &st) == 0) {
            int name_len = (int)strlen(st.name);
            if (!show_all &&
                (strcmp(st.name, ".") == 0 || strcmp(st.name, "..") == 0)) {
                continue;
            }
            if ((st.attr & XCMD_VFS_ATTR_DIRECTORY) && ansi) {
                cmd_puts("\x1B[34m");
                cmd_puts(st.name);
                cmd_puts("\x1B[0m");
            } else {
                cmd_puts(st.name);
            }
            if (name_len < 20) {
                xcmd_session_print_current("%*s", 20 - name_len, "");
            }
            xcmd_session_print_current("  %lu\r\n", (unsigned long)st.size);
        }
    }

    xcmd_vfs_closedir(&dir);
    return 0;
}

static int cmd_cd(int argc, char* argv[]) {
    if (argc < 2) {
        cmd_puts(xcmd_vfs_getcwd(xcmd_vfs_get_current()));
        cmd_puts("\r\n");
        return 0;
    }

    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    if (xcmd_vfs_chdir(vfs, argv[1]) != 0) {
        xcmd_session_print_current("Cannot change directory: %s\r\n", argv[1]);
        return -1;
    }

    cmd_puts(xcmd_vfs_getcwd(vfs));
    cmd_puts("\r\n");
    return 0;
}

static int cmd_pwd(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    cmd_puts(xcmd_vfs_getcwd(xcmd_vfs_get_current()));
    cmd_puts("\r\n");
    return 0;
}

#endif /* XCMD_ENABLE_VFS_CMD_BASIC */

#if XCMD_ENABLE_VFS_CMD_MODIFY
static int cmd_mkdir(int argc, char* argv[]) {
    if (argc < 2) {
        xcmd_session_print_current("Usage: mkdir <path>\r\n");
        return -1;
    }

    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    if (xcmd_vfs_mkdir(vfs, argv[1]) != 0) {
        xcmd_session_print_current("Cannot create directory: %s\r\n", argv[1]);
        return -1;
    }
    return 0;
}

static int cmd_rm(int argc, char* argv[]) {
    uint8_t recursive = 0;
    int pos = 1;
    xcmd_opt_status_t ost;
    const xcmd_opt_t opts[] = {
        {'r', XCMD_ARG_FLAG, &recursive},
    };
    const char *target;
    xcmd_vfs_t *vfs;

    if (argc < 2) {
        return vfs_opt_error(NULL, "rm [-r] <path>");
    }
    if (xcmd_opt_parse(argc, argv, opts, 1, &pos, &ost) != XCMD_OPT_OK) {
        return vfs_opt_error(&ost, "rm [-r] <path>");
    }
    if (pos != argc - 1) {
        return vfs_opt_error(NULL, "rm [-r] <path>");
    }

    target = argv[pos];
    vfs = xcmd_vfs_get_current();
    if ((recursive ? xcmd_vfs_rm_r(vfs, target) : xcmd_vfs_rm(vfs, target)) != 0) {
        xcmd_session_print_current("Cannot remove: %s\r\n", target);
        return -1;
    }
    return 0;
}

#endif /* XCMD_ENABLE_VFS_CMD_MODIFY */

#if XCMD_ENABLE_VFS_CMD_BASIC
static int cmd_cat(int argc, char* argv[]) {
    xcmd_vfs_t *vfs;
    xcmd_vfs_file_t *file;
    xcmd_session_t *sess;
    xcmd_io_t *out;
    char buf[128];
    int len;

    if (argc < 2) {
        xcmd_session_print_current("Usage: cat <file>\r\n");
        return -1;
    }

    vfs = xcmd_vfs_get_current();
    file = xcmd_vfs_open(vfs, argv[1], XCMD_VFS_MODE_READ);
    if (!file) {
        xcmd_session_print_current("Cannot open file: %s\r\n", argv[1]);
        return -1;
    }

    sess = xcmd_session_get_current();
    out = sess ? xcmd_session_get_stdout(sess) : NULL;

    while ((len = xcmd_vfs_read(file, buf, sizeof(buf))) > 0) {
        if (out && xcmd_io_write(out, buf, (size_t)len) < 0) {
            xcmd_session_print_current("Write error\r\n");
            xcmd_vfs_close(file);
            return -1;
        }
    }

    if (len < 0) {
        xcmd_session_print_current("Read error: %s\r\n", argv[1]);
        xcmd_vfs_close(file);
        return -1;
    }

    xcmd_vfs_close(file);
    return 0;
}

#endif /* XCMD_ENABLE_VFS_CMD_BASIC */

#if XCMD_ENABLE_VFS_CMD_COPY
/* Copy a regular file. Returns 0 on success, -2 when src and dst resolve to
 * the same path, -1 on any other error. */
static int copy_file(xcmd_vfs_t *vfs, const char *src_path,
                     const char *dst_path) {
    xcmd_vfs_file_t *src;
    xcmd_vfs_file_t *existing;
    xcmd_vfs_file_t *dst;
    char buf[128];
    int len;
    int result = 0;

    src = xcmd_vfs_open(vfs, src_path, XCMD_VFS_MODE_READ);
    if (!src) {
        return -1;
    }

    existing = xcmd_vfs_open(vfs, dst_path, XCMD_VFS_MODE_READ);
    if (existing) {
        int same = (strcmp(existing->path, src->path) == 0);
        xcmd_vfs_close(existing);
        if (same) {
            xcmd_vfs_close(src);
            return -2;
        }
    }

    dst = xcmd_vfs_open(vfs, dst_path,
                        XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                        XCMD_VFS_MODE_TRUNCATE);
    if (!dst) {
        xcmd_vfs_close(src);
        return -1;
    }

    for (;;) {
        int written = 0;

        len = xcmd_vfs_read(src, buf, sizeof(buf));
        if (len < 0) {
            result = -1;
            break;
        }
        if (len == 0) {
            break;
        }
        while (written < len) {
            int w = xcmd_vfs_write(dst, buf + written,
                                   (uint32_t)(len - written));
            if (w <= 0) {
                result = -1;
                break;
            }
            written += w;
        }
        if (result != 0) {
            break;
        }
    }

    xcmd_vfs_close(src);
    xcmd_vfs_close(dst);

    if (result != 0) {
        (void)xcmd_vfs_rm(vfs, dst_path);
    }
    return result;
}

static int cmd_cp(int argc, char* argv[]) {
    xcmd_vfs_t *vfs;
    int ret;

    if (argc < 3) {
        xcmd_session_print_current("Usage: cp <src> <dst>\r\n");
        return -1;
    }

    vfs = xcmd_vfs_get_current();
    ret = copy_file(vfs, argv[1], argv[2]);
    if (ret == -2) {
        xcmd_session_print_current("Cannot copy file to itself: %s\r\n",
                                   argv[1]);
        return -1;
    }
    if (ret != 0) {
        xcmd_session_print_current("Copy failed: %s -> %s\r\n",
                                   argv[1], argv[2]);
        return -1;
    }
    return 0;
}

static int cmd_mv(int argc, char* argv[]) {
    xcmd_vfs_t *vfs;

    if (argc < 3) {
        xcmd_session_print_current("Usage: mv <src> <dst>\r\n");
        return -1;
    }

    vfs = xcmd_vfs_get_current();

    if (xcmd_vfs_rename(vfs, argv[1], argv[2]) == 0) {
        return 0;
    }

    /* Cross-mount fallback: copy then remove the source. */
    if (copy_file(vfs, argv[1], argv[2]) == 0 &&
        xcmd_vfs_rm(vfs, argv[1]) == 0) {
        return 0;
    }

    xcmd_session_print_current("Cannot rename: %s -> %s\r\n", argv[1], argv[2]);
    return -1;
}

#endif /* XCMD_ENABLE_VFS_CMD_COPY */

#if XCMD_ENABLE_VFS_CMD_BASIC
static int cmd_mount(int argc, char* argv[]) {
    xcmd_vfs_t *vfs = xcmd_vfs_get_current();

    if (argc == 1) {
        int shown = 0;
        for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
            xcmd_vfs_mount_t *m = &vfs->mounts[i];
            vfs_backend_t *b;
            if (!m->mounted) continue;
            b = backend_find_fs(m->ops, m->fs_data);
            cmd_puts(m->mount_point);
            xcmd_session_print_current("  %s  %s\r\n",
                                       b ? b->name : "-",
                                       (m->flags & XCMD_MOUNT_FLAG_RDONLY)
                                           ? "ro" : "rw");
            shown = 1;
        }
        if (!shown) {
            xcmd_session_print_current("No filesystems mounted\r\n");
        }
        return 0;
    }

    if (argc < 3) {
        xcmd_session_print_current(
            "Usage: mount | mount <backend> <mount_point> [ro]\r\n");
        return -1;
    }

    {
        const char *name = argv[1];
        const char *mount_point = argv[2];
        vfs_backend_t *b = backend_find(name);
        uint8_t flags;

        if (!b) {
            xcmd_session_print_current("Unknown backend: %s\r\n", name);
            return -1;
        }
        flags = b->mount_flags;
        if (argc > 3 && strcmp(argv[3], "ro") == 0) {
            flags |= XCMD_MOUNT_FLAG_RDONLY;
        }
        if (xcmd_vfs_mount(vfs, mount_point, b->ops, b->fs_data, flags) != 0) {
            xcmd_session_print_current("Cannot mount %s at %s\r\n",
                                       name, mount_point);
            return -1;
        }
    }
    return 0;
}

static int cmd_umount(int argc, char* argv[]) {
    xcmd_vfs_t *vfs = xcmd_vfs_get_current();

    if (argc < 2) {
        xcmd_session_print_current("Usage: umount <mount_point>\r\n");
        return -1;
    }
    if (xcmd_vfs_umount(vfs, argv[1], 0) != 0) {
        xcmd_session_print_current("Cannot unmount: %s\r\n", argv[1]);
        return -1;
    }
    return 0;
}

static int cmd_stat(int argc, char* argv[]) {
    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    xcmd_vfs_stat_t st;

    if (argc < 2) {
        xcmd_session_print_current("Usage: stat <path>\r\n");
        return -1;
    }
    if (xcmd_vfs_stat(vfs, argv[1], &st) != 0) {
        xcmd_session_print_current("Cannot stat: %s\r\n", argv[1]);
        return -1;
    }

    cmd_puts("name: ");
    cmd_puts(st.name);
    cmd_puts("\r\n");
    xcmd_session_print_current("type: %s\r\nsize: %lu\r\n",
                               (st.attr & XCMD_VFS_ATTR_DIRECTORY)
                                   ? "dir" : "file",
                               (unsigned long)st.size);
    cmd_puts("attr:");
    if (st.attr & XCMD_VFS_ATTR_READONLY) cmd_puts(" ro");
    if (st.attr & XCMD_VFS_ATTR_HIDDEN) cmd_puts(" hidden");
    if (st.attr & XCMD_VFS_ATTR_SYSTEM) cmd_puts(" system");
    cmd_puts("\r\n");
    return 0;
}

static int cmd_df(int argc, char* argv[]) {
    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    int shown = 0;

    (void)argc;
    (void)argv;

    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        xcmd_vfs_mount_t *m = &vfs->mounts[i];
        uint32_t free_bytes;
        if (!m->mounted) continue;
        free_bytes = xcmd_vfs_getfree(vfs, m->mount_point);
        cmd_puts(m->mount_point);
        xcmd_session_print_current("  %lu bytes free\r\n",
                                   (unsigned long)free_bytes);
        shown = 1;
    }
    if (!shown) {
        xcmd_session_print_current("No filesystems mounted\r\n");
    }
    return 0;
}

#endif /* XCMD_ENABLE_VFS_CMD_BASIC */

#if XCMD_ENABLE_VFS_CMD_MODIFY
static int cmd_touch(int argc, char* argv[]) {
    if (argc < 2) {
        xcmd_session_print_current("Usage: touch <file>\r\n");
        return -1;
    }

    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    xcmd_vfs_file_t *file = xcmd_vfs_open(vfs, argv[1], XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE);

    if (!file) {
        xcmd_session_print_current("Cannot create file: %s\r\n", argv[1]);
        return -1;
    }

    xcmd_vfs_close(file);
    return 0;
}

#endif /* XCMD_ENABLE_VFS_CMD_MODIFY */

static const xcmd_cmd_t vfs_cmds[] = {
#if XCMD_ENABLE_VFS_CMD_BASIC
    {"ls", cmd_ls, "list directory contents; -a/-l"},
    {"cd", cmd_cd, "change directory"},
    {"pwd", cmd_pwd, "print working directory"},
    {"cat", cmd_cat, "display file contents"},
    {"df", cmd_df, "show disk free space"},
    {"mount", cmd_mount, "list or mount a registered backend"},
    {"umount", cmd_umount, "unmount a filesystem"},
    {"stat", cmd_stat, "show file status"},
#endif
#if XCMD_ENABLE_VFS_CMD_MODIFY
    {"mkdir", cmd_mkdir, "make directory"},
    {"rm", cmd_rm, "remove file or directory"},
    {"touch", cmd_touch, "create empty file"},
#endif
#if XCMD_ENABLE_VFS_CMD_COPY
    {"cp", cmd_cp, "copy file"},
    {"mv", cmd_mv, "move/rename file"},
#endif
};

int xcmd_vfs_register_cmds(xcmd_session_t *sess) {
    xcmd_vfs_cmds_init();
#if XCMD_ENABLE_VFS_COMPLETE
    xcmd_register_path_complete(xcmd_vfs_complete_path);
#endif
    if (!g_cmds_registered) {
        if (xcmd_cmd_register(vfs_cmds,
                              sizeof(vfs_cmds) / sizeof(xcmd_cmd_t)) != 0) {
            return -1;
        }
        g_cmds_registered = 1;
    }

    if (sess) {
        if (!binding_find(sess)) {
            if (xcmd_vfs_bind_session(sess, &g_vfs) != 0) {
                return -1;
            }
        }
        vfs_redirect_init(sess, vfs_for_session(sess));
    }
    return 0;
}

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"

typedef struct {
    int mount_calls;
    int unmount_calls;
    int stat_ret;
    uint16_t stat_attr;
    uint32_t stat_size;
    const char *stat_name;
    uint32_t free_bytes;
    int dir_index;
} cmd_fs_t;

static const char *g_long_name =
    "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";

static void *cmd_alloc_dir(void *fs_data)
{
    cmd_fs_t *fs = (cmd_fs_t *)fs_data;
    return &fs->dir_index;
}

static void cmd_free_dir(void *fs_data, void *handle)
{
    (void)fs_data;
    (void)handle;
}

static int cmd_opendir(xcmd_vfs_dir_t *dir, const char *path)
{
    cmd_fs_t *fs = (cmd_fs_t *)dir->fs_data;
    (void)path;
    fs->dir_index = 0;
    return 0;
}

static int cmd_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st)
{
    cmd_fs_t *fs = (cmd_fs_t *)dir->fs_data;
    const char *names[] = {".", "..", "visible"};
    int idx = fs->dir_index++;

    memset(st, 0, sizeof(*st));
    if (idx < 3) {
        strncpy(st->name, names[idx], sizeof(st->name) - 1);
        st->size = (uint32_t)strlen(names[idx]);
        return 0;
    }
    if (idx == 3) {
        strncpy(st->name, g_long_name, sizeof(st->name) - 1);
        st->size = 1;
        return 0;
    }
    return -1;
}

static int cmd_closedir(xcmd_vfs_dir_t *dir)
{
    (void)dir;
    return 0;
}

static int cmd_mount_fn(void *fs_data)
{
    cmd_fs_t *fs = (cmd_fs_t *)fs_data;
    fs->mount_calls++;
    return 0;
}

static int cmd_unmount_fn(void *fs_data)
{
    cmd_fs_t *fs = (cmd_fs_t *)fs_data;
    fs->unmount_calls++;
    return 0;
}

static int cmd_stat_fn(void *fs_data, const char *path, xcmd_vfs_stat_t *st)
{
    cmd_fs_t *fs = (cmd_fs_t *)fs_data;
    (void)path;
    if (fs->stat_ret != 0) return -1;
    strncpy(st->name, fs->stat_name ? fs->stat_name : "item",
            sizeof(st->name) - 1);
    st->size = fs->stat_size;
    st->attr = fs->stat_attr;
    return 0;
}

static uint32_t cmd_getfree_fn(void *fs_data)
{
    cmd_fs_t *fs = (cmd_fs_t *)fs_data;
    return fs->free_bytes;
}

static const xcmd_vfs_ops_t cmd_ops = {
    .mount = cmd_mount_fn,
    .unmount = cmd_unmount_fn,
    .alloc_dir_handle = cmd_alloc_dir,
    .free_dir_handle = cmd_free_dir,
    .stat = cmd_stat_fn,
    .opendir = cmd_opendir,
    .readdir = cmd_readdir,
    .closedir = cmd_closedir,
    .getfree = cmd_getfree_fn,
};

typedef struct {
    xcmd_io_t io;
    char buf[2048];
    size_t len;
} cap_t;

static int cap_write(xcmd_io_t *io, const void *buf, size_t len)
{
    cap_t *c = (cap_t *)io->user_data;
    if (c->len + len < sizeof(c->buf)) {
        memcpy(c->buf + c->len, buf, len);
        c->len += len;
        c->buf[c->len] = '\0';
    }
    return (int)len;
}

static int cap_read(xcmd_io_t *io, void *buf, size_t len)
{
    (void)io;
    (void)buf;
    (void)len;
    return 0;
}

static int cap_readable(xcmd_io_t *io)
{
    (void)io;
    return 0;
}

static void cap_init(cap_t *c)
{
    memset(c, 0, sizeof(*c));
    c->io.read = cap_read;
    c->io.write = cap_write;
    c->io.readable = cap_readable;
    c->io.user_data = c;
}

static void cap_reset(cap_t *c)
{
    c->len = 0;
    c->buf[0] = '\0';
}

static void fs_init(cmd_fs_t *fs, uint32_t free_bytes)
{
    memset(fs, 0, sizeof(*fs));
    fs->stat_attr = XCMD_VFS_ATTR_DIRECTORY;
    fs->stat_name = "item";
    fs->free_bytes = free_bytes;
}

static int run(cap_t *c, xcmd_session_t *sess, const char *cmd)
{
    cap_reset(c);
    return xcmd_session_exec(sess, cmd);
}

static xcmd_vfs_mount_t *find_mnt(xcmd_vfs_t *vfs, const char *mp)
{
    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        if (vfs->mounts[i].mounted &&
            strcmp(vfs->mounts[i].mount_point, mp) == 0) {
            return &vfs->mounts[i];
        }
    }
    return NULL;
}

int main(void)
{
    xcmd_vfs_t vfs1;
    xcmd_vfs_t vfs2;
    xcmd_session_t s1;
    xcmd_session_t s2;
    cmd_fs_t root;
    cmd_fs_t root2;
    cmd_fs_t ro;
    cap_t c1;
    cap_t c2;

    fs_init(&root, 4096);
    fs_init(&root2, 8192);
    fs_init(&ro, 2048);
    cap_init(&c1);
    cap_init(&c2);
    xcmd_vfs_init(&vfs1);
    xcmd_vfs_init(&vfs2);

    assert(xcmd_vfs_backend_register(NULL, &cmd_ops, &root, 0) == -1);
    assert(xcmd_vfs_backend_register("mock", NULL, &root, 0) == -1);
    assert(xcmd_vfs_backend_register("mock", &cmd_ops, &root, 0) == 0);
    assert(xcmd_vfs_backend_register("mock", &cmd_ops, &root, 0) == -1);
    assert(xcmd_vfs_backend_register("mock2", &cmd_ops, &root2, 0) == 0);
    assert(xcmd_vfs_backend_register("ro", &cmd_ops, &ro,
                                     XCMD_MOUNT_FLAG_RDONLY) == 0);
    assert(xcmd_vfs_backend_unregister("nope") == -1);

    assert(xcmd_session_init_full(&s1, &c1.io, &c1.io,
                                  xcmd_term_get_dumb_ops()) == 0);
    assert(xcmd_session_init_full(&s2, &c2.io, &c2.io,
                                  xcmd_term_get_dumb_ops()) == 0);

    /* Bind s1 to a private VFS before registering commands. */
    assert(xcmd_vfs_bind_session(&s1, &vfs1) == 0);
    assert(xcmd_vfs_register_cmds(&s1) == 0);
    assert(xcmd_vfs_register_cmds(&s1) == 0);
    assert(xcmd_vfs_get_current() == xcmd_vfs_get_global());

    assert(run(&c1, &s1, "mount ") == 0);
    assert(strstr(c1.buf, "No filesystems mounted") != NULL);
    assert(run(&c1, &s1, "mount nosuch /x") == -1);
    assert(strstr(c1.buf, "Unknown backend") != NULL);
    assert(run(&c1, &s1, "mount mock /") == 0);
    assert(vfs1.mount_count == 1);
    assert(vfs1.mounts[0].mounted);

    assert(run(&c1, &s1, "mount mock /mnt") == 0);
    assert(vfs1.mount_count == 2);
    assert(find_mnt(&vfs1, "/mnt") != NULL);

    assert(run(&c1, &s1, "mount ro /ro") == 0);
    assert(vfs1.mount_count == 3);
    {
        xcmd_vfs_mount_t *m = find_mnt(&vfs1, "/ro");
        assert(m != NULL);
        assert((m->flags & XCMD_MOUNT_FLAG_RDONLY) != 0);
    }
    assert(run(&c1, &s1, "touch /ro/x") == -1);
    assert(strstr(c1.buf, "Cannot create file") != NULL);

    assert(run(&c1, &s1, "mount") == 0);
    assert(strstr(c1.buf, "mock") != NULL);
    assert(strstr(c1.buf, "ro") != NULL);
    assert(strstr(c1.buf, "/mnt") != NULL);

    assert(run(&c1, &s1, "ls /") == 0);
    assert(c1.buf[0] == 'v');
    assert(strstr(c1.buf, "visible") != NULL);
    assert(strstr(c1.buf, g_long_name) != NULL);
    assert(strstr(c1.buf, ".") == NULL);
    assert(run(&c1, &s1, "ls -a /") == 0);
    assert(c1.buf[0] == '.');
    assert(strstr(c1.buf, "..") != NULL);
    assert(run(&c1, &s1, "ls -al /") == 0);
    assert(c1.buf[0] == '.');
    assert(run(&c1, &s1, "ls -z /") == -1);
    assert(strstr(c1.buf, "Usage: ls") != NULL);

    assert(run(&c1, &s1, "df") == 0);
    assert(strstr(c1.buf, "4096 bytes free") != NULL);
    assert(strstr(c1.buf, "2048 bytes free") != NULL);
    assert(strstr(c1.buf, "8192 bytes free") == NULL);

    assert(run(&c1, &s1, "stat /") == 0);
    assert(strstr(c1.buf, "name: item") != NULL);
    assert(strstr(c1.buf, "type: dir") != NULL);

    root.stat_ret = -1;
    assert(run(&c1, &s1, "stat /bad") == -1);
    assert(strstr(c1.buf, "Cannot stat") != NULL);
    root.stat_ret = 0;

    assert(run(&c1, &s1, "umount /mnt") == 0);
    assert(vfs1.mount_count == 2);
    assert(find_mnt(&vfs1, "/mnt") == NULL);
    assert(run(&c1, &s1, "umount /nope") == -1);
    assert(strstr(c1.buf, "Cannot unmount") != NULL);

    /* Second session with its own VFS and cwd. */
    assert(xcmd_vfs_bind_session(&s2, &vfs2) == 0);
    assert(xcmd_vfs_register_cmds(&s2) == 0);
    assert(run(&c2, &s2, "mount mock2 /") == 0);
    assert(vfs2.mount_count == 1);
    assert(vfs1.mount_count == 2);

    assert(run(&c1, &s1, "cd /ro") == 0);
    assert(strcmp(xcmd_vfs_getcwd(&vfs1), "/ro") == 0);
    assert(run(&c2, &s2, "pwd") == 0);
    assert(strstr(c2.buf, "/\r\n") != NULL);
    assert(strstr(c2.buf, "/ro") == NULL);
    assert(run(&c1, &s1, "pwd") == 0);
    assert(strstr(c1.buf, "/ro") != NULL);

    root2.stat_name = "file.txt";
    root2.stat_attr = 0;
    root2.stat_size = 42;
    assert(run(&c2, &s2, "stat /file.txt") == 0);
    assert(strstr(c2.buf, "name: file.txt") != NULL);
    assert(strstr(c2.buf, "type: file") != NULL);
    assert(strstr(c2.buf, "size: 42") != NULL);

    assert(run(&c2, &s2, "df") == 0);
    assert(strstr(c2.buf, "8192 bytes free") != NULL);

    assert(run(&c2, &s2, "umount /") == 0);
    assert(vfs2.mount_count == 0);
    assert(run(&c2, &s2, "mount") == 0);
    assert(strstr(c2.buf, "No filesystems mounted") != NULL);

    assert(xcmd_vfs_backend_unregister("mock2") == 0);
    assert(xcmd_vfs_backend_unregister("mock") == 0);

    printf("VFS command tests passed\n");
    return 0;
}

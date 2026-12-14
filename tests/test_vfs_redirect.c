#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"
#include "xcmd_vfs_io.h"
#include "xcmd_vfs_redirect.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"

typedef struct {
    int open_calls;
    int close_calls;
    int sync_calls;
    int fail_open;
    int stat_ret;
    int handle_used;
    int handle_token;
    char last_path[XCMD_VFS_PATH_MAX];
    uint8_t last_mode;
    char data[1024];
    size_t data_len;
} redir_fs_t;

static void *redir_alloc_handle(void *fs_data)
{
    redir_fs_t *fs = (redir_fs_t *)fs_data;
    if (fs->handle_used) return NULL;
    fs->handle_used = 1;
    return &fs->handle_token;
}

static void redir_free_handle(void *fs_data, void *handle)
{
    redir_fs_t *fs = (redir_fs_t *)fs_data;
    if (handle == &fs->handle_token) {
        fs->handle_used = 0;
    }
}

static int redir_mount(void *fs_data)
{
    (void)fs_data;
    return 0;
}

static int redir_unmount(void *fs_data)
{
    (void)fs_data;
    return 0;
}

static int redir_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode)
{
    redir_fs_t *fs = (redir_fs_t *)file->fs_data;
    fs->open_calls++;
    if (fs->fail_open) return -1;
    strncpy(fs->last_path, path, sizeof(fs->last_path) - 1);
    fs->last_path[sizeof(fs->last_path) - 1] = '\0';
    fs->last_mode = mode;
    return 0;
}

static int redir_close(xcmd_vfs_file_t *file)
{
    redir_fs_t *fs = (redir_fs_t *)file->fs_data;
    fs->close_calls++;
    return 0;
}

static int redir_read(xcmd_vfs_file_t *file, void *buf, uint32_t len)
{
    (void)file;
    (void)buf;
    (void)len;
    return 0;
}

static int redir_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len)
{
    redir_fs_t *fs = (redir_fs_t *)file->fs_data;
    if (fs->data_len + len >= sizeof(fs->data)) {
        return -1;
    }
    memcpy(fs->data + fs->data_len, buf, len);
    fs->data_len += len;
    fs->data[fs->data_len] = '\0';
    return (int)len;
}

static int redir_sync(xcmd_vfs_file_t *file)
{
    redir_fs_t *fs = (redir_fs_t *)file->fs_data;
    fs->sync_calls++;
    return 0;
}

static int redir_stat(void *fs_data, const char *path, xcmd_vfs_stat_t *st)
{
    redir_fs_t *fs = (redir_fs_t *)fs_data;
    (void)path;
    if (fs->stat_ret != 0) return -1;
    strncpy(st->name, "d", sizeof(st->name) - 1);
    st->attr = XCMD_VFS_ATTR_DIRECTORY;
    return 0;
}

static const xcmd_vfs_ops_t redir_ops = {
    .mount = redir_mount,
    .unmount = redir_unmount,
    .alloc_handle = redir_alloc_handle,
    .free_handle = redir_free_handle,
    .open = redir_open,
    .close = redir_close,
    .read = redir_read,
    .write = redir_write,
    .stat = redir_stat,
    .sync = redir_sync,
};

static char g_console[1024];
static size_t g_console_len;

static int cap_write(xcmd_io_t *io, const void *buf, size_t len)
{
    (void)io;
    if (g_console_len + len < sizeof(g_console)) {
        memcpy(g_console + g_console_len, buf, len);
        g_console_len += len;
        g_console[g_console_len] = '\0';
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

static xcmd_io_t cap_io = {
    .read = cap_read,
    .write = cap_write,
    .readable = cap_readable,
};

static int emit_called;
static int inner_called;

static int cmd_emit(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    emit_called++;
    xcmd_session_print_current("hello\n");
    return 0;
}

static int cmd_inner(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    inner_called++;
    xcmd_session_print_current("inner\n");
    return 0;
}

static int outer_ret;
static int cmd_outer(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    outer_ret = xcmd_session_exec(xcmd_session_get_current(),
                                  "inner > /inner.txt");
    xcmd_session_print_current("outer\n");
    return 0;
}

static const xcmd_cmd_t test_cmds[] = {
    {"emit", cmd_emit, "emit test text"},
    {"inner", cmd_inner, "nested target"},
    {"outer", cmd_outer, "nested redirect test"},
};

static void reset_output(redir_fs_t *fs)
{
    g_console_len = 0;
    g_console[0] = '\0';
    fs->data_len = 0;
    fs->data[0] = '\0';
    fs->last_path[0] = '\0';
    fs->last_mode = 0;
    fs->open_calls = 0;
}

int main(void)
{
    xcmd_vfs_t vfs;
    xcmd_session_t sess;
    redir_fs_t fs;
    xcmd_io_t io;
    int ret;

    memset(&fs, 0, sizeof(fs));

    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_mount(&vfs, "/", &redir_ops, &fs, 0) == 0);

    assert(xcmd_session_init_full(&sess, &cap_io, &cap_io,
                                  xcmd_term_get_dumb_ops()) == 0);
    assert(xcmd_cmd_register(test_cmds,
                             sizeof(test_cmds) / sizeof(test_cmds[0])) == 0);
    vfs_redirect_init(&sess, &vfs);

    /* ">" truncates and redirects command output. */
    reset_output(&fs);
    emit_called = 0;
    ret = xcmd_session_exec(&sess, "emit > /out.txt");
    assert(ret == 0);
    assert(emit_called == 1);
    assert(strcmp(fs.last_path, "/out.txt") == 0);
    assert(fs.last_mode == (XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                            XCMD_VFS_MODE_TRUNCATE));
    assert(strstr(fs.data, "hello\n") != NULL);
    assert(strstr(g_console, "hello") == NULL);
    assert(fs.handle_used == 0);
    assert(sess.saved_stdout == NULL);

    /* echo -n writes exactly its argument when redirected. */
    reset_output(&fs);
    ret = xcmd_session_exec(&sess, "echo -n 1 > /out.txt");
    assert(ret == 0);
    assert(strcmp(fs.data, "1") == 0);
    assert(fs.handle_used == 0);

    reset_output(&fs);
    ret = xcmd_session_exec(&sess, "echo hello > /out.txt");
    assert(ret == 0);
    assert(strcmp(fs.data, "hello\r\n") == 0);
    assert(fs.handle_used == 0);

    /* ">>" appends. */
    reset_output(&fs);
    emit_called = 0;
    ret = xcmd_session_exec(&sess, "emit >> /out.txt");
    assert(ret == 0);
    assert(emit_called == 1);
    assert(strcmp(fs.last_path, "/out.txt") == 0);
    assert(fs.last_mode == (XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                            XCMD_VFS_MODE_APPEND));
    assert(strstr(fs.data, "hello\n") != NULL);
    assert(fs.handle_used == 0);

    /* Missing target must fail and not run the command. */
    reset_output(&fs);
    emit_called = 0;
    ret = xcmd_session_exec(&sess, "emit >");
    assert(ret == -1);
    assert(emit_called == 0);
    assert(strstr(g_console, "missing output file") != NULL);
    assert(sess.saved_stdout == NULL);
    assert(fs.open_calls == 0);

    /* Open failure must fail loudly and not run the command. */
    reset_output(&fs);
    fs.fail_open = 1;
    emit_called = 0;
    ret = xcmd_session_exec(&sess, "emit > /bad");
    assert(ret == -1);
    assert(emit_called == 0);
    assert(strstr(g_console, "cannot open") != NULL);
    assert(sess.saved_stdout == NULL);
    assert(fs.handle_used == 0);
    fs.fail_open = 0;

    /* Nested redirection is rejected instead of corrupting stdout stack. */
    reset_output(&fs);
    inner_called = 0;
    outer_ret = 123;
    ret = xcmd_session_exec(&sess, "outer > /outer.txt");
    assert(ret == 0);
    assert(outer_ret == -1);
    assert(inner_called == 0);
    assert(strstr(fs.data, "outer\n") != NULL);
    assert(strstr(fs.data, "nested redirection") != NULL);
    assert(fs.handle_used == 0);
    assert(sess.saved_stdout == NULL);

    /* Public open/close API uses caller storage. */
    reset_output(&fs);
    assert(xcmd_vfs_redirect_open(&vfs, "/api.txt", &io) == 0);
    assert(xcmd_io_write(&io, "abc", 3) == 3);
    assert(xcmd_vfs_redirect_close(&io) == 0);
    assert(io.user_data == NULL);
    assert(strstr(fs.data, "abc") != NULL);
    assert(fs.handle_used == 0);

    /* Read-only mount rejects redirect target creation. */
    assert(xcmd_vfs_mount(&vfs, "/ro", &redir_ops, &fs,
                          XCMD_MOUNT_FLAG_RDONLY) == 0);
    assert(xcmd_vfs_redirect_open(&vfs, "/ro/f", &io) == -1);
    assert(fs.handle_used == 0);
    assert(xcmd_vfs_umount(&vfs, "/ro", 0) == 0);

    printf("VFS redirect tests passed\n");
    return 0;
}

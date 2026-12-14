/*
 * Host fixture for tools/tests integration tests:
 * min/profile line-input + VFS memory file + XMODEM transfer + debug exec.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "xcmd.h"
#include "xcmd_debug_cmds.h"
#include "xcmd_session.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_xfer.h"

static xcmd_session_t shell;

uintptr_t fixture_sum4(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
    return a + b + c + d;
}

static int port_get_char(uint8_t *ch)
{
    int c = getchar();
    if (c == EOF) return -1;
    *ch = (uint8_t)c;
    return 1;
}

static int port_put_char(uint8_t ch)
{
    if (putchar(ch) == EOF) return -1;
    fflush(stdout);
    return 1;
}

/* Minimal in-memory single-file VFS backend. */
typedef struct {
    int used;
    int writing;
    uint32_t pos;
} mem_handle_t;

typedef struct {
    mem_handle_t handle;
    uint8_t data[65536];
    uint32_t len;
    char name[XCMD_VFS_NAME_MAX];
} mem_fs_t;

static mem_fs_t g_fs;

static void *mem_alloc_handle(void *fs_data)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    if (fs->handle.used) return NULL;
    fs->handle.used = 1;
    return &fs->handle;
}

static void mem_free_handle(void *fs_data, void *handle)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    if (handle == &fs->handle) fs->handle.used = 0;
}

static int mem_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    fs->handle.pos = 0;
    fs->handle.writing = (mode & XCMD_VFS_MODE_WRITE) != 0;
    if (mode & XCMD_VFS_MODE_TRUNCATE) fs->len = 0;
    strncpy(fs->name, path, sizeof(fs->name) - 1);
    fs->name[sizeof(fs->name) - 1] = '\0';
    return 0;
}

static int mem_close(xcmd_vfs_file_t *file)
{
    (void)file;
    return 0;
}

static int mem_read(xcmd_vfs_file_t *file, void *buf, uint32_t len)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    uint32_t avail;
    if (fs->handle.pos >= fs->len) return 0;
    avail = fs->len - fs->handle.pos;
    if (len > avail) len = avail;
    memcpy(buf, fs->data + fs->handle.pos, len);
    fs->handle.pos += len;
    return (int)len;
}

static int mem_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    if (fs->handle.pos + len > sizeof(fs->data)) return -1;
    memcpy(fs->data + fs->handle.pos, buf, len);
    fs->handle.pos += len;
    if (fs->handle.pos > fs->len) fs->len = fs->handle.pos;
    return (int)len;
}

static int mem_sync(xcmd_vfs_file_t *file)
{
    (void)file;
    return 0;
}

static int mem_stat(void *fs_data, const char *path, xcmd_vfs_stat_t *st)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    (void)path;
    memset(st, 0, sizeof(*st));
    if (fs->name[0]) {
        strncpy(st->name, fs->name, sizeof(st->name) - 1);
    } else {
        strncpy(st->name, "data.bin", sizeof(st->name) - 1);
    }
    st->size = fs->len;
    return 0;
}

static int mem_rm(void *fs_data, const char *path)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    (void)path;
    fs->len = 0;
    return 0;
}

static const xcmd_vfs_ops_t mem_ops = {
    .alloc_handle = mem_alloc_handle,
    .free_handle = mem_free_handle,
    .open = mem_open,
    .close = mem_close,
    .read = mem_read,
    .write = mem_write,
    .sync = mem_sync,
    .stat = mem_stat,
    .rm = mem_rm,
};

int main(void)
{
    static xcmd_vfs_t vfs;

    setvbuf(stdout, NULL, _IONBF, 0);
    memset(&g_fs, 0, sizeof(g_fs));

    if (xcmd_session_init_simple(&shell, port_get_char, port_put_char,
                                 xcmd_term_get_dumb_ops()) != 0) {
        return 1;
    }

    xcmd_vfs_init(&vfs);
    if (xcmd_vfs_mount(&vfs, "/", &mem_ops, &g_fs, 0) != 0) return 2;
    if (xcmd_vfs_bind_session(&shell, &vfs) != 0) return 3;
    if (xcmd_vfs_register_cmds(&shell) != 0) return 4;
    if (xcmd_debug_cmds_register() != 0) return 5;
    if (xcmd_xfer_register_cmds() != 0) return 6;

    for (;;) {
        (void)xcmd_session_task(&shell);
    }
    return 0;
}

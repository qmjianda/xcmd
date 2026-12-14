#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"
#include "xcmd_vfs_io.h"

#define MOCK_HANDLES 4

typedef struct {
    int mount_calls;
    int unmount_calls;
    int fail_mount;
    int fail_open;
    int fail_alloc;
    int open_calls;
    int sync_calls;
    int stat_calls;
    int mkdir_calls;
    int rm_calls;
    int rename_calls;
    int handles_in_use;
    int dirs_in_use;
    int stat_ret;
    uint16_t stat_attr;
    uint32_t stat_size;
    char last_open_path[XCMD_VFS_PATH_MAX];
    uint8_t last_open_mode;
    char last_stat_path[XCMD_VFS_PATH_MAX];
    char last_mkdir_path[XCMD_VFS_PATH_MAX];
    char last_rm_path[XCMD_VFS_PATH_MAX];
    char last_old_path[XCMD_VFS_PATH_MAX];
    char last_new_path[XCMD_VFS_PATH_MAX];
    char write_buf[256];
    size_t write_len;
    int handle_tokens[MOCK_HANDLES];
    uint8_t handle_used[MOCK_HANDLES];
    int dir_tokens[MOCK_HANDLES];
    uint8_t dir_used[MOCK_HANDLES];
    int dir_index[MOCK_HANDLES];
} mock_fs_t;

static void mock_init(mock_fs_t *be)
{
    memset(be, 0, sizeof(*be));
    be->stat_ret = 0;
    be->stat_attr = XCMD_VFS_ATTR_DIRECTORY;
}

static void *mock_alloc_handle(void *fs_data)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    if (be->fail_alloc) return NULL;
    for (int i = 0; i < MOCK_HANDLES; i++) {
        if (!be->handle_used[i]) {
            be->handle_used[i] = 1;
            be->handles_in_use++;
            return &be->handle_tokens[i];
        }
    }
    return NULL;
}

static void mock_free_handle(void *fs_data, void *handle)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    for (int i = 0; i < MOCK_HANDLES; i++) {
        if (handle == &be->handle_tokens[i] && be->handle_used[i]) {
            be->handle_used[i] = 0;
            be->handles_in_use--;
            return;
        }
    }
}

static int mock_mount(void *fs_data)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    be->mount_calls++;
    return be->fail_mount ? -1 : 0;
}

static int mock_unmount(void *fs_data)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    be->unmount_calls++;
    return 0;
}

static int mock_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode)
{
    mock_fs_t *be = (mock_fs_t *)file->fs_data;
    be->open_calls++;
    if (be->fail_open) return -1;
    strncpy(be->last_open_path, path, sizeof(be->last_open_path) - 1);
    be->last_open_path[sizeof(be->last_open_path) - 1] = '\0';
    be->last_open_mode = mode;
    return 0;
}

static int mock_close(xcmd_vfs_file_t *file)
{
    (void)file;
    return 0;
}

static int mock_read(xcmd_vfs_file_t *file, void *buf, uint32_t len)
{
    (void)file;
    (void)buf;
    (void)len;
    return 0;
}

static int mock_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len)
{
    mock_fs_t *be = (mock_fs_t *)file->fs_data;
    if (be->write_len + len <= sizeof(be->write_buf)) {
        memcpy(be->write_buf + be->write_len, buf, len);
        be->write_len += len;
    }
    return (int)len;
}

static int mock_seek(xcmd_vfs_file_t *file, uint32_t offset)
{
    (void)file;
    (void)offset;
    return 0;
}

static uint32_t mock_tell(xcmd_vfs_file_t *file)
{
    (void)file;
    return 0;
}

static int mock_sync(xcmd_vfs_file_t *file)
{
    mock_fs_t *be = (mock_fs_t *)file->fs_data;
    be->sync_calls++;
    return 0;
}

static int mock_stat(void *fs_data, const char *path, xcmd_vfs_stat_t *st)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    be->stat_calls++;
    strncpy(be->last_stat_path, path, sizeof(be->last_stat_path) - 1);
    be->last_stat_path[sizeof(be->last_stat_path) - 1] = '\0';
    if (be->stat_ret != 0) return -1;
    strncpy(st->name, "mock", sizeof(st->name) - 1);
    st->name[sizeof(st->name) - 1] = '\0';
    st->size = be->stat_size;
    st->attr = be->stat_attr;
    return 0;
}

static int mock_mkdir(void *fs_data, const char *path)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    be->mkdir_calls++;
    strncpy(be->last_mkdir_path, path, sizeof(be->last_mkdir_path) - 1);
    be->last_mkdir_path[sizeof(be->last_mkdir_path) - 1] = '\0';
    return 0;
}

static int mock_rm(void *fs_data, const char *path)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    be->rm_calls++;
    strncpy(be->last_rm_path, path, sizeof(be->last_rm_path) - 1);
    be->last_rm_path[sizeof(be->last_rm_path) - 1] = '\0';
    return 0;
}

static int mock_rename(void *fs_data, const char *old_path, const char *new_path)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    be->rename_calls++;
    strncpy(be->last_old_path, old_path, sizeof(be->last_old_path) - 1);
    be->last_old_path[sizeof(be->last_old_path) - 1] = '\0';
    strncpy(be->last_new_path, new_path, sizeof(be->last_new_path) - 1);
    be->last_new_path[sizeof(be->last_new_path) - 1] = '\0';
    return 0;
}

static void *mock_alloc_dir(void *fs_data)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    for (int i = 0; i < MOCK_HANDLES; i++) {
        if (!be->dir_used[i]) {
            be->dir_used[i] = 1;
            be->dirs_in_use++;
            be->dir_index[i] = 0;
            return &be->dir_tokens[i];
        }
    }
    return NULL;
}

static void mock_free_dir(void *fs_data, void *handle)
{
    mock_fs_t *be = (mock_fs_t *)fs_data;
    for (int i = 0; i < MOCK_HANDLES; i++) {
        if (handle == &be->dir_tokens[i] && be->dir_used[i]) {
            be->dir_used[i] = 0;
            be->dirs_in_use--;
            return;
        }
    }
}

static int mock_opendir(xcmd_vfs_dir_t *dir, const char *path)
{
    (void)dir;
    (void)path;
    return 0;
}

static int mock_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st)
{
    mock_fs_t *be = (mock_fs_t *)dir->fs_data;
    for (int i = 0; i < MOCK_HANDLES; i++) {
        if (dir->handle == &be->dir_tokens[i]) {
            if (be->dir_index[i] == 0) {
                be->dir_index[i] = 1;
                strncpy(st->name, "entry", sizeof(st->name) - 1);
                st->name[sizeof(st->name) - 1] = '\0';
                st->size = 1;
                st->attr = 0;
                return 0;
            }
            return -1;
        }
    }
    return -1;
}

static int mock_closedir(xcmd_vfs_dir_t *dir)
{
    (void)dir;
    return 0;
}

static uint32_t mock_getfree(void *fs_data)
{
    (void)fs_data;
    return 1234;
}

static const xcmd_vfs_ops_t mock_ops = {
    .mount = mock_mount,
    .unmount = mock_unmount,
    .alloc_handle = mock_alloc_handle,
    .free_handle = mock_free_handle,
    .alloc_dir_handle = mock_alloc_dir,
    .free_dir_handle = mock_free_dir,
    .open = mock_open,
    .close = mock_close,
    .read = mock_read,
    .write = mock_write,
    .seek = mock_seek,
    .tell = mock_tell,
    .stat = mock_stat,
    .mkdir = mock_mkdir,
    .rm = mock_rm,
    .rename = mock_rename,
    .opendir = mock_opendir,
    .readdir = mock_readdir,
    .closedir = mock_closedir,
    .getfree = mock_getfree,
    .sync = mock_sync,
};

/* Minimal backend: no free_handle/seek/tell/sync/stat/opendir. */
static const xcmd_vfs_ops_t minimal_ops = {
    .alloc_handle = mock_alloc_handle,
    .open = mock_open,
    .close = mock_close,
    .read = mock_read,
    .write = mock_write,
};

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
    xcmd_vfs_t vfs;
    mock_fs_t root, data, proc, ro, failing;
    xcmd_vfs_file_t *f;
    xcmd_vfs_stat_t st;
    xcmd_vfs_dir_t dir;
    char long_path[XCMD_VFS_PATH_MAX + 16];

    mock_init(&root);
    mock_init(&data);
    mock_init(&proc);
    mock_init(&ro);
    mock_init(&failing);
    failing.fail_mount = 1;

    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_mount(&vfs, "/", &mock_ops, &root, 0) == 0);
    assert(xcmd_vfs_mount(&vfs, "rel", &mock_ops, &data, 0) == -1);
    assert(xcmd_vfs_mount(&vfs, "/data", &mock_ops, &data, 0) == 0);
    assert(xcmd_vfs_mount(&vfs, "/proc", &mock_ops, &proc, 0) == 0);
    assert(vfs.mount_count == 3);

    /* Mount point prefix must respect path boundaries. */
    root.last_open_path[0] = '\0';
    data.last_open_path[0] = '\0';
    f = xcmd_vfs_open(&vfs, "/database/x", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(strcmp(data.last_open_path, "") == 0);
    assert(strcmp(root.last_open_path, "/database/x") == 0);
    xcmd_vfs_close(f);

    f = xcmd_vfs_open(&vfs, "/datax", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(strcmp(root.last_open_path, "/datax") == 0);
    xcmd_vfs_close(f);

    f = xcmd_vfs_open(&vfs, "/data/file", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(strcmp(data.last_open_path, "/file") == 0);
    xcmd_vfs_close(f);

    /* Relative paths, cwd and ".." normalization. */
    assert(xcmd_vfs_chdir(&vfs, "/data") == 0);
    assert(strcmp(xcmd_vfs_getcwd(&vfs), "/data") == 0);
    f = xcmd_vfs_open(&vfs, "child", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(strcmp(data.last_open_path, "/child") == 0);
    xcmd_vfs_close(f);
    f = xcmd_vfs_open(&vfs, "../root.txt", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(strcmp(root.last_open_path, "/root.txt") == 0);
    xcmd_vfs_close(f);
    assert(xcmd_vfs_chdir(&vfs, "..") == 0);
    assert(strcmp(xcmd_vfs_getcwd(&vfs), "/") == 0);

    /* Path resolution rejects instead of silently truncating. */
    assert(xcmd_vfs_open(&vfs, "", XCMD_VFS_MODE_READ) == NULL);
    assert(xcmd_vfs_chdir(&vfs, "") == -1);
    memset(long_path, 'a', sizeof(long_path) - 1);
    long_path[0] = '/';
    long_path[sizeof(long_path) - 1] = '\0';
    assert(xcmd_vfs_open(&vfs, long_path, XCMD_VFS_MODE_READ) == NULL);
    {
        char deep[XCMD_VFS_PATH_MAX];
        size_t pos = 0;
        for (int i = 0; i < 40 && pos + 2 < sizeof(deep); i++) {
            deep[pos++] = '/';
            deep[pos++] = 'a';
        }
        deep[pos] = '\0';
        assert(xcmd_vfs_open(&vfs, deep, XCMD_VFS_MODE_READ) == NULL);
    }

    /* chdir validates that the path exists and is a directory. */
    root.stat_ret = 0;
    root.stat_attr = 0;
    assert(xcmd_vfs_chdir(&vfs, "/notdir") == -1);
    root.stat_ret = -1;
    assert(xcmd_vfs_chdir(&vfs, "/missing") == -1);
    root.stat_ret = 0;
    root.stat_attr = XCMD_VFS_ATTR_DIRECTORY;
    assert(xcmd_vfs_chdir(&vfs, "/dir") == 0);
    assert(xcmd_vfs_chdir(&vfs, "/") == 0);

    /* A mount root is a directory even if the backend stat fails. */
    data.stat_ret = -1;
    assert(xcmd_vfs_chdir(&vfs, "/data") == 0);
    data.stat_ret = 0;
    assert(xcmd_vfs_chdir(&vfs, "/") == 0);

    /* Mode validation. */
    assert(xcmd_vfs_open(&vfs, "/data/f", 0) == NULL);
    assert(xcmd_vfs_open(&vfs, "/data/f",
                         XCMD_VFS_MODE_READ | XCMD_VFS_MODE_TRUNCATE) == NULL);
    assert(xcmd_vfs_open(&vfs, "/data/f", XCMD_VFS_MODE_APPEND) == NULL);
    assert(xcmd_vfs_open(&vfs, "/data/f",
                         XCMD_VFS_MODE_READ | XCMD_VFS_MODE_APPEND) == NULL);
    assert(xcmd_vfs_open(&vfs, "/data/f", 0x80) == NULL);
    f = xcmd_vfs_open(&vfs, "/data/f",
                      XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE |
                      XCMD_VFS_MODE_CREATE | XCMD_VFS_MODE_TRUNCATE);
    assert(f != NULL);
    assert(data.last_open_mode == (XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE |
                                   XCMD_VFS_MODE_CREATE | XCMD_VFS_MODE_TRUNCATE));
    xcmd_vfs_close(f);
    assert(data.handles_in_use == 0);

    /* Open failure cleans up the handle slot. */
    data.fail_open = 1;
    assert(xcmd_vfs_open(&vfs, "/data/f", XCMD_VFS_MODE_READ) == NULL);
    assert(data.handles_in_use == 0);
    data.fail_open = 0;
    data.fail_alloc = 1;
    assert(xcmd_vfs_open(&vfs, "/data/f", XCMD_VFS_MODE_READ) == NULL);
    assert(data.handles_in_use == 0);
    data.fail_alloc = 0;

    /* stat/readdir clear output fields. */
    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_stat(&vfs, "/data/f", &st) == 0);
    assert(st.flags == 0);
    assert(st.backend_data == NULL);
    assert(st.attr == XCMD_VFS_ATTR_DIRECTORY);

    assert(xcmd_vfs_opendir(&dir, &vfs, "/data") == 0);
    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_readdir(&dir, &st) == 0);
    assert(strcmp(st.name, "entry") == 0);
    assert(st.flags == 0);
    assert(st.backend_data == NULL);
    assert(xcmd_vfs_readdir(&dir, &st) == -1);
    assert(xcmd_vfs_closedir(&dir) == 0);
    assert(data.dirs_in_use == 0);

    /* seek/tell/sync and io adapter. */
    f = xcmd_vfs_open(&vfs, "/data/f", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_seek(f, 0) == 0);
    assert(xcmd_vfs_tell(f) == 0);
    assert(xcmd_vfs_sync(f) == 0);
    assert(data.sync_calls == 1);
    {
        xcmd_io_t io1;
        xcmd_io_t io2;
        xcmd_vfs_file_t *f2;
        assert(xcmd_vfs_io_init(&io1, f) == 0);
        assert(xcmd_vfs_io_init(&io1, NULL) == -1);
        f2 = xcmd_vfs_open(&vfs, "/data/f", XCMD_VFS_MODE_WRITE);
        assert(f2 != NULL);
        assert(xcmd_vfs_io_init(&io2, f2) == 0);
        assert(io1.user_data == f);
        assert(io2.user_data == f2);
        assert(io1.user_data != io2.user_data);
        assert(xcmd_io_can_read(&io1) == 1);
        assert(xcmd_io_can_read(&io2) == 0);
        assert(xcmd_io_write(&io1, "abc", 3) == 3);
        assert(data.write_len == 3);
        assert(memcmp(data.write_buf, "abc", 3) == 0);
        assert(xcmd_io_flush(&io1) == 0);
        assert(data.sync_calls == 2);
        assert(xcmd_io_close(&io1) == 0);
        assert(io1.user_data == NULL);
        assert(xcmd_io_can_read(&io1) == 0);
        assert(xcmd_io_close(&io2) == 0);
    }
    assert(data.handles_in_use == 0);

    /* RDONLY enforcement. */
    assert(xcmd_vfs_mount(&vfs, "/ro", &mock_ops, &ro,
                          XCMD_MOUNT_FLAG_RDONLY) == 0);
    assert(vfs.mount_count == 4);
    assert(xcmd_vfs_open(&vfs, "/ro/f",
                         XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE) == NULL);
    assert(xcmd_vfs_open(&vfs, "/ro/f",
                         XCMD_VFS_MODE_READ | XCMD_VFS_MODE_CREATE) == NULL);
    assert(xcmd_vfs_mkdir(&vfs, "/ro/d") == -1);
    assert(xcmd_vfs_rm(&vfs, "/ro/f") == -1);
    assert(xcmd_vfs_rename(&vfs, "/ro/a", "/ro/b") == -1);
    f = xcmd_vfs_open(&vfs, "/ro/f", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    xcmd_vfs_close(f);
    assert(xcmd_vfs_umount(&vfs, "/ro", 0) == 0);
    assert(vfs.mount_count == 3);

    /* Remount: same backend instance only updates flags. */
    {
        int mc = data.mount_calls;
        int uc = data.unmount_calls;
        xcmd_vfs_mount_t *m = find_mnt(&vfs, "/data");

        assert(m != NULL);
        assert(xcmd_vfs_mount(&vfs, "/data/", &mock_ops, &data,
                              XCMD_MOUNT_FLAG_REMOUNT |
                              XCMD_MOUNT_FLAG_RDONLY) == 0);
        assert(data.mount_calls == mc);
        assert(data.unmount_calls == uc);
        assert((m->flags & XCMD_MOUNT_FLAG_REMOUNT) == 0);
        assert((m->flags & XCMD_MOUNT_FLAG_RDONLY) != 0);
        assert(xcmd_vfs_open(&vfs, "/data/f", XCMD_VFS_MODE_WRITE) == NULL);
        assert(xcmd_vfs_mount(&vfs, "/data", &mock_ops, &data,
                              XCMD_MOUNT_FLAG_REMOUNT) == 0);
        assert((m->flags & XCMD_MOUNT_FLAG_RDONLY) == 0);

        /* Failed remount must keep the old mount working. */
        {
            int count_before = vfs.mount_count;
            assert(xcmd_vfs_mount(&vfs, "/data", &mock_ops, &failing,
                                  XCMD_MOUNT_FLAG_REMOUNT) == -1);
            assert(vfs.mount_count == count_before);
            data.last_open_path[0] = '\0';
            f = xcmd_vfs_open(&vfs, "/data/x", XCMD_VFS_MODE_READ);
            assert(f != NULL);
            assert(strcmp(data.last_open_path, "/x") == 0);
            xcmd_vfs_close(f);
        }
    }

    /* Cross-mount rename and mount-root protection. */
    assert(xcmd_vfs_rename(&vfs, "/data/a", "/proc/a") == -1);
    assert(xcmd_vfs_rename(&vfs, "/data/a", "/data/b") == 0);
    assert(data.rename_calls == 1);
    assert(strcmp(data.last_old_path, "/a") == 0);
    assert(strcmp(data.last_new_path, "/b") == 0);
    assert(xcmd_vfs_rename(&vfs, "/data", "/data2") == -1);
    assert(xcmd_vfs_rm_r(&vfs, "/") == -1);
    assert(xcmd_vfs_rm_r(&vfs, "/data") == -1);
    assert(xcmd_vfs_rm(&vfs, "/data") == -1);

    /* Mount normalization and failed mount cleanup. */
    {
        mock_fs_t norm;
        mock_init(&norm);
        assert(xcmd_vfs_mount(&vfs, "/norm/", &mock_ops, &norm, 0) == 0);
        assert(find_mnt(&vfs, "/norm") != NULL);
        assert(xcmd_vfs_umount(&vfs, "/norm/", 0) == 0);
        assert(vfs.mount_count == 3);
    }
    root.mkdir_calls = 0;
    root.rm_calls = 0;
    root.stat_ret = -1;
    assert(xcmd_vfs_mount(&vfs, "/newmnt", &mock_ops, &failing, 0) == -1);
    assert(root.mkdir_calls == 1);
    assert(root.rm_calls == 1);
    assert(strcmp(root.last_rm_path, "/newmnt") == 0);
    root.stat_ret = 0;
    root.stat_attr = 0;
    assert(xcmd_vfs_mount(&vfs, "/filemnt", &mock_ops, &failing, 0) == -1);
    root.stat_attr = XCMD_VFS_ATTR_DIRECTORY;
    assert(vfs.mount_count == 3);

    /* Umount refuses while files are open, resets cwd, clears the slot. */
    f = xcmd_vfs_open(&vfs, "/data/x", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_umount(&vfs, "/data", 0) == -1);
    xcmd_vfs_close(f);
    assert(xcmd_vfs_chdir(&vfs, "/data") == 0);
    assert(xcmd_vfs_umount(&vfs, "/data", 0) == 0);
    assert(strcmp(xcmd_vfs_getcwd(&vfs), "/") == 0);
    assert(vfs.mount_count == 2);
    assert(find_mnt(&vfs, "/data") == NULL);
    assert(xcmd_vfs_umount(&vfs, "/data", 0) == -1);
    root.last_open_path[0] = '\0';
    f = xcmd_vfs_open(&vfs, "/data/x", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(strcmp(root.last_open_path, "/data/x") == 0);
    xcmd_vfs_close(f);
    assert(xcmd_vfs_mount(&vfs, "/data", &mock_ops, &data, 0) == 0);
    assert(vfs.mount_count == 3);
    assert(xcmd_vfs_rm_r(&vfs, "/data") == -1);

    assert(xcmd_vfs_getfree(&vfs, "/data") == 1234);

    /* Minimal backend: missing optional ops must not crash. */
    {
        xcmd_vfs_t v2;
        mock_fs_t mini;
        xcmd_io_t io;

        mock_init(&mini);
        xcmd_vfs_init(&v2);
        assert(xcmd_vfs_mount(&v2, "/", &minimal_ops, &mini, 0) == 0);
        f = xcmd_vfs_open(&v2, "/x", XCMD_VFS_MODE_READ);
        assert(f != NULL);
        assert(xcmd_vfs_seek(f, 10) == -1);
        assert(xcmd_vfs_tell(f) == 0);
        assert(xcmd_vfs_sync(f) == 0);
        assert(xcmd_vfs_io_init(&io, f) == 0);
        assert(xcmd_io_can_read(&io) == 1);
        assert(xcmd_io_close(&io) == 0);
        assert(xcmd_vfs_stat(&v2, "/", &st) == -1);
        assert(xcmd_vfs_opendir(&dir, &v2, "/") == -1);
        assert(xcmd_vfs_umount(&v2, "/", 0) == 0);
    }

    /* Standalone pseudo filesystems can mount without a root filesystem. */
    {
        xcmd_vfs_t v3;
        mock_fs_t dev;
        mock_fs_t prc;

        mock_init(&dev);
        mock_init(&prc);
        xcmd_vfs_init(&v3);
        assert(xcmd_vfs_mount(&v3, "/dev", &mock_ops, &dev, 0) == 0);
        assert(xcmd_vfs_mount(&v3, "/proc", &mock_ops, &prc, 0) == 0);
        assert(v3.mount_count == 2);
        assert(find_mnt(&v3, "/dev") != NULL);
        assert(find_mnt(&v3, "/proc") != NULL);
        f = xcmd_vfs_open(&v3, "/dev/x", XCMD_VFS_MODE_READ);
        assert(f != NULL);
        assert(strcmp(dev.last_open_path, "/x") == 0);
        xcmd_vfs_close(f);
        assert(xcmd_vfs_umount(&v3, "/dev", 0) == 0);
        assert(xcmd_vfs_umount(&v3, "/proc", 0) == 0);
    }

    printf("VFS core tests passed\n");
    return 0;
}

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"
#include "xcmd_vfs_fatfs.h"
#include "fatfs_disk_ram.h"

static void write_file(xcmd_vfs_t *vfs, const char *path,
                       const char *data, uint8_t mode)
{
    xcmd_vfs_file_t *f;
    uint32_t len = (uint32_t)strlen(data);

    f = xcmd_vfs_open(vfs, path, mode);
    assert(f != NULL);
    assert(xcmd_vfs_write(f, data, len) == (int)len);
    assert(xcmd_vfs_close(f) == 0);
}

static void assert_stat_size(xcmd_vfs_t *vfs, const char *path, uint32_t size)
{
    xcmd_vfs_stat_t st;
    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_stat(vfs, path, &st) == 0);
    assert(st.size == size);
    assert(st.flags == 0);
    assert(st.backend_data == NULL);
}

int main(void)
{
    xcmd_vfs_t vfs;
    static xcmd_vfs_fatfs_t backend;
    xcmd_vfs_file_t *f;
    xcmd_vfs_file_t *f2;
    xcmd_vfs_stat_t st;
    xcmd_vfs_dir_t dir;
    char buf[64];
    char longname[71];
    char longpath[XCMD_VFS_PATH_MAX];
    int n;

    assert(ram_disk_init() == 0);
    assert(xcmd_vfs_fatfs_init(&backend, ram_disk_get_path()) == 0);
    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_mount(&vfs, "/", &xcmd_vfs_fatfs_ops, &backend, 0) == 0);
    assert(xcmd_vfs_getfree(&vfs, "/") > 0);

    /* Basic create/write/sync/read. */
    f = xcmd_vfs_open(&vfs, "/a.txt",
                      XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                      XCMD_VFS_MODE_TRUNCATE);
    assert(f != NULL);
    assert(xcmd_vfs_write(f, "hello", 5) == 5);
    assert(xcmd_vfs_sync(f) == 0);
    assert(xcmd_vfs_close(f) == 0);
    assert_stat_size(&vfs, "/a.txt", 5);

    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_stat(&vfs, "/a.txt", &st) == 0);
    assert(strcmp(st.name, "a.txt") == 0);
    assert(st.attr == 0);

    /* READ|WRITE|TRUNCATE must truncate (old mapping dropped it). */
    f = xcmd_vfs_open(&vfs, "/a.txt",
                      XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE |
                      XCMD_VFS_MODE_TRUNCATE);
    assert(f != NULL);
    assert(xcmd_vfs_close(f) == 0);
    assert_stat_size(&vfs, "/a.txt", 0);

    /* READ|WRITE|CREATE must create when missing. */
    f = xcmd_vfs_open(&vfs, "/b.txt",
                      XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE |
                      XCMD_VFS_MODE_CREATE);
    assert(f != NULL);
    assert(xcmd_vfs_write(f, "world", 5) == 5);
    assert(xcmd_vfs_close(f) == 0);
    assert_stat_size(&vfs, "/b.txt", 5);

    /* Append mode. */
    write_file(&vfs, "/a.txt",
               "hello",
               XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
               XCMD_VFS_MODE_TRUNCATE);
    write_file(&vfs, "/a.txt", "!",
               XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_APPEND |
               XCMD_VFS_MODE_CREATE);
    assert_stat_size(&vfs, "/a.txt", 6);
    f = xcmd_vfs_open(&vfs, "/a.txt", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    n = xcmd_vfs_read(f, buf, sizeof(buf));
    assert(n == 6);
    assert(memcmp(buf, "hello!", 6) == 0);
    assert(xcmd_vfs_close(f) == 0);

    /* Seek / tell. */
    write_file(&vfs, "/seek.bin", "0123456789",
               XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
               XCMD_VFS_MODE_TRUNCATE);
    f = xcmd_vfs_open(&vfs, "/seek.bin", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_seek(f, 5) == 0);
    assert(xcmd_vfs_tell(f) == 5);
    assert(xcmd_vfs_read(f, buf, 3) == 3);
    assert(memcmp(buf, "567", 3) == 0);
    assert(xcmd_vfs_close(f) == 0);

    /* Long file names must not be truncated. */
    memset(longname, 'a', sizeof(longname) - 1);
    longname[sizeof(longname) - 1] = '\0';
    assert(xcmd_vfs_mkdir(&vfs, "/long") == 0);
    snprintf(longpath, sizeof(longpath), "/long/%s", longname);
    write_file(&vfs, longpath, "x",
               XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
               XCMD_VFS_MODE_TRUNCATE);
    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_stat(&vfs, longpath, &st) == 0);
    assert(strcmp(st.name, longname) == 0);
    assert(st.size == 1);

    assert(xcmd_vfs_opendir(&dir, &vfs, "/long") == 0);
    assert(xcmd_vfs_readdir(&dir, &st) == 0);
    assert(strcmp(st.name, longname) == 0);
    assert(xcmd_vfs_readdir(&dir, &st) == -1);
    assert(xcmd_vfs_closedir(&dir) == 0);
    assert(xcmd_vfs_rm_r(&vfs, "/long") == 0);
    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_stat(&vfs, "/long", &st) == -1);

    /* Relative paths and rename. */
    assert(xcmd_vfs_mkdir(&vfs, "/dir") == 0);
    assert(xcmd_vfs_chdir(&vfs, "/dir") == 0);
    write_file(&vfs, "rel.txt", "r",
               XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
               XCMD_VFS_MODE_TRUNCATE);
    assert_stat_size(&vfs, "/dir/rel.txt", 1);
    assert(xcmd_vfs_chdir(&vfs, "/") == 0);
    assert(xcmd_vfs_rename(&vfs, "/dir/rel.txt", "/dir/moved.txt") == 0);
    memset(&st, 0xAA, sizeof(st));
    assert(xcmd_vfs_stat(&vfs, "/dir/rel.txt", &st) == -1);
    assert_stat_size(&vfs, "/dir/moved.txt", 1);

    /* chdir rejects files and missing paths. */
    assert(xcmd_vfs_chdir(&vfs, "/a.txt") == -1);
    assert(xcmd_vfs_chdir(&vfs, "/missing") == -1);
    assert(xcmd_vfs_chdir(&vfs, "/dir") == 0);
    assert(xcmd_vfs_chdir(&vfs, "/") == 0);

    /* FatFS file lock rejects opening an open file for write. */
    f = xcmd_vfs_open(&vfs, "/a.txt", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    f2 = xcmd_vfs_open(&vfs, "/a.txt",
                       XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                       XCMD_VFS_MODE_TRUNCATE);
    assert(f2 == NULL);
    assert_stat_size(&vfs, "/a.txt", 6);
    assert(xcmd_vfs_close(f) == 0);

    /* RDONLY mount flag (same backend remount only changes flags). */
    assert(xcmd_vfs_mount(&vfs, "/", &xcmd_vfs_fatfs_ops, &backend,
                          XCMD_MOUNT_FLAG_REMOUNT |
                          XCMD_MOUNT_FLAG_RDONLY) == 0);
    assert(xcmd_vfs_open(&vfs, "/a.txt",
                         XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE) == NULL);
    f = xcmd_vfs_open(&vfs, "/a.txt", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_close(f) == 0);
    assert(xcmd_vfs_mount(&vfs, "/", &xcmd_vfs_fatfs_ops, &backend,
                          XCMD_MOUNT_FLAG_REMOUNT) == 0);

    /* rm -r refuses the root and the mount point. */
    assert(xcmd_vfs_rm_r(&vfs, "/") == -1);
    assert_stat_size(&vfs, "/a.txt", 6);

    /* Cannot unmount while a file is open. */
    f = xcmd_vfs_open(&vfs, "/a.txt", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_umount(&vfs, "/", 0) == -1);
    assert(xcmd_vfs_close(f) == 0);
    assert(xcmd_vfs_umount(&vfs, "/", 0) == 0);

    printf("VFS FatFS tests passed\n");
    return 0;
}

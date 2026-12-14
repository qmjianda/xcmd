#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"
#include "xcmd_vfs_dev.h"
#include "xcmd_vfs_proc.h"

static int dir_has(xcmd_vfs_t *vfs, const char *path, const char *name)
{
    xcmd_vfs_dir_t dir;
    xcmd_vfs_stat_t st;
    int found = 0;

    if (xcmd_vfs_opendir(&dir, vfs, path) != 0) return -1;
    while (xcmd_vfs_readdir(&dir, &st) == 0) {
        if (strcmp(st.name, name) == 0) found++;
        assert(st.flags == 0);
        assert(st.backend_data == NULL);
    }
    xcmd_vfs_closedir(&dir);
    return found;
}

static void test_dev(void)
{
    xcmd_vfs_t vfs;
    xcmd_vfs_dir_t dir;
    xcmd_vfs_stat_t st;
    xcmd_vfs_file_t *f;
    char zero[4];

    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_dev_mount(&vfs, "/") == 0);
    assert(xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_null) == 0);
    assert(xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_zero) == 0);
    assert(xcmd_vfs_dev_register(NULL) == -1);
    assert(xcmd_vfs_dev_register((xcmd_dev_t *)&xcmd_dev_null) == -1);

    assert(dir_has(&vfs, "/", "null") == 1);
    assert(dir_has(&vfs, "/", "zero") == 1);
    assert(xcmd_vfs_opendir(&dir, &vfs, "/sub") == -1);

    assert(xcmd_vfs_stat(&vfs, "/", &st) == 0);
    assert(st.attr & XCMD_VFS_ATTR_DIRECTORY);
    assert(xcmd_vfs_stat(&vfs, "/null", &st) == 0);
    assert(strcmp(st.name, "null") == 0);
    assert(xcmd_vfs_stat(&vfs, "/missing", &st) == -1);

    f = xcmd_vfs_open(&vfs, "/null", XCMD_VFS_MODE_WRITE);
    assert(f != NULL);
    assert(xcmd_vfs_write(f, "abc", 3) == 3);
    assert(xcmd_vfs_read(f, zero, sizeof(zero)) == 0);
    assert(xcmd_vfs_seek(f, 0) == -1);
    assert(xcmd_vfs_tell(f) == 0);
    assert(xcmd_vfs_sync(f) == 0);
    assert(xcmd_vfs_close(f) == 0);

    f = xcmd_vfs_open(&vfs, "/zero", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    memset(zero, 0xFF, sizeof(zero));
    assert(xcmd_vfs_read(f, zero, sizeof(zero)) == (int)sizeof(zero));
    assert(zero[0] == 0 && zero[1] == 0 && zero[2] == 0 && zero[3] == 0);
    assert(xcmd_vfs_close(f) == 0);

    assert(xcmd_vfs_open(&vfs, "/", XCMD_VFS_MODE_READ) == NULL);
    assert(xcmd_vfs_open(&vfs, "/sub", XCMD_VFS_MODE_READ) == NULL);

    assert(xcmd_vfs_dev_unregister(NULL) == -1);
    assert(xcmd_vfs_dev_unregister("null") == 0);
    assert(xcmd_vfs_dev_unregister("null") == -1);
    assert(dir_has(&vfs, "/", "null") == 0);
    assert(dir_has(&vfs, "/", "zero") == 1);
    assert(xcmd_vfs_dev_unregister("zero") == 0);
    assert(dir_has(&vfs, "/", "zero") == 0);
    assert(xcmd_vfs_umount(&vfs, "/", 0) == 0);
}

/* ------------------------------- proc ------------------------------- */
static const char *ver_text = "hello";
static char rw_buf[32];
static size_t rw_len;

static int ver_read(void *u, uint32_t offset, void *buf, uint32_t len)
{
    size_t total = strlen(ver_text);
    (void)u;
    if (offset >= total) return 0;
    if (len > total - offset) len = (uint32_t)(total - offset);
    memcpy(buf, ver_text + offset, len);
    return (int)len;
}

static uint32_t ver_size(void *u)
{
    (void)u;
    return (uint32_t)strlen(ver_text);
}

static const xcmd_proc_ops_t ver_ops = {
    .read = ver_read,
    .size = ver_size,
};

static xcmd_proc_entry_t ver_entry = {
    .name = "ver",
    .ops = &ver_ops,
    .user_data = NULL,
    .attr = XCMD_VFS_ATTR_READONLY,
};

static const char *stream_text = "stream-data";

static int stream_read(void *u, uint32_t offset, void *buf, uint32_t len)
{
    size_t total = strlen(stream_text);
    (void)u;
    if (offset >= total) return 0;
    if (len > total - offset) len = (uint32_t)(total - offset);
    memcpy(buf, stream_text + offset, len);
    return (int)len;
}

static const xcmd_proc_ops_t stream_ops = {
    .read = stream_read,
    .size = NULL,
};

static xcmd_proc_entry_t stream_entry = {
    .name = "stream",
    .ops = &stream_ops,
    .user_data = NULL,
    .attr = 0,
};

static int rw_read(void *u, uint32_t offset, void *buf, uint32_t len)
{
    (void)u;
    if (offset >= rw_len) return 0;
    if (len > rw_len - offset) len = (uint32_t)(rw_len - offset);
    memcpy(buf, rw_buf + offset, len);
    return (int)len;
}

static int rw_write(void *u, const void *buf, uint32_t len)
{
    (void)u;
    if (len > sizeof(rw_buf)) len = (uint32_t)sizeof(rw_buf);
    memcpy(rw_buf, buf, len);
    rw_len = len;
    return (int)len;
}

static uint32_t rw_size(void *u)
{
    (void)u;
    return (uint32_t)rw_len;
}

static const xcmd_proc_ops_t rw_ops = {
    .read = rw_read,
    .write = rw_write,
    .size = rw_size,
};

static xcmd_proc_entry_t rw_entry = {
    .name = "rw",
    .ops = &rw_ops,
    .user_data = NULL,
    .attr = 0,
};

static xcmd_proc_entry_t bad_entry = {
    .name = "bad",
    .ops = NULL,
    .user_data = NULL,
    .attr = 0,
};

static void test_proc(void)
{
    xcmd_vfs_t vfs;
    xcmd_vfs_file_t *f;
    xcmd_vfs_stat_t st;
    xcmd_vfs_dir_t dir;
    char buf[16];
    int n;

    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_proc_register(NULL) == -1);
    assert(xcmd_vfs_proc_register(&bad_entry) == -1);
    assert(xcmd_vfs_proc_register(&ver_entry) == 0);
    assert(xcmd_vfs_proc_register(&ver_entry) == -1);
    assert(xcmd_vfs_proc_register(&stream_entry) == 0);
    assert(xcmd_vfs_proc_register(&rw_entry) == 0);
    assert(xcmd_vfs_proc_mount(&vfs, "/") == 0);

    assert(dir_has(&vfs, "/", "ver") == 1);
    assert(dir_has(&vfs, "/", "stream") == 1);
    assert(dir_has(&vfs, "/", "rw") == 1);
    assert(xcmd_vfs_opendir(&dir, &vfs, "/sub") == -1);

    assert(xcmd_vfs_stat(&vfs, "/ver", &st) == 0);
    assert(strcmp(st.name, "ver") == 0);
    assert(st.size == 5);
    assert(st.attr & XCMD_VFS_ATTR_READONLY);
    assert(st.flags == 0 && st.backend_data == NULL);

    /* Chunked reads must honor the offset (no replay of the prefix). */
    f = xcmd_vfs_open(&vfs, "/ver", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_read(f, buf, 2) == 2);
    assert(memcmp(buf, "he", 2) == 0);
    assert(xcmd_vfs_read(f, buf, 2) == 2);
    assert(memcmp(buf, "ll", 2) == 0);
    assert(xcmd_vfs_read(f, buf, 2) == 1);
    assert(buf[0] == 'o');
    assert(xcmd_vfs_read(f, buf, 2) == 0);
    assert(xcmd_vfs_tell(f) == 5);
    assert(xcmd_vfs_seek(f, 0) == 0);
    assert(xcmd_vfs_read(f, buf, 2) == 2);
    assert(memcmp(buf, "he", 2) == 0);
    assert(xcmd_vfs_close(f) == 0);

    /* Read-only / no write op entries reject write modes at open time. */
    assert(xcmd_vfs_open(&vfs, "/ver",
                         XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_TRUNCATE) == NULL);
    assert(xcmd_vfs_open(&vfs, "/ver",
                         XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE) == NULL);
    assert(xcmd_vfs_open(&vfs, "/stream",
                         XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_TRUNCATE) == NULL);
    assert(xcmd_vfs_open(&vfs, "/missing", XCMD_VFS_MODE_READ) == NULL);

    /* Entries without a size callback stream until read returns 0. */
    f = xcmd_vfs_open(&vfs, "/stream", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    assert(xcmd_vfs_read(f, buf, 6) == 6);
    assert(memcmp(buf, "stream", 6) == 0);
    assert(xcmd_vfs_read(f, buf, sizeof(buf)) == 5);
    assert(memcmp(buf, "-data", 5) == 0);
    assert(xcmd_vfs_read(f, buf, sizeof(buf)) == 0);
    assert(xcmd_vfs_close(f) == 0);

    /* Writable proc entry. */
    assert(xcmd_vfs_stat(&vfs, "/rw", &st) == 0);
    assert(!(st.attr & XCMD_VFS_ATTR_READONLY));
    f = xcmd_vfs_open(&vfs, "/rw",
                      XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                      XCMD_VFS_MODE_TRUNCATE);
    assert(f != NULL);
    assert(xcmd_vfs_write(f, "abc", 3) == 3);
    assert(xcmd_vfs_close(f) == 0);
    f = xcmd_vfs_open(&vfs, "/rw", XCMD_VFS_MODE_READ);
    assert(f != NULL);
    n = xcmd_vfs_read(f, buf, sizeof(buf));
    assert(n == 3);
    assert(memcmp(buf, "abc", 3) == 0);
    assert(xcmd_vfs_read(f, buf, sizeof(buf)) == 0);
    assert(xcmd_vfs_close(f) == 0);

    assert(xcmd_vfs_proc_unregister(NULL) == -1);
    assert(xcmd_vfs_proc_unregister("ver") == 0);
    assert(xcmd_vfs_proc_unregister("ver") == -1);
    assert(xcmd_vfs_proc_unregister("stream") == 0);
    assert(xcmd_vfs_proc_unregister("rw") == 0);
    assert(dir_has(&vfs, "/", "ver") == 0);
    assert(xcmd_vfs_umount(&vfs, "/", 0) == 0);
}

int main(void)
{
    test_dev();
    test_proc();
    printf("VFS backend tests passed\n");
    return 0;
}

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_vfs_complete.h"

static int g_dir_index;

static void *mock_alloc_dir(void *fs_data)
{
    (void)fs_data;
    g_dir_index = 0;
    return &g_dir_index;
}

static void mock_free_dir(void *fs_data, void *handle)
{
    (void)fs_data;
    (void)handle;
}

static int mock_stat(void *fs_data, const char *path, xcmd_vfs_stat_t *st)
{
    (void)fs_data;
    memset(st, 0, sizeof(*st));
    if (strcmp(path, "/") == 0 || strcmp(path, "/sub") == 0) {
        st->attr = XCMD_VFS_ATTR_DIRECTORY;
        return 0;
    }
    return -1;
}

static int mock_opendir(xcmd_vfs_dir_t *dir, const char *path)
{
    (void)dir;
    (void)path;
    g_dir_index = 0;
    return 0;
}

static int mock_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st)
{
    (void)dir;

    if (g_dir_index == 0) {
        strcpy(st->name, "dev");
        st->attr = XCMD_VFS_ATTR_DIRECTORY;
        st->size = 0;
        g_dir_index++;
        return 0;
    }
    if (g_dir_index == 1) {
        strcpy(st->name, "file.txt");
        st->attr = 0;
        st->size = 4;
        g_dir_index++;
        return 0;
    }
    return -1;
}

static int mock_closedir(xcmd_vfs_dir_t *dir)
{
    (void)dir;
    return 0;
}

static const xcmd_vfs_ops_t mock_ops = {
    .alloc_dir_handle = mock_alloc_dir,
    .free_dir_handle = mock_free_dir,
    .stat = mock_stat,
    .opendir = mock_opendir,
    .readdir = mock_readdir,
    .closedir = mock_closedir,
};

int main(void)
{
    char *matches[16];
    int n;

    xcmd_vfs_cmds_init();
    if (xcmd_vfs_mount(xcmd_vfs_get_global(), "/", &mock_ops, NULL, 0) != 0) {
        printf("mount failed\n");
        return 1;
    }

    /* Relative prefix: "de" -> "/dev/" */
    n = xcmd_vfs_complete_path(NULL, "de", 1, matches, 16);
    assert(n == 1);
    assert(strcmp(matches[0], "/dev/") == 0);

    /* Absolute root prefix: "/de" must not read dir_path[-1] */
    n = xcmd_vfs_complete_path(NULL, "/de", 1, matches, 16);
    assert(n == 1);
    assert(strcmp(matches[0], "/dev/") == 0);

    /* Exact existing name: "/dev" -> "/dev/" */
    n = xcmd_vfs_complete_path(NULL, "/dev", 1, matches, 16);
    assert(n == 1);
    assert(strcmp(matches[0], "/dev/") == 0);

    /* File match has no trailing slash */
    n = xcmd_vfs_complete_path(NULL, "fi", 1, matches, 16);
    assert(n == 1);
    assert(strcmp(matches[0], "/file.txt") == 0);

    /* Relative completion must use cwd, not always "/" */
    assert(xcmd_vfs_chdir(xcmd_vfs_get_global(), "/sub") == 0);
    n = xcmd_vfs_complete_path(NULL, "fi", 1, matches, 16);
    assert(n == 1);
    assert(strcmp(matches[0], "/sub/file.txt") == 0);

    /* Absolute completion still works from a non-root cwd */
    n = xcmd_vfs_complete_path(NULL, "/de", 1, matches, 16);
    assert(n == 1);
    assert(strcmp(matches[0], "/dev/") == 0);

    printf("VFS completion tests passed\n");
    return 0;
}

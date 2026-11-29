#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "xcmd_vfs.h"

static int g_index;
static char g_dir[64];
static char g_removed[16][64];
static int g_removed_count;

static void *mock_alloc_dir(void *fs_data)
{
    (void)fs_data;
    return &g_index;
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

    if (strcmp(path, "/d") == 0 || strcmp(path, "/d/s") == 0) {
        st->attr = XCMD_VFS_ATTR_DIRECTORY;
        return 0;
    }
    if (strcmp(path, "/d/a") == 0 || strcmp(path, "/d/s/b") == 0) {
        st->attr = 0;
        return 0;
    }
    return -1;
}

static int mock_opendir(xcmd_vfs_dir_t *dir, const char *path)
{
    (void)path;
    strncpy(g_dir, dir->path, sizeof(g_dir) - 1);
    g_dir[sizeof(g_dir) - 1] = '\0';
    g_index = 0;
    return 0;
}

static int mock_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st)
{
    (void)dir;
    memset(st, 0, sizeof(*st));

    if (strcmp(g_dir, "/d") == 0) {
        if (g_index == 0) { strcpy(st->name, "."); st->attr = XCMD_VFS_ATTR_DIRECTORY; }
        else if (g_index == 1) { strcpy(st->name, ".."); st->attr = XCMD_VFS_ATTR_DIRECTORY; }
        else if (g_index == 2) { strcpy(st->name, "a"); }
        else if (g_index == 3) { strcpy(st->name, "s"); st->attr = XCMD_VFS_ATTR_DIRECTORY; }
        else return -1;
        g_index++;
        return 0;
    }
    if (strcmp(g_dir, "/d/s") == 0) {
        if (g_index == 0) { strcpy(st->name, "b"); g_index++; return 0; }
        return -1;
    }
    return -1;
}

static int mock_closedir(xcmd_vfs_dir_t *dir)
{
    (void)dir;
    return 0;
}

static int mock_rm(void *fs_data, const char *path)
{
    (void)fs_data;
    if (g_removed_count >= 16) return -1;
    strncpy(g_removed[g_removed_count], path, sizeof(g_removed[0]) - 1);
    g_removed[g_removed_count][sizeof(g_removed[0]) - 1] = '\0';
    g_removed_count++;
    return 0;
}

static const xcmd_vfs_ops_t mock_ops = {
    .alloc_dir_handle = mock_alloc_dir,
    .free_dir_handle = mock_free_dir,
    .stat = mock_stat,
    .rm = mock_rm,
    .opendir = mock_opendir,
    .readdir = mock_readdir,
    .closedir = mock_closedir,
};

static int removed(const char *path)
{
    int i;
    for (i = 0; i < g_removed_count; i++) {
        if (strcmp(g_removed[i], path) == 0) return 1;
    }
    return 0;
}

int main(void)
{
    xcmd_vfs_t vfs;

    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_mount(&vfs, "/", &mock_ops, NULL, 0) == 0);

    assert(xcmd_vfs_rm_r(&vfs, "/d") == 0);
    assert(g_removed_count == 4);
    assert(removed("/d/a"));
    assert(removed("/d/s/b"));
    assert(removed("/d/s"));
    assert(removed("/d"));

    printf("VFS rm -r tests passed\n");
    return 0;
}

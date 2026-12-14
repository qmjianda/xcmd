#include "xcmd_vfs_proc.h"
#include <string.h>

/* 伪文件注册表（静态） */
#ifndef XCMD_VFS_PROC_MAX
#define XCMD_VFS_PROC_MAX  32
#endif

#ifndef XCMD_VFS_PROC_HANDLE_MAX
#define XCMD_VFS_PROC_HANDLE_MAX  4
#endif

static xcmd_proc_entry_t *proc_table[XCMD_VFS_PROC_MAX];
static int proc_count = 0;

typedef struct {
    xcmd_proc_entry_t *entry;
    uint8_t used;
    uint32_t offset;  /* 当前读取位置 */
} proc_file_handle_t;

typedef struct {
    int index;
    uint8_t used;
} proc_dir_handle_t;

static proc_file_handle_t file_handle_pool[XCMD_VFS_PROC_HANDLE_MAX];
static proc_dir_handle_t dir_handle_pool[XCMD_VFS_PROC_HANDLE_MAX];

/* VFS 操作接口实现 */
static int proc_mount(void *fs_data) {
    (void)fs_data;
    return 0;
}

static int proc_unmount(void *fs_data) {
    (void)fs_data;
    return 0;
}

static int proc_is_root_path(const char *path) {
    if (!path) return 0;
    if (path[0] == '\0') return 1;
    return path[0] == '/' && path[1] == '\0';
}

static void *proc_alloc_handle(void *fs_data) {
    (void)fs_data;
    for (int i = 0; i < XCMD_VFS_PROC_HANDLE_MAX; i++) {
        if (!file_handle_pool[i].used) {
            file_handle_pool[i].used = 1;
            file_handle_pool[i].entry = NULL;
            file_handle_pool[i].offset = 0;
            return &file_handle_pool[i];
        }
    }
    return NULL;
}

static void proc_free_handle(void *fs_data, void *handle) {
    (void)fs_data;
    if (handle) {
        proc_file_handle_t *h = (proc_file_handle_t *)handle;
        h->used = 0;
        h->entry = NULL;
        h->offset = 0;
    }
}

static xcmd_proc_entry_t *proc_find(const char *name) {
    for (int i = 0; i < proc_count; i++) {
        if (proc_table[i] != NULL && proc_table[i]->name != NULL &&
            strcmp(proc_table[i]->name, name) == 0) {
            return proc_table[i];
        }
    }
    return NULL;
}

static int proc_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode) {
    const char *name;
    xcmd_proc_entry_t *entry;
    proc_file_handle_t *h;
    uint8_t write_flags;

    if (!file || !file->handle || !path) return -1;

    name = path;
    if (name[0] == '/') {
        name++;
    }
    entry = proc_find(name);
    if (!entry) return -1;

    write_flags = XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_APPEND |
                  XCMD_VFS_MODE_CREATE | XCMD_VFS_MODE_TRUNCATE;
    if ((mode & write_flags) != 0) {
        if ((entry->attr & XCMD_VFS_ATTR_READONLY) || !entry->ops ||
            !entry->ops->write) {
            return -1;
        }
    }

    h = (proc_file_handle_t *)file->handle;
    h->entry = entry;
    h->offset = 0;
    return 0;
}

static int proc_close(xcmd_vfs_file_t *file) {
    if (!file || !file->handle) return -1;
    ((proc_file_handle_t *)file->handle)->entry = NULL;
    return 0;
}

static int proc_seek(xcmd_vfs_file_t *file, uint32_t offset) {
    if (!file || !file->handle) return -1;
    ((proc_file_handle_t *)file->handle)->offset = offset;
    return 0;
}

static uint32_t proc_tell(xcmd_vfs_file_t *file) {
    if (!file || !file->handle) return 0;
    return ((proc_file_handle_t *)file->handle)->offset;
}

static int proc_read(xcmd_vfs_file_t *file, void *buf, uint32_t len) {
    proc_file_handle_t *h;
    int read_len;

    if (!file || !file->handle || !buf) return -1;
    h = (proc_file_handle_t *)file->handle;
    if (h->entry == NULL || h->entry->ops == NULL ||
        h->entry->ops->read == NULL) {
        return -1;
    }

    if (h->entry->ops->size != NULL) {
        uint32_t file_size = h->entry->ops->size(h->entry->user_data);
        uint32_t remaining;

        if (h->offset >= file_size) {
            return 0;
        }
        remaining = file_size - h->offset;
        if (len > remaining) {
            len = remaining;
        }
    }

    if (len == 0) return 0;

    read_len = h->entry->ops->read(h->entry->user_data, h->offset, buf, len);
    if (read_len <= 0) {
        return read_len;
    }
    if ((uint32_t)read_len > len) {
        read_len = (int)len;
    }
    h->offset += (uint32_t)read_len;
    return read_len;
}

static int proc_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len) {
    proc_file_handle_t *h;

    if (!file || !file->handle || !buf) return -1;
    h = (proc_file_handle_t *)file->handle;
    if (h->entry == NULL || h->entry->ops == NULL ||
        h->entry->ops->write == NULL) {
        return -1;
    }
    if (h->entry->attr & XCMD_VFS_ATTR_READONLY) {
        return -1;
    }
    return h->entry->ops->write(h->entry->user_data, buf, len);
}

static int proc_stat(void *fs_data, const char *path, xcmd_vfs_stat_t *st) {
    const char *name;
    xcmd_proc_entry_t *entry;

    (void)fs_data;
    if (!path || !st) return -1;
    memset(st, 0, sizeof(*st));

    name = path;
    if (name[0] == '/') {
        name++;
    }
    entry = proc_find(name);
    if (!entry) return -1;

    strncpy(st->name, entry->name, XCMD_VFS_NAME_MAX - 1);
    st->name[XCMD_VFS_NAME_MAX - 1] = '\0';
    if (entry->ops != NULL && entry->ops->size != NULL) {
        st->size = entry->ops->size(entry->user_data);
    } else {
        st->size = 0;
    }
    st->attr = entry->attr;
    return 0;
}

static void *proc_alloc_dir_handle(void *fs_data) {
    (void)fs_data;
    for (int i = 0; i < XCMD_VFS_PROC_HANDLE_MAX; i++) {
        if (!dir_handle_pool[i].used) {
            dir_handle_pool[i].used = 1;
            dir_handle_pool[i].index = 0;
            return &dir_handle_pool[i];
        }
    }
    return NULL;
}

static void proc_free_dir_handle(void *fs_data, void *handle) {
    (void)fs_data;
    if (handle) {
        proc_dir_handle_t *h = (proc_dir_handle_t *)handle;
        h->used = 0;
        h->index = 0;
    }
}

static int proc_opendir(xcmd_vfs_dir_t *dir, const char *path) {
    proc_dir_handle_t *h;

    if (!dir || !dir->handle) return -1;
    if (!proc_is_root_path(path)) return -1;
    h = (proc_dir_handle_t *)dir->handle;
    h->index = 0;
    return 0;
}

static int proc_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st) {
    proc_dir_handle_t *h;

    if (!dir || !st || !dir->handle) return -1;
    h = (proc_dir_handle_t *)dir->handle;

    while (h->index < proc_count) {
        xcmd_proc_entry_t *entry = proc_table[h->index++];
        if (entry == NULL || entry->name == NULL) continue;
        memset(st, 0, sizeof(*st));
        strncpy(st->name, entry->name, XCMD_VFS_NAME_MAX - 1);
        st->name[XCMD_VFS_NAME_MAX - 1] = '\0';
        if (entry->ops != NULL && entry->ops->size != NULL) {
            st->size = entry->ops->size(entry->user_data);
        } else {
            st->size = 0;
        }
        st->attr = entry->attr;
        return 0;
    }
    return -1;
}

static int proc_closedir(xcmd_vfs_dir_t *dir) {
    proc_dir_handle_t *h;

    if (!dir || !dir->handle) return -1;
    h = (proc_dir_handle_t *)dir->handle;
    h->used = 0;
    h->index = 0;
    return 0;
}

static const xcmd_vfs_ops_t proc_ops = {
    .mount = proc_mount,
    .unmount = proc_unmount,
    .alloc_handle = proc_alloc_handle,
    .free_handle = proc_free_handle,
    .alloc_dir_handle = proc_alloc_dir_handle,
    .free_dir_handle = proc_free_dir_handle,
    .open = proc_open,
    .close = proc_close,
    .read = proc_read,
    .write = proc_write,
    .seek = proc_seek,
    .tell = proc_tell,
    .stat = proc_stat,
    .mkdir = NULL,
    .rm = NULL,
    .rename = NULL,
    .opendir = proc_opendir,
    .readdir = proc_readdir,
    .closedir = proc_closedir,
    .getfree = NULL,
    .sync = NULL,
};

/* 公开 API */
int xcmd_vfs_proc_mount(xcmd_vfs_t *vfs, const char *mount_point) {
    return xcmd_vfs_mount(vfs, mount_point, &proc_ops, NULL, 0);
}

int xcmd_vfs_proc_register(xcmd_proc_entry_t *entry) {
    if (!entry || !entry->name || entry->name[0] == '\0' || !entry->ops) {
        return -1;
    }
    if (proc_find(entry->name) != NULL) return -1;
    if (proc_count >= XCMD_VFS_PROC_MAX) return -1;
    proc_table[proc_count++] = entry;
    return 0;
}

int xcmd_vfs_proc_unregister(const char *name) {
    if (!name) return -1;

    for (int i = 0; i < proc_count; i++) {
        if (proc_table[i] != NULL && proc_table[i]->name != NULL &&
            strcmp(proc_table[i]->name, name) == 0) {
            for (int j = i; j < proc_count - 1; j++) {
                proc_table[j] = proc_table[j + 1];
            }
            proc_count--;
            proc_table[proc_count] = NULL;
            return 0;
        }
    }
    return -1;
}

const xcmd_vfs_ops_t* xcmd_vfs_proc_get_ops(void) {
    return &proc_ops;
}

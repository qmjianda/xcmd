#include "xcmd_vfs.h"
#include <string.h>
#include "xcmd_printf.h"

#define VFS_MODE_ALL (XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE | \
                      XCMD_VFS_MODE_APPEND | XCMD_VFS_MODE_CREATE | \
                      XCMD_VFS_MODE_TRUNCATE)

#define VFS_FLAGS_ALL (XCMD_MOUNT_FLAG_RDONLY | XCMD_MOUNT_FLAG_REMOUNT | \
                       XCMD_MOUNT_FLAG_NOATIME)

#define VFS_MAX_COMPONENTS 32

static int vfs_resolve_path(xcmd_vfs_t *vfs, char *dest, const char *path,
                            size_t dest_size);

void xcmd_vfs_init(xcmd_vfs_t *vfs) {
    if (!vfs) return;
    memset(vfs, 0, sizeof(xcmd_vfs_t));
    vfs->cwd[0] = '/';
    vfs->cwd[1] = '\0';
}

static int vfs_mount_matches(const char *path, const char *mount_point) {
    size_t mp_len = strlen(mount_point);

    if (mp_len == 0) return 0;
    if (mp_len == 1 && mount_point[0] == '/') {
        return path[0] == '/';
    }
    if (strncmp(path, mount_point, mp_len) != 0) {
        return 0;
    }
    return path[mp_len] == '\0' || path[mp_len] == '/';
}

static xcmd_vfs_mount_t *vfs_find_mount(xcmd_vfs_t *vfs, const char *path) {
    xcmd_vfs_mount_t *best = NULL;
    size_t best_len = 0;

    if (!vfs || !path) return NULL;

    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        if (vfs->mounts[i].mounted) {
            size_t mp_len = strlen(vfs->mounts[i].mount_point);
            if (mp_len > best_len &&
                vfs_mount_matches(path, vfs->mounts[i].mount_point)) {
                best = &vfs->mounts[i];
                best_len = mp_len;
            }
        }
    }
    return best;
}

static int vfs_is_mount_root(xcmd_vfs_t *vfs, const char *abs_path) {
    if (!vfs || !abs_path) return 0;
    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        if (vfs->mounts[i].mounted &&
            strcmp(vfs->mounts[i].mount_point, abs_path) == 0) {
            return 1;
        }
    }
    return 0;
}

static int vfs_make_relative_path(char *dest, size_t dest_size,
                                  const char *mount_point,
                                  const char *full_path) {
    const char *rel;
    size_t len;
    size_t mp_len = strlen(mount_point);

    if (mp_len == 1 && mount_point[0] == '/') {
        rel = full_path;
    } else {
        rel = full_path + mp_len;
        if (*rel == '\0') {
            rel = "/";
        }
    }

    len = strlen(rel);
    if (len >= dest_size) {
        return -1;
    }
    memcpy(dest, rel, len + 1);
    return 0;
}

/* Resolve a path to a normalized absolute path. Returns -1 instead of
 * silently truncating or dropping components. */
static int vfs_resolve_path(xcmd_vfs_t *vfs, char *dest, const char *path,
                            size_t dest_size) {
    char temp[XCMD_VFS_PATH_MAX * 2];
    char *components[VFS_MAX_COMPONENTS];
    int comp_count = 0;
    size_t path_len;
    size_t pos;

    if (!vfs || !dest || !path || dest_size < 2 || path[0] == '\0') {
        return -1;
    }

    path_len = strlen(path);
    if (path[0] == '/') {
        if (path_len >= sizeof(temp)) {
            return -1;
        }
        memcpy(temp, path, path_len + 1);
    } else {
        size_t cwd_len = strlen(vfs->cwd);
        if (cwd_len == 0) {
            return -1;
        }
        if (cwd_len > 1 && vfs->cwd[cwd_len - 1] == '/') {
            cwd_len--;
        }
        if (cwd_len + 1 + path_len >= sizeof(temp)) {
            return -1;
        }
        memcpy(temp, vfs->cwd, cwd_len);
        temp[cwd_len] = '/';
        memcpy(temp + cwd_len + 1, path, path_len + 1);
    }

    {
        char *p = temp;
        while (*p) {
            char *start;
            size_t len;

            while (*p == '/') p++;
            if (!*p) break;

            start = p;
            while (*p && *p != '/') p++;
            if (*p == '/') {
                *p = '\0';
                p++;
            }

            len = strlen(start);
            if (len == 1 && start[0] == '.') {
                continue;
            }
            if (len == 2 && start[0] == '.' && start[1] == '.') {
                if (comp_count > 0) {
                    comp_count--;
                }
                continue;
            }
            if (comp_count >= VFS_MAX_COMPONENTS) {
                return -1;
            }
            components[comp_count++] = start;
        }
    }

    pos = 0;
    dest[pos++] = '/';
    for (int i = 0; i < comp_count; i++) {
        size_t len = strlen(components[i]);
        size_t need = (pos > 1 ? 1 : 0) + len;

        if (pos + need + 1 > dest_size) {
            return -1;
        }
        if (pos > 1) {
            dest[pos++] = '/';
        }
        memcpy(dest + pos, components[i], len);
        pos += len;
    }
    dest[pos] = '\0';
    return 0;
}

int xcmd_vfs_mount(xcmd_vfs_t *vfs, const char *mount_point,
                   const xcmd_vfs_ops_t *ops, void *fs_data, uint8_t flags) {
    char abs_mp[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *existing = NULL;
    xcmd_vfs_mount_t *free_slot = NULL;
    uint8_t stored_flags;

    if (!vfs || !mount_point || !ops) {
        return -1;
    }
    if (mount_point[0] != '/') {
        return -1;
    }
    if ((flags & ~VFS_FLAGS_ALL) != 0) {
        return -1;
    }
    if (vfs_resolve_path(vfs, abs_mp, mount_point, sizeof(abs_mp)) != 0) {
        return -1;
    }

    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        if (vfs->mounts[i].mounted) {
            if (strcmp(vfs->mounts[i].mount_point, abs_mp) == 0) {
                existing = &vfs->mounts[i];
                break;
            }
        } else if (!free_slot) {
            free_slot = &vfs->mounts[i];
        }
    }

    stored_flags = (uint8_t)(flags & (uint8_t)~XCMD_MOUNT_FLAG_REMOUNT);

    if (existing) {
        if (!(flags & XCMD_MOUNT_FLAG_REMOUNT)) {
            return -1;
        }

        /* Remounting the same backend instance only updates flags. */
        if (existing->ops == ops && existing->fs_data == fs_data) {
            existing->flags = stored_flags;
            return 0;
        }

        /* Bring up the new backend first so a failed remount leaves the
         * previous mount intact. */
        if (ops->mount && ops->mount(fs_data) != 0) {
            return -1;
        }
        if (existing->ops && existing->ops->unmount) {
            existing->ops->unmount(existing->fs_data);
        }
        strncpy(existing->mount_point, abs_mp,
                sizeof(existing->mount_point) - 1);
        existing->mount_point[sizeof(existing->mount_point) - 1] = '\0';
        existing->ops = ops;
        existing->fs_data = fs_data;
        existing->mounted = 1;
        existing->flags = stored_flags;
        return 0;
    }

    if (!free_slot) {
        return -1;
    }

    {
        int created = 0;
        if (strcmp(abs_mp, "/") != 0) {
            xcmd_vfs_stat_t st;
            if (xcmd_vfs_stat(vfs, abs_mp, &st) != 0) {
                if (xcmd_vfs_mkdir(vfs, abs_mp) != 0) {
                    /* Allow standalone pseudo filesystems (e.g. /dev, /proc)
                     * when there is no parent mount to create the directory. */
                    if (vfs_find_mount(vfs, abs_mp) != NULL) {
                        return -1;
                    }
                } else {
                    created = 1;
                }
            } else if (!(st.attr & XCMD_VFS_ATTR_DIRECTORY)) {
                return -1;
            }
        }

        if (ops->mount && ops->mount(fs_data) != 0) {
            if (created) {
                (void)xcmd_vfs_rm(vfs, abs_mp);
            }
            return -1;
        }
    }

    memset(free_slot, 0, sizeof(*free_slot));
    strncpy(free_slot->mount_point, abs_mp,
            sizeof(free_slot->mount_point) - 1);
    free_slot->mount_point[sizeof(free_slot->mount_point) - 1] = '\0';
    free_slot->ops = ops;
    free_slot->fs_data = fs_data;
    free_slot->mounted = 1;
    free_slot->flags = stored_flags;
    vfs->mount_count++;
    return 0;
}

int xcmd_vfs_umount(xcmd_vfs_t *vfs, const char *mount_point, uint8_t flags) {
    char abs_mp[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt = NULL;

    (void)flags;
    if (!vfs || !mount_point) return -1;
    if (mount_point[0] != '/') return -1;
    if (vfs_resolve_path(vfs, abs_mp, mount_point, sizeof(abs_mp)) != 0) {
        return -1;
    }

    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        if (vfs->mounts[i].mounted &&
            strcmp(vfs->mounts[i].mount_point, abs_mp) == 0) {
            mnt = &vfs->mounts[i];
            break;
        }
    }
    if (!mnt) {
        return -1;
    }

    /* Refuse to unmount a filesystem that still has open files. */
    for (int i = 0; i < XCMD_VFS_MAX_OPEN_FILES; i++) {
        if (vfs->files[i].is_open &&
            vfs_find_mount(vfs, vfs->files[i].path) == mnt) {
            return -1;
        }
    }

    /* Refuse to unmount a parent while a child mount still lives on it. */
    for (int i = 0; i < XCMD_VFS_MAX_MOUNTS; i++) {
        if (vfs->mounts[i].mounted && &vfs->mounts[i] != mnt &&
            vfs_mount_matches(vfs->mounts[i].mount_point,
                              mnt->mount_point)) {
            return -1;
        }
    }

    if (mnt->ops && mnt->ops->unmount) {
        mnt->ops->unmount(mnt->fs_data);
    }

    if (vfs_mount_matches(vfs->cwd, mnt->mount_point)) {
        vfs->cwd[0] = '/';
        vfs->cwd[1] = '\0';
    }

    memset(mnt, 0, sizeof(*mnt));
    if (vfs->mount_count > 0) {
        vfs->mount_count--;
    }
    return 0;
}

xcmd_vfs_file_t* xcmd_vfs_open(xcmd_vfs_t *vfs, const char *path, uint8_t mode) {
    char abs_path[XCMD_VFS_PATH_MAX];
    char rel_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!vfs || !path) return NULL;
    if ((mode & (uint8_t)~VFS_MODE_ALL) != 0) return NULL;
    if (!(mode & (XCMD_VFS_MODE_READ | XCMD_VFS_MODE_WRITE))) return NULL;
    if ((mode & (XCMD_VFS_MODE_TRUNCATE | XCMD_VFS_MODE_APPEND)) &&
        !(mode & XCMD_VFS_MODE_WRITE)) {
        return NULL;
    }

    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return NULL;
    }

    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt || !mnt->ops || !mnt->ops->open || !mnt->ops->alloc_handle) {
        return NULL;
    }

    if ((mnt->flags & XCMD_MOUNT_FLAG_RDONLY) &&
        (mode & (XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_APPEND |
                 XCMD_VFS_MODE_CREATE | XCMD_VFS_MODE_TRUNCATE))) {
        return NULL;
    }

    if (vfs_make_relative_path(rel_path, sizeof(rel_path),
                               mnt->mount_point, abs_path) != 0) {
        return NULL;
    }

    for (int i = 0; i < XCMD_VFS_MAX_OPEN_FILES; i++) {
        if (!vfs->files[i].is_open) {
            xcmd_vfs_file_t *file = &vfs->files[i];
            void *handle = mnt->ops->alloc_handle(mnt->fs_data);

            if (!handle) {
                return NULL;
            }

            memset(file, 0, sizeof(*file));
            file->ops = mnt->ops;
            file->fs_data = mnt->fs_data;
            file->handle = handle;

            if (mnt->ops->open(file, rel_path, mode) != 0) {
                if (mnt->ops->free_handle) {
                    mnt->ops->free_handle(mnt->fs_data, handle);
                }
                memset(file, 0, sizeof(*file));
                return NULL;
            }

            file->mode = mode;
            file->is_open = 1;
            strncpy(file->path, abs_path, sizeof(file->path) - 1);
            file->path[sizeof(file->path) - 1] = '\0';
            return file;
        }
    }
    return NULL;
}

int xcmd_vfs_close(xcmd_vfs_file_t *file) {
    int ret = 0;

    if (!file || !file->is_open || !file->ops) return -1;
    if (file->ops->close) {
        ret = file->ops->close(file);
    }
    if (file->ops->free_handle) {
        file->ops->free_handle(file->fs_data, file->handle);
    }
    memset(file, 0, sizeof(*file));
    return ret;
}

int xcmd_vfs_read(xcmd_vfs_file_t *file, void *buf, uint32_t len) {
    if (!file || !file->is_open || !buf || !file->ops || !file->ops->read) {
        return -1;
    }
    return file->ops->read(file, buf, len);
}

int xcmd_vfs_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len) {
    if (!file || !file->is_open || !buf || !file->ops || !file->ops->write) {
        return -1;
    }
    return file->ops->write(file, buf, len);
}

int xcmd_vfs_seek(xcmd_vfs_file_t *file, uint32_t offset) {
    if (!file || !file->is_open || !file->ops || !file->ops->seek) {
        return -1;
    }
    return file->ops->seek(file, offset);
}

uint32_t xcmd_vfs_tell(xcmd_vfs_file_t *file) {
    if (!file || !file->is_open || !file->ops || !file->ops->tell) {
        return 0;
    }
    return file->ops->tell(file);
}

int xcmd_vfs_sync(xcmd_vfs_file_t *file) {
    if (!file || !file->is_open || !file->ops) {
        return -1;
    }
    if (!file->ops->sync) {
        return 0;
    }
    return file->ops->sync(file);
}

int xcmd_vfs_stat(xcmd_vfs_t *vfs, const char *path, xcmd_vfs_stat_t *st) {
    char abs_path[XCMD_VFS_PATH_MAX];
    char rel_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!vfs || !path || !st) return -1;
    memset(st, 0, sizeof(*st));
    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return -1;
    }
    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt || !mnt->ops || !mnt->ops->stat) return -1;
    if (vfs_make_relative_path(rel_path, sizeof(rel_path),
                               mnt->mount_point, abs_path) != 0) {
        return -1;
    }
    return mnt->ops->stat(mnt->fs_data, rel_path, st);
}

int xcmd_vfs_mkdir(xcmd_vfs_t *vfs, const char *path) {
    char abs_path[XCMD_VFS_PATH_MAX];
    char rel_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!vfs || !path) return -1;
    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return -1;
    }
    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt || !mnt->ops || !mnt->ops->mkdir) return -1;
    if (mnt->flags & XCMD_MOUNT_FLAG_RDONLY) return -1;
    if (vfs_make_relative_path(rel_path, sizeof(rel_path),
                               mnt->mount_point, abs_path) != 0) {
        return -1;
    }
    return mnt->ops->mkdir(mnt->fs_data, rel_path);
}

int xcmd_vfs_rm(xcmd_vfs_t *vfs, const char *path) {
    char abs_path[XCMD_VFS_PATH_MAX];
    char rel_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!vfs || !path) return -1;
    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return -1;
    }
    if (vfs_is_mount_root(vfs, abs_path)) return -1;
    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt || !mnt->ops || !mnt->ops->rm) return -1;
    if (mnt->flags & XCMD_MOUNT_FLAG_RDONLY) return -1;
    if (vfs_make_relative_path(rel_path, sizeof(rel_path),
                               mnt->mount_point, abs_path) != 0) {
        return -1;
    }
    return mnt->ops->rm(mnt->fs_data, rel_path);
}

static int vfs_rm_recursive(xcmd_vfs_t *vfs, const char *abs_path, int depth) {
    xcmd_vfs_stat_t st;
    xcmd_vfs_dir_t dir;

    if (!vfs || !abs_path || depth > 8) return -1;
    if (vfs_is_mount_root(vfs, abs_path)) return -1;

    if (xcmd_vfs_stat(vfs, abs_path, &st) != 0) {
        return xcmd_vfs_rm(vfs, abs_path);
    }

    if (!(st.attr & XCMD_VFS_ATTR_DIRECTORY)) {
        return xcmd_vfs_rm(vfs, abs_path);
    }

    if (xcmd_vfs_opendir(&dir, vfs, abs_path) != 0) {
        return -1;
    }

    while (xcmd_vfs_readdir(&dir, &st) == 0) {
        char child[XCMD_VFS_PATH_MAX];
        int n;

        if (!st.name[0] || strcmp(st.name, ".") == 0 ||
            strcmp(st.name, "..") == 0) {
            continue;
        }

        n = xcmd_snprintf(child, sizeof(child), "%s%s%s", abs_path,
                     strcmp(abs_path, "/") == 0 ? "" : "/", st.name);
        if (n < 0 || (size_t)n >= sizeof(child) ||
            vfs_rm_recursive(vfs, child, depth + 1) != 0) {
            xcmd_vfs_closedir(&dir);
            return -1;
        }
    }

    xcmd_vfs_closedir(&dir);
    return xcmd_vfs_rm(vfs, abs_path);
}

int xcmd_vfs_rm_r(xcmd_vfs_t *vfs, const char *path) {
    char abs_path[XCMD_VFS_PATH_MAX];

    if (!vfs || !path) return -1;
    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return -1;
    }
    if (strcmp(abs_path, "/") == 0) {
        return -1;
    }
    if (vfs_is_mount_root(vfs, abs_path)) {
        return -1;
    }
    return vfs_rm_recursive(vfs, abs_path, 0);
}

int xcmd_vfs_rename(xcmd_vfs_t *vfs, const char *old_path, const char *new_path) {
    char abs_old[XCMD_VFS_PATH_MAX];
    char abs_new[XCMD_VFS_PATH_MAX];
    char rel_old[XCMD_VFS_PATH_MAX];
    char rel_new[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt_old;
    xcmd_vfs_mount_t *mnt_new;

    if (!vfs || !old_path || !new_path) return -1;
    if (vfs_resolve_path(vfs, abs_old, old_path, sizeof(abs_old)) != 0) {
        return -1;
    }
    if (vfs_resolve_path(vfs, abs_new, new_path, sizeof(abs_new)) != 0) {
        return -1;
    }
    if (vfs_is_mount_root(vfs, abs_old) ||
        vfs_is_mount_root(vfs, abs_new)) {
        return -1;
    }

    mnt_old = vfs_find_mount(vfs, abs_old);
    mnt_new = vfs_find_mount(vfs, abs_new);
    if (!mnt_old || !mnt_new || mnt_old != mnt_new ||
        !mnt_old->ops || !mnt_old->ops->rename) {
        return -1;
    }
    if (mnt_old->flags & XCMD_MOUNT_FLAG_RDONLY) return -1;

    if (vfs_make_relative_path(rel_old, sizeof(rel_old),
                               mnt_old->mount_point, abs_old) != 0 ||
        vfs_make_relative_path(rel_new, sizeof(rel_new),
                               mnt_new->mount_point, abs_new) != 0) {
        return -1;
    }

    return mnt_old->ops->rename(mnt_old->fs_data, rel_old, rel_new);
}

int xcmd_vfs_opendir(xcmd_vfs_dir_t *dir, xcmd_vfs_t *vfs, const char *path) {
    char abs_path[XCMD_VFS_PATH_MAX];
    char rel_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!dir || !vfs || !path) return -1;
    memset(dir, 0, sizeof(xcmd_vfs_dir_t));

    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return -1;
    }
    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt || !mnt->ops || !mnt->ops->opendir ||
        !mnt->ops->alloc_dir_handle) {
        return -1;
    }
    if (vfs_make_relative_path(rel_path, sizeof(rel_path),
                               mnt->mount_point, abs_path) != 0) {
        return -1;
    }

    dir->vfs = vfs;
    dir->ops = mnt->ops;
    dir->fs_data = mnt->fs_data;
    strncpy(dir->path, abs_path, sizeof(dir->path) - 1);
    dir->path[sizeof(dir->path) - 1] = '\0';

    dir->handle = mnt->ops->alloc_dir_handle(mnt->fs_data);
    if (!dir->handle) {
        memset(dir, 0, sizeof(*dir));
        return -1;
    }

    if (mnt->ops->opendir(dir, rel_path) != 0) {
        if (mnt->ops->free_dir_handle) {
            mnt->ops->free_dir_handle(mnt->fs_data, dir->handle);
        }
        memset(dir, 0, sizeof(*dir));
        return -1;
    }

    return 0;
}

int xcmd_vfs_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st) {
    if (!dir || !st) return -1;
    memset(st, 0, sizeof(*st));
    if (!dir->vfs || !dir->ops || !dir->ops->readdir) return -1;
    return dir->ops->readdir(dir, st);
}

int xcmd_vfs_closedir(xcmd_vfs_dir_t *dir) {
    int ret = 0;

    if (!dir) return -1;
    if (!dir->vfs || !dir->ops) return -1;

    if (dir->ops->closedir) {
        ret = dir->ops->closedir(dir);
    }
    if (dir->ops->free_dir_handle) {
        dir->ops->free_dir_handle(dir->fs_data, dir->handle);
    }
    memset(dir, 0, sizeof(*dir));
    return ret;
}

uint32_t xcmd_vfs_getfree(xcmd_vfs_t *vfs, const char *path) {
    char abs_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!vfs || !path) return 0;
    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return 0;
    }
    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt || !mnt->ops || !mnt->ops->getfree) return 0;
    return mnt->ops->getfree(mnt->fs_data);
}

int xcmd_vfs_chdir(xcmd_vfs_t *vfs, const char *path) {
    char abs_path[XCMD_VFS_PATH_MAX];
    xcmd_vfs_mount_t *mnt;

    if (!vfs || !path) return -1;
    if (vfs_resolve_path(vfs, abs_path, path, sizeof(abs_path)) != 0) {
        return -1;
    }
    mnt = vfs_find_mount(vfs, abs_path);
    if (!mnt) return -1;

    if (strcmp(abs_path, mnt->mount_point) != 0) {
        xcmd_vfs_stat_t st;
        if (xcmd_vfs_stat(vfs, abs_path, &st) != 0) {
            return -1;
        }
        if (!(st.attr & XCMD_VFS_ATTR_DIRECTORY)) {
            return -1;
        }
    }

    strncpy(vfs->cwd, abs_path, sizeof(vfs->cwd) - 1);
    vfs->cwd[sizeof(vfs->cwd) - 1] = '\0';
    return 0;
}

const char* xcmd_vfs_getcwd(xcmd_vfs_t *vfs) {
    return vfs ? vfs->cwd : "/";
}

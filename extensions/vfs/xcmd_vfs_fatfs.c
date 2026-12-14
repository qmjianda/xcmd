#include "xcmd_vfs_fatfs.h"
#include "diskio.h"
#include <string.h>
#include "xcmd_printf.h"

#define FATFS_PATH_BUF_SIZE (XCMD_VFS_PATH_MAX + 32)

static int fatfs_make_path(char *dest, size_t dest_size,
                           const char *path, const char *drive_path) {
    int n;

    if (!dest || dest_size == 0 || !path || !drive_path) {
        return -1;
    }
    if (path[0] == '/') {
        n = xcmd_snprintf(dest, dest_size, "%s%s", drive_path, path);
    } else {
        n = xcmd_snprintf(dest, dest_size, "%s/%s", drive_path, path);
    }
    return (n < 0 || (size_t)n >= dest_size) ? -1 : 0;
}

static void *fatfs_alloc_handle(void *fs_data) {
    xcmd_vfs_fatfs_t *vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (!vfs) return NULL;
    for (int i = 0; i < XCMD_VFS_MAX_OPEN_FILES; i++) {
        if (!vfs->handle_used[i]) {
            vfs->handle_used[i] = 1;
            return &vfs->handles[i];
        }
    }
    return NULL;
}

static void fatfs_free_handle(void *fs_data, void *handle) {
    xcmd_vfs_fatfs_t *vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (!vfs || !handle) return;
    for (int i = 0; i < XCMD_VFS_MAX_OPEN_FILES; i++) {
        if (&vfs->handles[i] == handle) {
            vfs->handle_used[i] = 0;
            return;
        }
    }
}

static void *fatfs_alloc_dir_handle(void *fs_data) {
    xcmd_vfs_fatfs_t *vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (!vfs) return NULL;
    for (int i = 0; i < XCMD_VFS_MAX_OPEN_FILES; i++) {
        if (!vfs->dir_used[i]) {
            vfs->dir_used[i] = 1;
            return &vfs->dir_handles[i];
        }
    }
    return NULL;
}

static void fatfs_free_dir_handle(void *fs_data, void *handle) {
    xcmd_vfs_fatfs_t *vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (!vfs || !handle) return;
    for (int i = 0; i < XCMD_VFS_MAX_OPEN_FILES; i++) {
        if (&vfs->dir_handles[i] == handle) {
            vfs->dir_used[i] = 0;
            return;
        }
    }
}

static int fatfs_mount(void *fs_data) {
    xcmd_vfs_fatfs_t *vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (!vfs || !vfs->drive_path) return -1;
    return f_mount(&vfs->fs, vfs->drive_path, 1) == FR_OK ? 0 : -1;
}

static int fatfs_unmount(void *fs_data) {
    xcmd_vfs_fatfs_t *vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (!vfs || !vfs->drive_path) return -1;
    return f_mount(NULL, vfs->drive_path, 0) == FR_OK ? 0 : -1;
}

static BYTE fatfs_mode_to_fatfs(uint8_t mode) {
    BYTE res = 0;

    if (mode & XCMD_VFS_MODE_READ) {
        res |= FA_READ;
    }
    if (mode & XCMD_VFS_MODE_WRITE) {
        res |= FA_WRITE;
    }

    if (mode & XCMD_VFS_MODE_TRUNCATE) {
        res |= FA_CREATE_ALWAYS;
    } else if (mode & XCMD_VFS_MODE_CREATE) {
        res |= FA_OPEN_ALWAYS;
    } else {
        res |= FA_OPEN_EXISTING;
    }

    if ((mode & XCMD_VFS_MODE_APPEND) &&
        !(mode & XCMD_VFS_MODE_TRUNCATE)) {
        /* FA_OPEN_APPEND includes FA_OPEN_ALWAYS, so it also creates the
         * file when CREATE is not specified (matching POSIX append). */
        res &= (BYTE)~(FA_CREATE_ALWAYS | FA_CREATE_NEW | FA_OPEN_ALWAYS);
        res |= FA_OPEN_APPEND;
    }
    return res;
}

static int fatfs_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode) {
    xcmd_vfs_fatfs_t *vfs;
    char fatfs_path[FATFS_PATH_BUF_SIZE];
    FIL *fp;

    if (!file || !file->fs_data || !file->handle || !path) return -1;

    vfs = (xcmd_vfs_fatfs_t *)file->fs_data;
    if (fatfs_make_path(fatfs_path, sizeof(fatfs_path), path,
                        vfs->drive_path) != 0) {
        return -1;
    }

    fp = (FIL *)file->handle;
    return f_open(fp, fatfs_path, fatfs_mode_to_fatfs(mode)) == FR_OK ? 0 : -1;
}

static int fatfs_close(xcmd_vfs_file_t *file) {
    if (!file || !file->handle) return -1;
    return f_close((FIL *)file->handle) == FR_OK ? 0 : -1;
}

static int fatfs_read(xcmd_vfs_file_t *file, void *buf, uint32_t len) {
    FIL *fp;
    UINT br;
    FRESULT res;

    if (!file || !buf || !file->handle) return -1;
    fp = (FIL *)file->handle;
    res = f_read(fp, buf, len, &br);
    return (res == FR_OK) ? (int)br : -1;
}

static int fatfs_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len) {
    FIL *fp;
    UINT bw;
    FRESULT res;

    if (!file || !buf || !file->handle) return -1;
    fp = (FIL *)file->handle;
    res = f_write(fp, buf, len, &bw);
    return (res == FR_OK) ? (int)bw : -1;
}

static int fatfs_seek(xcmd_vfs_file_t *file, uint32_t offset) {
    if (!file || !file->handle) return -1;
    return f_lseek((FIL *)file->handle, offset) == FR_OK ? 0 : -1;
}

static uint32_t fatfs_tell(xcmd_vfs_file_t *file) {
    if (!file || !file->handle) return 0;
    return (uint32_t)f_tell((FIL *)file->handle);
}

static int fatfs_sync(xcmd_vfs_file_t *file) {
    if (!file || !file->handle) return -1;
    return f_sync((FIL *)file->handle) == FR_OK ? 0 : -1;
}

static void fatfs_fill_stat(const FILINFO *fno, xcmd_vfs_stat_t *st) {
    strncpy(st->name, fno->fname, XCMD_VFS_NAME_MAX - 1);
    st->name[XCMD_VFS_NAME_MAX - 1] = '\0';
    st->size = (uint32_t)fno->fsize;
    st->attr = 0;
    if (fno->fattrib & AM_DIR) st->attr |= XCMD_VFS_ATTR_DIRECTORY;
    if (fno->fattrib & AM_RDO) st->attr |= XCMD_VFS_ATTR_READONLY;
    if (fno->fattrib & AM_HID) st->attr |= XCMD_VFS_ATTR_HIDDEN;
    if (fno->fattrib & AM_SYS) st->attr |= XCMD_VFS_ATTR_SYSTEM;
}

static int fatfs_stat(void *fs_data, const char *path, xcmd_vfs_stat_t *st) {
    xcmd_vfs_fatfs_t *vfs;
    char fatfs_path[FATFS_PATH_BUF_SIZE];
    FILINFO fno;
    FRESULT res;

    if (!fs_data || !path || !st) return -1;
    vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (fatfs_make_path(fatfs_path, sizeof(fatfs_path), path,
                        vfs->drive_path) != 0) {
        return -1;
    }

    res = f_stat(fatfs_path, &fno);
    if (res != FR_OK) return -1;
    fatfs_fill_stat(&fno, st);
    return 0;
}

static int fatfs_mkdir(void *fs_data, const char *path) {
    xcmd_vfs_fatfs_t *vfs;
    char fatfs_path[FATFS_PATH_BUF_SIZE];

    if (!fs_data || !path) return -1;
    vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (fatfs_make_path(fatfs_path, sizeof(fatfs_path), path,
                        vfs->drive_path) != 0) {
        return -1;
    }
    return f_mkdir(fatfs_path) == FR_OK ? 0 : -1;
}

static int fatfs_rm(void *fs_data, const char *path) {
    xcmd_vfs_fatfs_t *vfs;
    char fatfs_path[FATFS_PATH_BUF_SIZE];

    if (!fs_data || !path) return -1;
    vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (fatfs_make_path(fatfs_path, sizeof(fatfs_path), path,
                        vfs->drive_path) != 0) {
        return -1;
    }
    return f_unlink(fatfs_path) == FR_OK ? 0 : -1;
}

static int fatfs_rename(void *fs_data, const char *old_path,
                        const char *new_path) {
    xcmd_vfs_fatfs_t *vfs;
    char fatfs_old_path[FATFS_PATH_BUF_SIZE];
    char fatfs_new_path[FATFS_PATH_BUF_SIZE];

    if (!fs_data || !old_path || !new_path) return -1;
    vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (fatfs_make_path(fatfs_old_path, sizeof(fatfs_old_path), old_path,
                        vfs->drive_path) != 0 ||
        fatfs_make_path(fatfs_new_path, sizeof(fatfs_new_path), new_path,
                        vfs->drive_path) != 0) {
        return -1;
    }
    return f_rename(fatfs_old_path, fatfs_new_path) == FR_OK ? 0 : -1;
}

static int fatfs_opendir(xcmd_vfs_dir_t *dir, const char *path) {
    xcmd_vfs_fatfs_t *vfs;
    char fatfs_path[FATFS_PATH_BUF_SIZE];

    if (!dir || !dir->fs_data || !dir->handle || !path) return -1;
    vfs = (xcmd_vfs_fatfs_t *)dir->fs_data;
    if (fatfs_make_path(fatfs_path, sizeof(fatfs_path), path,
                        vfs->drive_path) != 0) {
        return -1;
    }
    return f_opendir((DIR *)dir->handle, fatfs_path) == FR_OK ? 0 : -1;
}

static int fatfs_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st) {
    FILINFO fno;
    FRESULT res;

    if (!dir || !st || !dir->handle) return -1;
    res = f_readdir((DIR *)dir->handle, &fno);
    if (res != FR_OK || fno.fname[0] == 0) return -1;
    fatfs_fill_stat(&fno, st);
    return 0;
}

static int fatfs_closedir(xcmd_vfs_dir_t *dir) {
    if (!dir || !dir->handle) return -1;
    return f_closedir((DIR *)dir->handle) == FR_OK ? 0 : -1;
}

static uint32_t fatfs_getfree(void *fs_data) {
    xcmd_vfs_fatfs_t *vfs;
    FATFS *fs;
    DWORD fre_clust;
    uint32_t sector_size;
    uint64_t bytes;

    if (!fs_data) return 0;
    vfs = (xcmd_vfs_fatfs_t *)fs_data;
    if (f_getfree(vfs->drive_path, &fre_clust, &fs) != FR_OK || !fs) {
        return 0;
    }
#if FF_MAX_SS != FF_MIN_SS
    sector_size = fs->ssize;
#else
    sector_size = FF_MAX_SS;
#endif
    bytes = (uint64_t)fre_clust * (uint64_t)fs->csize *
            (uint64_t)sector_size;
    if (bytes > 0xFFFFFFFFu) {
        return 0xFFFFFFFFu;
    }
    return (uint32_t)bytes;
}

const xcmd_vfs_ops_t xcmd_vfs_fatfs_ops = {
    .mount = fatfs_mount,
    .unmount = fatfs_unmount,
    .alloc_handle = fatfs_alloc_handle,
    .free_handle = fatfs_free_handle,
    .alloc_dir_handle = fatfs_alloc_dir_handle,
    .free_dir_handle = fatfs_free_dir_handle,
    .open = fatfs_open,
    .close = fatfs_close,
    .read = fatfs_read,
    .write = fatfs_write,
    .seek = fatfs_seek,
    .tell = fatfs_tell,
    .stat = fatfs_stat,
    .mkdir = fatfs_mkdir,
    .rm = fatfs_rm,
    .rename = fatfs_rename,
    .opendir = fatfs_opendir,
    .readdir = fatfs_readdir,
    .closedir = fatfs_closedir,
    .getfree = fatfs_getfree,
    .sync = fatfs_sync,
};

int xcmd_vfs_fatfs_init(xcmd_vfs_fatfs_t *vfs, const char *drive_path) {
    if (!vfs || !drive_path || drive_path[0] == '\0') return -1;
    memset(vfs, 0, sizeof(xcmd_vfs_fatfs_t));
    vfs->drive_path = drive_path;
    return 0;
}

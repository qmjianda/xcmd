/**
 * @file xcmd_vfs.h
 * @brief Virtual File System - unified interface for file operations
 * 
 * Design goals:
 * - Zero dynamic memory allocation
 * - Support multiple filesystem backends (FatFS, RAM, etc.)
 * - Standard POSIX-like API abstraction
 */
#ifndef XCMD_VFS_H
#define XCMD_VFS_H

#include <stdint.h>
#include <stddef.h>

/* Include the same user configuration entry as the core headers so that
 * XCMD_VFS_* options can be placed in xcmd_confg.h (or set with
 * -DXCMD_CONFG_FILE='"xcmd_confg.h"'). */
#ifdef XCMD_CONFG_FILE
#include XCMD_CONFG_FILE
#elif defined(__has_include)
#  if __has_include("xcmd_confg.h")
#    include "xcmd_confg.h"
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Configuration
 *============================================================================*/

#ifndef XCMD_VFS_MAX_MOUNTS
#define XCMD_VFS_MAX_MOUNTS      4
#endif

#ifndef XCMD_VFS_MAX_SESSIONS
#define XCMD_VFS_MAX_SESSIONS    4
#endif

#ifndef XCMD_VFS_MAX_OPEN_FILES
#define XCMD_VFS_MAX_OPEN_FILES  8
#endif

#ifndef XCMD_VFS_PATH_MAX
#define XCMD_VFS_PATH_MAX        128
#endif

/* A single name cannot be longer than a full path. Keeping this aligned with
 * XCMD_VFS_PATH_MAX avoids truncating valid long file names returned by
 * backends such as FatFS with LFN enabled. */
#ifndef XCMD_VFS_NAME_MAX
#define XCMD_VFS_NAME_MAX        XCMD_VFS_PATH_MAX
#endif

#ifndef XCMD_VFS_MAX_BACKENDS
#define XCMD_VFS_MAX_BACKENDS    4
#endif

#ifndef XCMD_VFS_BACKEND_NAME_MAX
#define XCMD_VFS_BACKEND_NAME_MAX 16
#endif

/* Optional VFS features. Defaults favor small device-debug builds. */
#ifndef XCMD_ENABLE_VFS_COMPLETE
#define XCMD_ENABLE_VFS_COMPLETE 1
#endif

#ifndef XCMD_VFS_COMPLETE_MAX
#define XCMD_VFS_COMPLETE_MAX    4
#endif

#ifndef XCMD_VFS_COMPLETE_BUF_LEN
#define XCMD_VFS_COMPLETE_BUF_LEN 64
#endif

/* Command groups registered by xcmd_vfs_register_cmds(). */
#ifndef XCMD_ENABLE_VFS_CMD_BASIC
#define XCMD_ENABLE_VFS_CMD_BASIC 1
#endif

#ifndef XCMD_ENABLE_VFS_CMD_MODIFY
#define XCMD_ENABLE_VFS_CMD_MODIFY 1
#endif

#ifndef XCMD_ENABLE_VFS_CMD_COPY
#define XCMD_ENABLE_VFS_CMD_COPY  0
#endif

/*============================================================================
 * Types
 *============================================================================*/

typedef struct xcmd_vfs xcmd_vfs_t;
typedef struct xcmd_vfs_file xcmd_vfs_file_t;
typedef struct xcmd_vfs_ops xcmd_vfs_ops_t;

/* File modes */
#define XCMD_VFS_MODE_READ        (1 << 0)
#define XCMD_VFS_MODE_WRITE       (1 << 1)
#define XCMD_VFS_MODE_APPEND      (1 << 2)
#define XCMD_VFS_MODE_CREATE      (1 << 3)
#define XCMD_VFS_MODE_TRUNCATE    (1 << 4)

/* Mount flags */
#define XCMD_MOUNT_FLAG_RDONLY    (1 << 0)
#define XCMD_MOUNT_FLAG_REMOUNT   (1 << 1)
#define XCMD_MOUNT_FLAG_NOATIME   (1 << 2)

/* File attributes */
#define XCMD_VFS_ATTR_DIRECTORY   (1 << 0)
#define XCMD_VFS_ATTR_READONLY   (1 << 1)
#define XCMD_VFS_ATTR_HIDDEN     (1 << 2)
#define XCMD_VFS_ATTR_SYSTEM     (1 << 3)

typedef struct {
    char name[XCMD_VFS_NAME_MAX];
    uint32_t size;
    uint16_t attr;
    uint16_t flags;
    void *backend_data;
} xcmd_vfs_stat_t;

typedef struct {
    char path[XCMD_VFS_PATH_MAX];
    const struct xcmd_vfs_ops *ops;
    void *fs_data;
    void *handle;
    struct xcmd_vfs *vfs;
} xcmd_vfs_dir_t;

/* Backend operations */
struct xcmd_vfs_ops {
    int (*mount)(void *fs_data);
    int (*unmount)(void *fs_data);

    void *(*alloc_handle)(void *fs_data);
    void (*free_handle)(void *fs_data, void *handle);

    void *(*alloc_dir_handle)(void *fs_data);
    void (*free_dir_handle)(void *fs_data, void *handle);

    int (*open)(xcmd_vfs_file_t *file, const char *path, uint8_t mode);
    int (*close)(xcmd_vfs_file_t *file);
    int (*read)(xcmd_vfs_file_t *file, void *buf, uint32_t len);
    int (*write)(xcmd_vfs_file_t *file, const void *buf, uint32_t len);
    int (*seek)(xcmd_vfs_file_t *file, uint32_t offset);
    uint32_t (*tell)(xcmd_vfs_file_t *file);

    int (*stat)(void *fs_data, const char *path, xcmd_vfs_stat_t *st);
    int (*mkdir)(void *fs_data, const char *path);
    int (*rm)(void *fs_data, const char *path);
    int (*rename)(void *fs_data, const char *old_path, const char *new_path);

    int (*opendir)(xcmd_vfs_dir_t *dir, const char *path);
    int (*readdir)(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st);
    int (*closedir)(xcmd_vfs_dir_t *dir);

    uint32_t (*getfree)(void *fs_data);

    /* Optional: flush cached data of an open file (appended to keep
     * positional initializers of existing backends source-compatible). */
    int (*sync)(xcmd_vfs_file_t *file);
};

/* File handle */
struct xcmd_vfs_file {
    const xcmd_vfs_ops_t *ops;
    void *fs_data;
    void *handle;
    char path[XCMD_VFS_PATH_MAX];
    uint8_t mode;
    uint8_t is_open;
};

/* Mount point */
typedef struct {
    char mount_point[XCMD_VFS_PATH_MAX];
    const xcmd_vfs_ops_t *ops;
    void *fs_data;
    uint8_t mounted;
    uint8_t flags;
} xcmd_vfs_mount_t;

/* VFS core */
struct xcmd_vfs {
    xcmd_vfs_mount_t mounts[XCMD_VFS_MAX_MOUNTS];
    uint8_t mount_count;
    
    xcmd_vfs_file_t files[XCMD_VFS_MAX_OPEN_FILES];
    
    char cwd[XCMD_VFS_PATH_MAX];
};

/*============================================================================
 * Core API
 *============================================================================*/

void xcmd_vfs_init(xcmd_vfs_t *vfs);
int xcmd_vfs_mount(xcmd_vfs_t *vfs, const char *mount_point, 
                   const xcmd_vfs_ops_t *ops, void *backend_data, uint8_t flags);
int xcmd_vfs_umount(xcmd_vfs_t *vfs, const char *mount_point, uint8_t flags);

/* File operations */
xcmd_vfs_file_t* xcmd_vfs_open(xcmd_vfs_t *vfs, const char *path, uint8_t mode);
int xcmd_vfs_close(xcmd_vfs_file_t *file);
int xcmd_vfs_read(xcmd_vfs_file_t *file, void *buf, uint32_t len);
int xcmd_vfs_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len);
int xcmd_vfs_seek(xcmd_vfs_file_t *file, uint32_t offset);
uint32_t xcmd_vfs_tell(xcmd_vfs_file_t *file);
int xcmd_vfs_sync(xcmd_vfs_file_t *file);

/* Directory operations */
int xcmd_vfs_stat(xcmd_vfs_t *vfs, const char *path, xcmd_vfs_stat_t *st);
int xcmd_vfs_mkdir(xcmd_vfs_t *vfs, const char *path);
int xcmd_vfs_rm(xcmd_vfs_t *vfs, const char *path);
int xcmd_vfs_rm_r(xcmd_vfs_t *vfs, const char *path);
int xcmd_vfs_rename(xcmd_vfs_t *vfs, const char *old_path, const char *new_path);

/* Directory iteration */
int xcmd_vfs_opendir(xcmd_vfs_dir_t *dir, xcmd_vfs_t *vfs, const char *path);
int xcmd_vfs_readdir(xcmd_vfs_dir_t *dir, xcmd_vfs_stat_t *st);
int xcmd_vfs_closedir(xcmd_vfs_dir_t *dir);

/* Utility */
uint32_t xcmd_vfs_getfree(xcmd_vfs_t *vfs, const char *path);
int xcmd_vfs_chdir(xcmd_vfs_t *vfs, const char *path);
const char* xcmd_vfs_getcwd(xcmd_vfs_t *vfs);

/*============================================================================
 * Path Utilities
 *============================================================================*/


#ifdef __cplusplus
}
#endif

#endif /* XCMD_VFS_H */

#ifndef XCMD_VFS_REDIRECT_H
#define XCMD_VFS_REDIRECT_H

#include "xcmd_io.h"
#include "xcmd_vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XCMD_REDIRECT_NONE      0
#define XCMD_REDIRECT_FILE      1
#define XCMD_REDIRECT_UART      2
#define XCMD_REDIRECT_SOCKET    3

struct xcmd_session;
typedef struct xcmd_session xcmd_session_t;

/* 仅当 VFS 可用时编译 */
#ifdef XCMD_USE_VFS

/**
 * @brief Initialize VFS redirect extension for a session
 *
 * Supports "cmd > file" (truncate) and "cmd >> file" (append).
 *
 * @param sess Session to register with
 * @param vfs VFS instance for file operations
 */
void vfs_redirect_init(xcmd_session_t *sess, xcmd_vfs_t *vfs);

/**
 * @brief Open a redirect target into caller-provided IO storage
 *
 * Supports regular files, device files (/dev/...) and proc files (/proc/...).
 * The target is created or truncated. Call xcmd_vfs_redirect_close(io) when
 * done.
 *
 * @param vfs VFS instance
 * @param target Target path
 * @param io Caller-owned IO storage
 * @return 0 on success, -1 on error
 */
int xcmd_vfs_redirect_open(xcmd_vfs_t *vfs, const char *target, xcmd_io_t *io);

/**
 * @brief Close a redirect IO opened by xcmd_vfs_redirect_open()
 */
int xcmd_vfs_redirect_close(xcmd_io_t *io);

#else

/* 无 VFS 时，空实现 */
#define vfs_redirect_init(sess, vfs)         ((void)(sess), (void)(vfs))
#define xcmd_vfs_redirect_open(vfs, target, io) \
    ((void)(vfs), (void)(target), (void)(io), -1)
#define xcmd_vfs_redirect_close(io)          ((void)(io), 0)

#endif /* XCMD_USE_VFS */

#ifdef __cplusplus
}
#endif

#endif /* XCMD_VFS_REDIRECT_H */

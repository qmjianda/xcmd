#ifndef XCMD_VFS_CMDS_H
#define XCMD_VFS_CMDS_H

#include "xcmd_vfs.h"

struct xcmd_session;
typedef struct xcmd_session xcmd_session_t;

void xcmd_vfs_cmds_init(void);
xcmd_vfs_t* xcmd_vfs_get_global(void);

/* Bind a session to a private VFS instance (cwd/mount table). Passing NULL
 * unbinds the session so it falls back to the global VFS. */
int xcmd_vfs_bind_session(xcmd_session_t *sess, xcmd_vfs_t *vfs);

/* VFS used by shell commands / completion for the current session. Returns
 * the bound VFS, or the global VFS when no binding exists. */
xcmd_vfs_t* xcmd_vfs_get_current(void);

/* Named filesystem backends for the "mount" command. */
int xcmd_vfs_backend_register(const char *name, const xcmd_vfs_ops_t *ops,
                              void *fs_data, uint8_t mount_flags);
int xcmd_vfs_backend_unregister(const char *name);

int xcmd_vfs_register_cmds(xcmd_session_t *sess);

#endif

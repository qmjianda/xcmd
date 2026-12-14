#ifndef XCMD_VFS_IO_H
#define XCMD_VFS_IO_H

#include "xcmd_io.h"
#include "xcmd_vfs.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize caller-provided IO storage for an open VFS file.
 *
 * The file must stay open until the IO is closed (xcmd_io_close() closes the
 * underlying VFS file and clears io->user_data). Using caller storage avoids
 * the single-static-instance collision of the old xcmd_io_file_create().
 *
 * @param io   Caller-owned xcmd_io_t storage.
 * @param file Open VFS file.
 * @return 0 on success, -1 on invalid arguments.
 */
int xcmd_vfs_io_init(xcmd_io_t *io, xcmd_vfs_file_t *file);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_VFS_IO_H */

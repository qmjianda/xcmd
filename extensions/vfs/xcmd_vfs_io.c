/**
 * @file xcmd_vfs_io.c
 * @brief VFS file IO wrapper - wraps xcmd_vfs_file_t as xcmd_io_t
 *
 * This module provides an adapter to use VFS files with the xcmd_io_t interface.
 * Zero dynamic memory allocation - the caller provides the xcmd_io_t storage.
 */

#include "xcmd_io.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_io.h"
#include <string.h>

/*============================================================================
 * Static callback implementations
 *============================================================================*/

static int vfs_file_read(xcmd_io_t *io, void *buf, size_t len)
{
    xcmd_vfs_file_t *file;
    int ret;

    if (!io || !io->user_data || !buf) {
        return XCMD_IO_ERROR;
    }
    file = (xcmd_vfs_file_t *)io->user_data;
    ret = xcmd_vfs_read(file, buf, (uint32_t)len);
    if (ret < 0) {
        return XCMD_IO_ERROR;
    }
    return ret;
}

static int vfs_file_write(xcmd_io_t *io, const void *buf, size_t len)
{
    xcmd_vfs_file_t *file;
    int ret;

    if (!io || !io->user_data || !buf) {
        return XCMD_IO_ERROR;
    }
    file = (xcmd_vfs_file_t *)io->user_data;
    ret = xcmd_vfs_write(file, buf, (uint32_t)len);
    if (ret < 0) {
        return XCMD_IO_ERROR;
    }
    return ret;
}

static int vfs_file_flush(xcmd_io_t *io)
{
    xcmd_vfs_file_t *file;

    if (!io || !io->user_data) {
        return XCMD_IO_ERROR;
    }
    file = (xcmd_vfs_file_t *)io->user_data;
    return (xcmd_vfs_sync(file) == 0) ? XCMD_IO_OK : XCMD_IO_ERROR;
}

static int vfs_file_close(xcmd_io_t *io)
{
    xcmd_vfs_file_t *file;
    int ret;

    if (!io || !io->user_data) {
        return XCMD_IO_ERROR;
    }
    file = (xcmd_vfs_file_t *)io->user_data;
    ret = xcmd_vfs_close(file);

    /* Clear user_data to prevent double-close */
    io->user_data = NULL;
    return (ret == 0) ? XCMD_IO_OK : XCMD_IO_ERROR;
}

static int vfs_file_readable(xcmd_io_t *io)
{
    xcmd_vfs_file_t *file;

    if (!io || !io->user_data) {
        return 0;
    }
    file = (xcmd_vfs_file_t *)io->user_data;
    return (file->is_open && (file->mode & XCMD_VFS_MODE_READ)) ? 1 : 0;
}

/*============================================================================
 * Public API
 *============================================================================*/

int xcmd_vfs_io_init(xcmd_io_t *io, xcmd_vfs_file_t *file)
{
    if (!io || !file || !file->is_open) {
        return -1;
    }

    memset(io, 0, sizeof(*io));
    io->read = vfs_file_read;
    io->write = vfs_file_write;
    io->flush = vfs_file_flush;
    io->close = vfs_file_close;
    io->readable = vfs_file_readable;
    io->user_data = file;
    return 0;
}

#include "xcmd_io.h"
#include <stdlib.h>

static int simple_read(xcmd_io_t *io, void *buf, size_t len)
{
    xcmd_io_simple_t *sio = (xcmd_io_simple_t *)io;
    uint8_t ch;
    int ret;

    if (!sio || !buf || len == 0 || !sio->get_char) {
        return 0;
    }

    ret = sio->get_char(&ch);
    if (ret <= 0) {
        /* 0 = no data (non-blocking), <0 = error */
        return ret;
    }

    *(uint8_t *)buf = ch;
    return 1;
}

static int simple_write(xcmd_io_t *io, const void *buf, size_t len)
{
    xcmd_io_simple_t *sio = (xcmd_io_simple_t *)io;
    const uint8_t *p = (const uint8_t *)buf;
    size_t i;

    if (!sio || (!buf && len) || !sio->put_char) {
        return XCMD_IO_ERROR;
    }

    for (i = 0; i < len; i++) {
        if (sio->put_char(p[i]) < 0) {
            return XCMD_IO_ERROR;
        }
    }

    return (int)len;
}

int xcmd_io_simple_init(xcmd_io_simple_t *sio,
                        int (*get_char)(uint8_t *ch),
                        int (*put_char)(uint8_t ch))
{
    if (!sio || !get_char || !put_char) {
        return XCMD_IO_ERROR;
    }

    memset(sio, 0, sizeof(*sio));
    sio->io.read = simple_read;
    sio->io.write = simple_write;
    sio->get_char = get_char;
    sio->put_char = put_char;

    return XCMD_IO_OK;
}

int xcmd_io_copy(xcmd_io_t *src, xcmd_io_t *dst, void *buf, size_t buf_size) {
    if (!src || !dst || !buf || buf_size == 0) return XCMD_IO_ERROR;
    
    int total = 0;
    int n;
    
    while ((n = xcmd_io_read(src, buf, buf_size)) > 0) {
        int written = xcmd_io_write(dst, buf, n);
        if (written < 0) return XCMD_IO_ERROR;
        total += written;
        if (written < n) break;
    }
    
    return (n < 0) ? XCMD_IO_ERROR : total;
}

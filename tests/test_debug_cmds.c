#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "xcmd.h"
#include "xcmd_debug_cmds.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"

typedef struct {
    xcmd_io_t io;
    char buf[4096];
    size_t len;
} cap_t;

static int cap_write(xcmd_io_t *io, const void *buf, size_t len)
{
    cap_t *c = (cap_t *)io->user_data;
    if (c->len + len < sizeof(c->buf)) {
        memcpy(c->buf + c->len, buf, len);
        c->len += len;
        c->buf[c->len] = '\0';
    }
    return (int)len;
}

static int cap_read(xcmd_io_t *io, void *buf, size_t len)
{
    (void)io;
    (void)buf;
    (void)len;
    return 0;
}

static int cap_readable(xcmd_io_t *io)
{
    (void)io;
    return 0;
}

static void cap_init(cap_t *c)
{
    memset(c, 0, sizeof(*c));
    c->io.read = cap_read;
    c->io.write = cap_write;
    c->io.readable = cap_readable;
    c->io.user_data = c;
}

static void cap_reset(cap_t *c)
{
    c->len = 0;
    c->buf[0] = '\0';
}

typedef struct {
    uint32_t offset;
    int used;
} mock_handle_t;

typedef struct {
    mock_handle_t handle;
    const uint8_t *data;
    size_t len;
} mock_fs_t;

static void *mock_alloc_handle(void *fs_data)
{
    mock_fs_t *fs = (mock_fs_t *)fs_data;
    if (fs->handle.used) return NULL;
    fs->handle.used = 1;
    return &fs->handle;
}

static void mock_free_handle(void *fs_data, void *handle)
{
    mock_fs_t *fs = (mock_fs_t *)fs_data;
    if (handle == &fs->handle) fs->handle.used = 0;
}

static int mock_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode)
{
    mock_fs_t *fs = (mock_fs_t *)file->fs_data;
    if (!(mode & XCMD_VFS_MODE_READ)) return -1;
    if (strcmp(path, "/f.bin") != 0 && strcmp(path, "f.bin") != 0) {
        return -1;
    }
    fs->handle.offset = 0;
    return 0;
}

static int mock_close(xcmd_vfs_file_t *file)
{
    (void)file;
    return 0;
}

static int mock_read(xcmd_vfs_file_t *file, void *buf, uint32_t len)
{
    mock_fs_t *fs = (mock_fs_t *)file->fs_data;
    uint32_t remain;
    if (fs->handle.offset >= fs->len) return 0;
    remain = (uint32_t)(fs->len - fs->handle.offset);
    if (len > remain) len = remain;
    memcpy(buf, fs->data + fs->handle.offset, len);
    fs->handle.offset += len;
    return (int)len;
}

static const xcmd_vfs_ops_t mock_ops = {
    .alloc_handle = mock_alloc_handle,
    .free_handle = mock_free_handle,
    .open = mock_open,
    .close = mock_close,
    .read = mock_read,
};

#if XCMD_ENABLE_DEBUG_EXEC
static uintptr_t exec_args[4];

static uintptr_t exec_sum4(uintptr_t a, uintptr_t b, uintptr_t c, uintptr_t d)
{
    exec_args[0] = a;
    exec_args[1] = b;
    exec_args[2] = c;
    exec_args[3] = d;
    return a + b + c + d;
}

static uintptr_t exec_noarg(void)
{
    return 0x1234u;
}
#endif

int main(void)
{
    static union {
        uint32_t align;
        uint8_t b[8];
    } mem = { .b = {0x00, 0x01, 0x7f, 0x20, 0x41, 0x7e, 0xff, 0xaa} };
    static uint32_t word = 0;
    static const uint8_t file_data[] = {'H', 'i', '!', 0x00, 0xff};
    xcmd_vfs_t vfs;
    mock_fs_t fs;
    xcmd_session_t sess;
    cap_t cap;
    char cmd[128];

    memset(&fs, 0, sizeof(fs));
    fs.data = file_data;
    fs.len = sizeof(file_data);
    cap_init(&cap);

    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_mount(&vfs, "/", &mock_ops, &fs, 0) == 0);
    assert(xcmd_session_init_full(&sess, &cap.io, &cap.io,
                                  xcmd_term_get_dumb_ops()) == 0);
    assert(xcmd_vfs_bind_session(&sess, &vfs) == 0);
    assert(xcmd_debug_cmds_register() == 0);

#if XCMD_ENABLE_DEBUG_MEM_READ
    snprintf(cmd, sizeof(cmd), "md 0x%lx 8",
             (unsigned long)(uintptr_t)mem.b);
    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, cmd) == 0);
    assert(strstr(cap.buf, "00 01 7f 20 41 7e ff aa") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "md nope") == -1);
    assert(strstr(cap.buf, "Usage: md") != NULL);

    snprintf(cmd, sizeof(cmd), "md 0x%lx %u",
             (unsigned long)(uintptr_t)mem.b,
             (unsigned)(XCMD_DEBUG_MD_MAX_LEN + 1));
    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, cmd) == -1);
    assert(strstr(cap.buf, "Length too large") != NULL);

    /* Word view requires alignment and a multiple-of-4 length. */
    cap_reset(&cap);
    snprintf(cmd, sizeof(cmd), "md -w 0x%lx 8",
             (unsigned long)(uintptr_t)mem.b);
    assert(xcmd_session_exec(&sess, cmd) == 0);
    assert(strstr(cap.buf, "0x207f0100") != NULL ||
           strstr(cap.buf, "207f0100") != NULL);

    cap_reset(&cap);
    snprintf(cmd, sizeof(cmd), "md -w 0x%lx 6",
             (unsigned long)(uintptr_t)mem.b);
    assert(xcmd_session_exec(&sess, cmd) == -1);
    assert(strstr(cap.buf, "multiple of 4") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "md -z 0x1000") == -1);
    assert(strstr(cap.buf, "Unknown option: -z") != NULL);
#endif

#if XCMD_ENABLE_DEBUG_MEM_WRITE
    snprintf(cmd, sizeof(cmd), "mw 0x%lx 0x12345678",
             (unsigned long)(uintptr_t)&word);
    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, cmd) == 0);
    assert(word == 0x12345678u);
    assert(strstr(cap.buf, "wrote 0x12345678") != NULL);

    {
        static uint8_t byte = 0;
        static uint16_t half = 0;
        cap_reset(&cap);
        snprintf(cmd, sizeof(cmd), "mw -b 0x%lx 0xAB",
                 (unsigned long)(uintptr_t)&byte);
        assert(xcmd_session_exec(&sess, cmd) == 0);
        assert(byte == 0xAB);
        assert(strstr(cap.buf, "wrote 0xab") != NULL);

        cap_reset(&cap);
        snprintf(cmd, sizeof(cmd), "mw -s 0x%lx 0xBEEF",
                 (unsigned long)(uintptr_t)&half);
        assert(xcmd_session_exec(&sess, cmd) == 0);
        assert(half == 0xBEEF);
        assert(strstr(cap.buf, "wrote 0xbeef") != NULL);

        cap_reset(&cap);
        snprintf(cmd, sizeof(cmd), "mw 0x%lx 1",
                 (unsigned long)(uintptr_t)&word + 1);
        assert(xcmd_session_exec(&sess, cmd) == -1);
        assert(strstr(cap.buf, "Unaligned address") != NULL);
    }
#endif

#if XCMD_ENABLE_DEBUG_HEXDUMP
    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "hexdump /f.bin") == 0);
    assert(strstr(cap.buf, "48 69 21 00 ff") != NULL);
    assert(strstr(cap.buf, "Hi!") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "hexdump /f.bin 2") == 0);
    assert(strstr(cap.buf, "48 69") != NULL);
    assert(strstr(cap.buf, "21") == NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "hexdump /missing") == -1);
    assert(strstr(cap.buf, "Cannot open file") != NULL);
#endif

#if XCMD_ENABLE_DEBUG_EXEC
    cap_reset(&cap);
    snprintf(cmd, sizeof(cmd), "exec 0x%lx 1 2 3 4",
             (unsigned long)(uintptr_t)&exec_sum4);
    assert(xcmd_session_exec(&sess, cmd) == 0);
    assert(exec_args[0] == 1 && exec_args[1] == 2 &&
           exec_args[2] == 3 && exec_args[3] == 4);
    assert(strstr(cap.buf, "ret=0xa") != NULL);

    cap_reset(&cap);
    snprintf(cmd, sizeof(cmd), "exec 0x%lx",
             (unsigned long)(uintptr_t)&exec_noarg);
    assert(xcmd_session_exec(&sess, cmd) == 0);
    assert(strstr(cap.buf, "ret=0x1234") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "exec") == -1);
    assert(strstr(cap.buf, "Usage: exec") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "exec 0x1 notanumber") == -1);
    assert(strstr(cap.buf, "Invalid argument") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "exec 0") == -1);
    assert(strstr(cap.buf, "Invalid address") != NULL);

    cap_reset(&cap);
    assert(xcmd_session_exec(&sess, "exec 0x1 1 2 3 4 5") == -1);
    assert(strstr(cap.buf, "Usage: exec") != NULL);
#endif

    printf("debug command tests passed\n");
    return 0;
}

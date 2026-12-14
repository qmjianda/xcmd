#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "xcmd.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"
#include "xcmd_xfer.h"

typedef struct {
    xcmd_io_t io;
    uint8_t out[8192];
    size_t out_len;
    const uint8_t *in;
    size_t in_len;
    size_t in_pos;
} cap_t;

static int cap_write(xcmd_io_t *io, const void *buf, size_t len)
{
    cap_t *c = (cap_t *)io->user_data;
    if (c->out_len + len > sizeof(c->out)) return -1;
    memcpy(c->out + c->out_len, buf, len);
    c->out_len += len;
    return (int)len;
}

static int cap_read(xcmd_io_t *io, void *buf, size_t len)
{
    cap_t *c = (cap_t *)io->user_data;
    size_t avail;
    if (c->in_pos >= c->in_len) return 0;
    avail = c->in_len - c->in_pos;
    if (len > avail) len = avail;
    memcpy(buf, c->in + c->in_pos, len);
    c->in_pos += len;
    return (int)len;
}

static int cap_readable(xcmd_io_t *io)
{
    cap_t *c = (cap_t *)io->user_data;
    return c->in_pos < c->in_len;
}

static void cap_init(cap_t *c)
{
    memset(c, 0, sizeof(*c));
    c->io.read = cap_read;
    c->io.write = cap_write;
    c->io.readable = cap_readable;
    c->io.user_data = c;
}

typedef struct {
    int used;
    int writing;
    size_t pos;
} mock_handle_t;

typedef struct {
    mock_handle_t handle;
    uint8_t data[4096];
    size_t len;
    int write_fail;
    int sync_calls;
    int rm_calls;
} mem_fs_t;

static void *mem_alloc_handle(void *fs_data)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    if (fs->handle.used) return NULL;
    fs->handle.used = 1;
    return &fs->handle;
}

static void mem_free_handle(void *fs_data, void *handle)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    if (handle == &fs->handle) fs->handle.used = 0;
}

static int mem_open(xcmd_vfs_file_t *file, const char *path, uint8_t mode)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    (void)path;
    fs->handle.pos = 0;
    fs->handle.writing = (mode & XCMD_VFS_MODE_WRITE) != 0;
    if (mode & XCMD_VFS_MODE_TRUNCATE) {
        fs->len = 0;
    }
    return 0;
}

static int mem_close(xcmd_vfs_file_t *file)
{
    (void)file;
    return 0;
}

static int mem_read(xcmd_vfs_file_t *file, void *buf, uint32_t len)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    size_t avail;
    if (fs->handle.pos >= fs->len) return 0;
    avail = fs->len - fs->handle.pos;
    if (len > avail) len = (uint32_t)avail;
    memcpy(buf, fs->data + fs->handle.pos, len);
    fs->handle.pos += len;
    return (int)len;
}

static int mem_write(xcmd_vfs_file_t *file, const void *buf, uint32_t len)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    if (fs->write_fail) return -1;
    if (fs->handle.pos + len > sizeof(fs->data)) return -1;
    memcpy(fs->data + fs->handle.pos, buf, len);
    fs->handle.pos += len;
    if (fs->handle.pos > fs->len) fs->len = fs->handle.pos;
    return (int)len;
}

static int mem_sync(xcmd_vfs_file_t *file)
{
    mem_fs_t *fs = (mem_fs_t *)file->fs_data;
    fs->sync_calls++;
    return 0;
}

static int mem_rm(void *fs_data, const char *path)
{
    mem_fs_t *fs = (mem_fs_t *)fs_data;
    (void)path;
    fs->rm_calls++;
    fs->len = 0;
    return 0;
}

static const xcmd_vfs_ops_t mem_ops = {
    .alloc_handle = mem_alloc_handle,
    .free_handle = mem_free_handle,
    .open = mem_open,
    .close = mem_close,
    .read = mem_read,
    .write = mem_write,
    .sync = mem_sync,
    .rm = mem_rm,
};

static uint16_t crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

static void append_packet(uint8_t *dst, size_t *pos, uint8_t seq,
                          const uint8_t *data, int corrupt_crc)
{
    uint16_t crc = crc16(data, 128);
    dst[(*pos)++] = 0x01;
    dst[(*pos)++] = seq;
    dst[(*pos)++] = (uint8_t)(0xFFu - seq);
    memcpy(dst + *pos, data, 128);
    *pos += 128;
    dst[(*pos)++] = (uint8_t)(crc >> 8);
    dst[(*pos)++] = (uint8_t)((crc & 0xFFu) ^ (corrupt_crc ? 0x55u : 0));
}

static int check_packet(const uint8_t *buf, size_t len, size_t *pos,
                        uint8_t seq, const uint8_t *expected, size_t expect_len)
{
    uint16_t crc;
    if (*pos + 133 > len) return -1;
    if (buf[*pos] != 0x01) return -1;
    if (buf[*pos + 1] != seq) return -1;
    if ((uint8_t)(buf[*pos + 2] + seq) != 0xFFu) return -1;
    crc = crc16(buf + *pos + 3, 128);
    if (buf[*pos + 131] != (uint8_t)(crc >> 8) ||
        buf[*pos + 132] != (uint8_t)(crc & 0xFFu)) {
        return -1;
    }
    if (expected) {
        size_t n = expect_len < 128 ? expect_len : 128;
        if (memcmp(buf + *pos + 3, expected, n) != 0) return -1;
        for (size_t i = n; i < 128; i++) {
            if (buf[*pos + 3 + i] != 0x1A) return -1;
        }
    }
    *pos += 133;
    return 0;
}

static void cap_reset_io(cap_t *c)
{
    c->out_len = 0;
    c->in = NULL;
    c->in_len = 0;
    c->in_pos = 0;
}

static int contains(const uint8_t *buf, size_t len, const char *needle)
{
    size_t nlen = strlen(needle);
    if (nlen == 0) return 1;
    if (nlen > len) return 0;
    for (size_t i = 0; i + nlen <= len; i++) {
        if (memcmp(buf + i, needle, nlen) == 0) return 1;
    }
    return 0;
}

static int contains_byte(const uint8_t *buf, size_t len, uint8_t needle)
{
    for (size_t i = 0; i < len; i++) {
        if (buf[i] == needle) return 1;
    }
    return 0;
}

int main(void)
{
    cap_t cap;
    mem_fs_t fs;
    xcmd_vfs_t vfs;
    xcmd_session_t sess;
    uint8_t script[2048];
    size_t spos;

    memset(&fs, 0, sizeof(fs));
    cap_init(&cap);
    xcmd_vfs_init(&vfs);
    assert(xcmd_vfs_mount(&vfs, "/", &mem_ops, &fs, 0) == 0);
    assert(xcmd_session_init_full(&sess, &cap.io, &cap.io,
                                  xcmd_term_get_dumb_ops()) == 0);
    assert(xcmd_vfs_bind_session(&sess, &vfs) == 0);
    assert(xcmd_xfer_register_cmds() == 0);

#if XCMD_ENABLE_XFER_RX
    {
        uint8_t data[150];
        uint8_t block1[128];
        uint8_t block2[128];

        for (size_t i = 0; i < sizeof(data); i++) data[i] = (uint8_t)(i * 7 + 3);
        memcpy(block1, data, 128);
        memset(block2, 0x1A, 128);
        memcpy(block2, data + 128, 22);

        spos = 0;
        script[spos++] = '\n'; /* leftover line ending before protocol */
        append_packet(script, &spos, 1, block1, 1); /* bad CRC -> NAK */
        append_packet(script, &spos, 1, block1, 0); /* good block 1 */
        append_packet(script, &spos, 1, block1, 0); /* duplicate -> ACK */
        append_packet(script, &spos, 2, block2, 0); /* block 2 */
        script[spos++] = 0x04;                       /* EOT */

        cap_reset_io(&cap);
        cap.in = script;
        cap.in_len = spos;
        assert(xcmd_session_exec(&sess, "rx /out.bin 150") == 0);
        assert(fs.len == 150);
        assert(memcmp(fs.data, data, 150) == 0);
        assert(fs.sync_calls >= 1);
        /* C, NAK, ACK, ACK (dup), ACK (block2), ACK (EOT) */
        assert(cap.out_len > 6);
        assert(cap.out[0] == 0x43);
        assert(cap.out[1] == 0x15);
        assert(cap.out[2] == 0x06);
        assert(cap.out[3] == 0x06);
        assert(cap.out[4] == 0x06);
        assert(cap.out[5] == 0x06);
        assert(contains(cap.out, cap.out_len, "rx: received 150 bytes"));
    }

    /* Empty file with explicit size 0. */
    {
        cap_reset_io(&cap);
        script[0] = 0x04;
        cap.in = script;
        cap.in_len = 1;
        assert(xcmd_session_exec(&sess, "rx /empty.bin 0") == 0);
        assert(fs.len == 0);
        assert(contains(cap.out, cap.out_len, "rx: received 0 bytes"));
    }

    /* Bad arguments. */
    cap_reset_io(&cap);
    assert(xcmd_session_exec(&sess, "rx") == -1);
    assert(contains(cap.out, cap.out_len, "Usage: rx"));
    cap_reset_io(&cap);
    assert(xcmd_session_exec(&sess, "rx /x.bin nope") == -1);
    assert(contains(cap.out, cap.out_len, "Invalid size"));

    /* Write failure aborts and removes the partial file. */
    {
        uint8_t block1[128];
        memset(block1, 0x33, sizeof(block1));
        spos = 0;
        append_packet(script, &spos, 1, block1, 0);
        script[spos++] = 0x04;
        cap_reset_io(&cap);
        cap.in = script;
        cap.in_len = spos;
        fs.write_fail = 1;
        fs.rm_calls = 0;
        assert(xcmd_session_exec(&sess, "rx /bad.bin 128") == -1);
        assert(fs.rm_calls == 1);
        fs.write_fail = 0;
        assert(contains(cap.out, cap.out_len, "rx: transfer failed"));
    }

    /* Receiver timeout gives up, sends CAN and removes the partial file. */
    {
        cap_reset_io(&cap);
        cap.in = script;
        cap.in_len = 0;
        fs.rm_calls = 0;
        assert(xcmd_session_exec(&sess, "rx /timeout.bin 4") == -1);
        assert(fs.rm_calls == 1);
        assert(cap.out_len > 0 && cap.out[0] == 0x43);
        assert(contains_byte(cap.out, cap.out_len, 0x18));
        assert(contains(cap.out, cap.out_len, "rx: transfer failed"));
    }
#endif

#if XCMD_ENABLE_XFER_TX
    {
        uint8_t data[300];
        size_t pos = 0;

        for (size_t i = 0; i < sizeof(data); i++) data[i] = (uint8_t)(i * 3 + 1);
        memcpy(fs.data, data, sizeof(data));
        fs.len = sizeof(data);

        /* C, NAK for block 1, ACK retry, ACK block2, ACK block3, ACK EOT */
        script[0] = 'C';
        script[1] = 0x15;
        script[2] = 0x06;
        script[3] = 0x06;
        script[4] = 0x06;
        script[5] = 0x06;
        cap_reset_io(&cap);
        cap.in = script;
        cap.in_len = 6;
        assert(xcmd_session_exec(&sess, "tx /src.bin") == 0);
        assert(check_packet(cap.out, cap.out_len, &pos, 1, data, 128) == 0);
        assert(check_packet(cap.out, cap.out_len, &pos, 1, data, 128) == 0);
        assert(check_packet(cap.out, cap.out_len, &pos, 2, data + 128, 128) == 0);
        assert(check_packet(cap.out, cap.out_len, &pos, 3, data + 256, 44) == 0);
        assert(pos < cap.out_len && cap.out[pos++] == 0x04);
        assert(contains(cap.out, cap.out_len, "tx: sent 300 bytes"));
    }

    /* Empty file sends EOT immediately. */
    {
        fs.len = 0;
        script[0] = 'C';
        script[1] = 0x06;
        cap_reset_io(&cap);
        cap.in = script;
        cap.in_len = 2;
        assert(xcmd_session_exec(&sess, "tx /empty.bin") == 0);
        assert(cap.out[0] == 0x04);
        assert(contains(cap.out, cap.out_len, "tx: sent 0 bytes"));
    }

    cap_reset_io(&cap);
    assert(xcmd_session_exec(&sess, "tx") == -1);
    assert(contains(cap.out, cap.out_len, "Usage: tx"));
#endif

    printf("xfer tests passed\n");
    return 0;
}

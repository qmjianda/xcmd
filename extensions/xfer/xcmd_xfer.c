#include "xcmd_xfer.h"
#include "xcmd_arg.h"
#include "xcmd_cmd.h"
#include "xcmd_session.h"
#include "xcmd_vfs.h"
#include "xcmd_vfs_cmds.h"

#include <string.h>

#if XCMD_ENABLE_XFER_RX || XCMD_ENABLE_XFER_TX

#define XFER_SOH 0x01u
#define XFER_EOT 0x04u
#define XFER_ACK 0x06u
#define XFER_NAK 0x15u
#define XFER_CAN 0x18u
#define XFER_CRC_REQ 0x43u /* 'C' */
#define XFER_BLOCK 128u

typedef struct {
    uint8_t block[XFER_BLOCK];
} xfer_ctx_t;

static xfer_ctx_t g_xfer;

static uint32_t xfer_tick(void)
{
    return (uint32_t)(XCMD_XFER_GET_TICK_MS());
}

/* Returns 0 on byte, 1 on timeout, <0 on transport error. */
static int xfer_read_byte(xcmd_io_t *in, uint8_t *byte)
{
    uint32_t start = xfer_tick();
    uint32_t polls = 0;
    uint8_t ticked = (start != 0);

    if (!in || !byte) return -1;

    for (;;) {
        int n = xcmd_io_read(in, byte, 1);
        if (n > 0) return 0;
        if (n < 0) return -1;

        polls++;
        {
            uint32_t now = xfer_tick();
            if (ticked || now != 0) {
                ticked = 1;
                if ((uint32_t)(now - start) >= XCMD_XFER_TIMEOUT_MS) {
                    return 1;
                }
            } else if (polls >=
                       (uint32_t)XCMD_XFER_TIMEOUT_MS *
                           (uint32_t)XCMD_XFER_POLLS_PER_MS) {
                return 1;
            }
        }
    }
}

/* Returns 0 when len bytes were read, 1 on timeout, <0 on transport error. */
static int xfer_read_n(xcmd_io_t *in, uint8_t *buf, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) {
        int rc = xfer_read_byte(in, &buf[i]);
        if (rc != 0) return rc;
    }
    return 0;
}

static int xfer_write_byte(xcmd_io_t *out, uint8_t byte)
{
    if (!out) return -1;
    return xcmd_io_write(out, &byte, 1) == 1 ? 0 : -1;
}

static int xfer_write_n(xcmd_io_t *out, const uint8_t *buf, uint32_t len)
{
    uint32_t sent = 0;

    if (!out) return -1;
    while (sent < len) {
        int n = xcmd_io_write(out, buf + sent, len - sent);
        if (n <= 0) return -1;
        sent += (uint32_t)n;
    }
    return 0;
}

static uint16_t xfer_crc16(const uint8_t *data, uint32_t len)
{
    uint16_t crc = 0;

    for (uint32_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 0x8000u) {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

#endif /* RX || TX */

#if XCMD_ENABLE_XFER_RX
static int xfer_receive(xcmd_session_t *sess, xcmd_vfs_file_t *file,
                        uint8_t has_size, uint32_t size, uint32_t *written_out)
{
    xcmd_io_t *in = sess ? sess->stdin_io : NULL;
    xcmd_io_t *out = sess ? sess->term_io : NULL;
    uint8_t expected = 1;
    uint8_t received_any = 0;
    uint32_t received = 0;
    uint32_t written = 0;
    int errors = 0;

    if (!in || !out || !file || !written_out) return -1;

    if (xfer_write_byte(out, XFER_CRC_REQ) != 0) return -1;

    for (;;) {
        uint8_t start;
        int rc = xfer_read_byte(in, &start);
        if (rc == 1) {
            if (++errors > XCMD_XFER_MAX_RETRIES) {
                (void)xfer_write_byte(out, XFER_CAN);
                return -1;
            }
            if (xfer_write_byte(out, received_any ? XFER_NAK : XFER_CRC_REQ) !=
                0) {
                return -1;
            }
            continue;
        }
        if (rc < 0) return -1;

        if (start == XFER_CAN || start == 0x03u) {
            return -1;
        }
        /* A CRLF line ending may leave an extra LF in the byte stream when
         * the command was entered from a plain terminal. Ignore leading line
         * endings before the transfer has started. */
        if (!received_any && (start == '\r' || start == '\n')) {
            continue;
        }
        if (start == XFER_EOT) {
            if (xfer_write_byte(out, XFER_ACK) != 0) return -1;
            if (has_size && received < size) return -1;
            *written_out = written;
            return 0;
        }
        if (start != XFER_SOH) {
            if (++errors > XCMD_XFER_MAX_RETRIES) {
                (void)xfer_write_byte(out, XFER_CAN);
                return -1;
            }
            if (xfer_write_byte(out, XFER_NAK) != 0) return -1;
            continue;
        }

        {
            uint8_t seq = 0;
            uint8_t comp = 0;
            uint8_t crc_bytes[2] = {0, 0};
            uint16_t crc_recv;
            uint16_t crc_calc;
            int bad = 0;

            if (xfer_read_n(in, &seq, 1) != 0 ||
                xfer_read_n(in, &comp, 1) != 0 ||
                xfer_read_n(in, g_xfer.block, XFER_BLOCK) != 0 ||
                xfer_read_n(in, crc_bytes, 2) != 0) {
                bad = 1;
            }
            crc_recv = (uint16_t)(((uint16_t)crc_bytes[0] << 8) |
                                  crc_bytes[1]);
            crc_calc = xfer_crc16(g_xfer.block, XFER_BLOCK);

            if (!bad && (uint8_t)(seq + comp) != 0xFFu) bad = 1;
            if (!bad && crc_recv != crc_calc) bad = 1;

            if (bad) {
                if (++errors > XCMD_XFER_MAX_RETRIES) {
                    (void)xfer_write_byte(out, XFER_CAN);
                    return -1;
                }
                if (xfer_write_byte(out, XFER_NAK) != 0) return -1;
                continue;
            }

            /* Duplicate of the previous block: ACK but do not write again. */
            if (received_any && seq == (uint8_t)(expected - 1)) {
                if (xfer_write_byte(out, XFER_ACK) != 0) return -1;
                continue;
            }
            if (seq != expected) {
                if (++errors > XCMD_XFER_MAX_RETRIES) {
                    (void)xfer_write_byte(out, XFER_CAN);
                    return -1;
                }
                if (xfer_write_byte(out, XFER_NAK) != 0) return -1;
                continue;
            }

            {
                uint32_t chunk = XFER_BLOCK;
                uint32_t off = 0;

                if (has_size) {
                    if (written >= size) {
                        chunk = 0;
                    } else if (size - written < chunk) {
                        chunk = size - written;
                    }
                }
                while (off < chunk) {
                    int w = xcmd_vfs_write(file, g_xfer.block + off,
                                           chunk - off);
                    if (w <= 0) {
                        (void)xfer_write_byte(out, XFER_CAN);
                        return -1;
                    }
                    off += (uint32_t)w;
                }
                written += chunk;
            }
            received += XFER_BLOCK;
            received_any = 1;
            expected++;
            errors = 0;
            if (xfer_write_byte(out, XFER_ACK) != 0) return -1;
        }
    }
}
#endif

#if XCMD_ENABLE_XFER_TX
static int xfer_send(xcmd_session_t *sess, xcmd_vfs_file_t *file,
                     uint32_t *sent_out)
{
    xcmd_io_t *in = sess ? sess->stdin_io : NULL;
    xcmd_io_t *out = sess ? sess->term_io : NULL;
    uint8_t seq = 1;
    uint32_t total = 0;
    int errors = 0;

    if (!in || !out || !file || !sent_out) return -1;

    /* Wait for the receiver's CRC-mode request ('C'). */
    for (;;) {
        uint8_t c;
        int rc = xfer_read_byte(in, &c);
        if (rc == 1) {
            if (++errors > XCMD_XFER_MAX_RETRIES) return -1;
            continue;
        }
        if (rc < 0) return -1;
        if (c == XFER_CAN || c == 0x03u) return -1;
        if (c == XFER_CRC_REQ) break;
        if (++errors > XCMD_XFER_MAX_RETRIES) return -1;
    }

    for (;;) {
        int n = xcmd_vfs_read(file, g_xfer.block, XFER_BLOCK);
        uint32_t chunk;
        uint8_t header[3];
        uint8_t crc_bytes[2];
        uint16_t crc;

        if (n < 0) {
            (void)xfer_write_byte(out, XFER_CAN);
            return -1;
        }
        if (n == 0) break;
        chunk = (uint32_t)n;
        if (chunk < XFER_BLOCK) {
            memset(g_xfer.block + chunk, 0x1A, XFER_BLOCK - chunk);
        }

        errors = 0;
        for (;;) {
            int acked = 0;

            header[0] = XFER_SOH;
            header[1] = seq;
            header[2] = (uint8_t)(0xFFu - seq);
            crc = xfer_crc16(g_xfer.block, XFER_BLOCK);
            crc_bytes[0] = (uint8_t)(crc >> 8);
            crc_bytes[1] = (uint8_t)(crc & 0xFFu);

            if (xfer_write_n(out, header, 3) != 0 ||
                xfer_write_n(out, g_xfer.block, XFER_BLOCK) != 0 ||
                xfer_write_n(out, crc_bytes, 2) != 0) {
                return -1;
            }

            for (;;) {
                uint8_t reply;
                int rc = xfer_read_byte(in, &reply);
                if (rc == 1) {
                    break; /* timeout: retry block */
                }
                if (rc < 0) return -1;
                if (reply == XFER_ACK) {
                    acked = 1;
                    break;
                }
                if (reply == XFER_NAK) break;
                if (reply == XFER_CAN || reply == 0x03u) return -1;
                /* Ignore unrelated bytes until timeout/ACK/NAK. */
            }
            if (acked) break;

            if (++errors > XCMD_XFER_MAX_RETRIES) {
                (void)xfer_write_byte(out, XFER_CAN);
                return -1;
            }
        }

        total += chunk;
        seq++;
    }

    errors = 0;
    for (;;) {
        uint8_t reply;
        int rc;

        if (xfer_write_byte(out, XFER_EOT) != 0) return -1;
        rc = xfer_read_byte(in, &reply);
        if (rc == 0) {
            if (reply == XFER_ACK) break;
            if (reply == XFER_CAN || reply == 0x03u) return -1;
        } else if (rc < 0) {
            return -1;
        }
        if (++errors > XCMD_XFER_MAX_RETRIES) return -1;
    }

    *sent_out = total;
    return 0;
}
#endif

#if XCMD_ENABLE_XFER_RX
static int cmd_rx(int argc, char **argv)
{
    xcmd_session_t *sess = xcmd_session_get_current();
    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    xcmd_vfs_file_t *file;
    uint32_t size = 0;
    uint32_t written = 0;
    uint8_t has_size = 0;
    int rc;

    if (!sess || !vfs) {
        xcmd_session_print_current("rx: VFS not available\r\n");
        return -1;
    }
    if (argc < 2 || argc > 3) {
        xcmd_session_print_current("Usage: rx <path> [size]\r\n");
        return -1;
    }
    if (argc == 3) {
        if (xcmd_arg_size(argv[2], &size) != 0) {
            xcmd_session_print_current("Invalid size: %s\r\n", argv[2]);
            return -1;
        }
        has_size = 1;
    }

    file = xcmd_vfs_open(vfs, argv[1],
                         XCMD_VFS_MODE_WRITE | XCMD_VFS_MODE_CREATE |
                             XCMD_VFS_MODE_TRUNCATE);
    if (!file) {
        xcmd_session_print_current("rx: cannot open %s\r\n", argv[1]);
        return -1;
    }

    rc = xfer_receive(sess, file, has_size, size, &written);
    (void)xcmd_vfs_sync(file);
    (void)xcmd_vfs_close(file);

    if (rc != 0) {
        (void)xcmd_vfs_rm(vfs, argv[1]);
        xcmd_session_print_current("rx: transfer failed\r\n");
        sess->suppress_newline = 1;
        return -1;
    }

    xcmd_session_print_current("rx: received %lu bytes -> %s\r\n",
                               (unsigned long)written, argv[1]);
    sess->suppress_newline = 1;
    return 0;
}
#endif

#if XCMD_ENABLE_XFER_TX
static int cmd_tx(int argc, char **argv)
{
    xcmd_session_t *sess = xcmd_session_get_current();
    xcmd_vfs_t *vfs = xcmd_vfs_get_current();
    xcmd_vfs_file_t *file;
    uint32_t sent = 0;
    int rc;

    if (!sess || !vfs) {
        xcmd_session_print_current("tx: VFS not available\r\n");
        return -1;
    }
    if (argc != 2) {
        xcmd_session_print_current("Usage: tx <path>\r\n");
        return -1;
    }

    file = xcmd_vfs_open(vfs, argv[1], XCMD_VFS_MODE_READ);
    if (!file) {
        xcmd_session_print_current("tx: cannot open %s\r\n", argv[1]);
        return -1;
    }

    rc = xfer_send(sess, file, &sent);
    (void)xcmd_vfs_close(file);

    if (rc != 0) {
        xcmd_session_print_current("tx: transfer failed\r\n");
        sess->suppress_newline = 1;
        return -1;
    }

    xcmd_session_print_current("tx: sent %lu bytes <- %s\r\n",
                               (unsigned long)sent, argv[1]);
    sess->suppress_newline = 1;
    return 0;
}
#endif

#if XCMD_ENABLE_XFER_RX || XCMD_ENABLE_XFER_TX
static const xcmd_cmd_t xfer_cmds[] = {
#if XCMD_ENABLE_XFER_RX
    {"rx", cmd_rx, "rx <path> [size] - receive XMODEM-CRC file"},
#endif
#if XCMD_ENABLE_XFER_TX
    {"tx", cmd_tx, "tx <path> - send XMODEM-CRC file"},
#endif
};
#endif

int xcmd_xfer_register_cmds(void)
{
#if XCMD_ENABLE_XFER_RX || XCMD_ENABLE_XFER_TX
    return xcmd_cmd_register(xfer_cmds,
                             (int)(sizeof(xfer_cmds) / sizeof(xfer_cmds[0])));
#else
    return 0;
#endif
}

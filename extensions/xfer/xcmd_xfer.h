#ifndef XCMD_XFER_H
#define XCMD_XFER_H

#include "xcmd_default_confg.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Optional serial file transfer extension: XMODEM-CRC (128-byte blocks).
 * It depends on the VFS extension and is only built when the application
 * links xcmd_xfer.c and registers its commands explicitly. */

#ifndef XCMD_ENABLE_XFER_RX
#define XCMD_ENABLE_XFER_RX 1
#endif
#ifndef XCMD_ENABLE_XFER_TX
#define XCMD_ENABLE_XFER_TX 1
#endif

/* Timeout waiting for one byte, and maximum consecutive retries before CAN. */
#ifndef XCMD_XFER_TIMEOUT_MS
#define XCMD_XFER_TIMEOUT_MS 3000u
#endif
#ifndef XCMD_XFER_MAX_RETRIES
#define XCMD_XFER_MAX_RETRIES 10
#endif

/* Optional millisecond tick source. When defined by the application it is
 * used for real timeouts. When left at 0, a poll-count fallback based on
 * XCMD_XFER_POLLS_PER_MS is used instead. */
#ifndef XCMD_XFER_GET_TICK_MS
#define XCMD_XFER_GET_TICK_MS() (0u)
#endif
#ifndef XCMD_XFER_POLLS_PER_MS
#define XCMD_XFER_POLLS_PER_MS 1000u
#endif

/**
 * Register the "rx" / "tx" commands:
 *   rx <path> [size]   receive an XMODEM-CRC file into VFS (size trims padding)
 *   tx <path>          send a VFS file with XMODEM-CRC
 * Returns 0 on success or a negative command registration error.
 */
int xcmd_xfer_register_cmds(void);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_XFER_H */

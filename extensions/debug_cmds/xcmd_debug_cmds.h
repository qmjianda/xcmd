#ifndef XCMD_DEBUG_CMDS_H
#define XCMD_DEBUG_CMDS_H

#include "xcmd_default_confg.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Optional device-debug commands. All cells are off unless the extension
 * source is linked and registered by the application. */
#ifndef XCMD_ENABLE_DEBUG_MEM_READ
#define XCMD_ENABLE_DEBUG_MEM_READ 1
#endif

#ifndef XCMD_ENABLE_DEBUG_MEM_WRITE
#define XCMD_ENABLE_DEBUG_MEM_WRITE 0
#endif

/* Optional debug address-call command:
 *   exec <addr> [arg0] [arg1] [arg2] [arg3]
 * Calls an integer/pointer-argument function at addr with up to four
 * uintptr_t arguments and prints "ret=0x...". It is intentionally off by
 * default: arbitrary calls can block, fault or corrupt firmware state. */
#ifndef XCMD_ENABLE_DEBUG_EXEC
#define XCMD_ENABLE_DEBUG_EXEC 0
#endif

#if defined(XCMD_USE_VFS)
#ifndef XCMD_ENABLE_DEBUG_HEXDUMP
#define XCMD_ENABLE_DEBUG_HEXDUMP 1
#endif
#else
#ifndef XCMD_ENABLE_DEBUG_HEXDUMP
#define XCMD_ENABLE_DEBUG_HEXDUMP 0
#endif
#endif

#ifndef XCMD_DEBUG_MD_DEFAULT_LEN
#define XCMD_DEBUG_MD_DEFAULT_LEN 16
#endif

#ifndef XCMD_DEBUG_MD_MAX_LEN
#define XCMD_DEBUG_MD_MAX_LEN 256
#endif

/**
 * Register md/mw/hexdump commands. Returns 0 on success, -1 if registration
 * fails (for example duplicate command names or a full command registry).
 */
int xcmd_debug_cmds_register(void);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_DEBUG_CMDS_H */

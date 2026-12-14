#ifndef XCMD_LOG_H
#define XCMD_LOG_H

#include "xcmd_default_confg.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Optional ring-buffer log for field debugging. Link this file and call
 * xcmd_log_register_cmds() only when the feature is wanted. */
#ifndef XCMD_LOG_BUF_SIZE
#define XCMD_LOG_BUF_SIZE 512
#endif

/* Optional critical-section hooks, e.g. disable/restore IRQ in xcmd_confg.h. */
#ifndef XCMD_LOG_ENTER_CRITICAL
#define XCMD_LOG_ENTER_CRITICAL()
#endif
#ifndef XCMD_LOG_EXIT_CRITICAL
#define XCMD_LOG_EXIT_CRITICAL()
#endif

void xcmd_log_init(void);
void xcmd_log_clear(void);
void xcmd_log_write(const char *data, size_t len);
void xcmd_log_puts(const char *str);

/** Number of bytes currently stored (never more than XCMD_LOG_BUF_SIZE). */
size_t xcmd_log_size(void);

/** Copy up to len bytes starting at offset from the oldest byte. */
size_t xcmd_log_read(size_t offset, char *buf, size_t len);

/** Register the "log" command (log / log -c). Returns 0 or -1. */
int xcmd_log_register_cmds(void);

#ifdef __cplusplus
}
#endif

#endif /* XCMD_LOG_H */

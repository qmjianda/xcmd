#ifndef XCMD_CONFG_H
#define XCMD_CONFG_H

/* Minimal device-debug profile: small shell + /dev + /proc, no FatFS. */
#define XCMD_LINE_MAX_LENGTH            64
#define XCMD_HISTORY_MAX_NUM            4
#define XCMD_PARAM_MAX_NUM              8
#define XCMD_PROMPT_MAX_LENGTH          16
#define XCMD_LE_COMPLETION_MAX_NUM      4
#define XCMD_ENABLE_UTF8                0
#define XCMD_CMD_MAX_NUM                24
#define XCMD_ENABLE_LOGO                0
#define XCMD_USE_LIBC_PRINTF            0

/* VFS: only basic read/debug commands, no VFS path completion. */
#define XCMD_VFS_MAX_MOUNTS             2
#define XCMD_VFS_MAX_OPEN_FILES         4
#define XCMD_VFS_PATH_MAX               64
#define XCMD_VFS_NAME_MAX               64
#define XCMD_VFS_MAX_SESSIONS           1
#define XCMD_VFS_MAX_BACKENDS           3
#define XCMD_ENABLE_VFS_COMPLETE        0
#define XCMD_ENABLE_VFS_CMD_BASIC       1
#define XCMD_ENABLE_VFS_CMD_MODIFY      0
#define XCMD_ENABLE_VFS_CMD_COPY        0

/* Debug commands: md/hexdump on, mw off for safety. */
#define XCMD_ENABLE_DEBUG_MEM_READ      1
#define XCMD_ENABLE_DEBUG_MEM_WRITE     0
#define XCMD_ENABLE_DEBUG_HEXDUMP       1

/* Ring log: 512 bytes, optional ISR critical-section hooks can be added. */
#define XCMD_LOG_BUF_SIZE               512

#endif /* XCMD_CONFG_H */

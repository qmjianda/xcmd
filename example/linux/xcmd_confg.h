/*
 * @Author: your name
 * @Date: 2021-09-17 23:03:06
 * @LastEditTime: 2021-10-11 21:40:01
 * @LastEditors: Please set LastEditors
 * @Description: In User Settings Edit
 * @FilePath: /xcmd/inc/xcmd_confg.h
 */
#ifndef XCMD_CONFG_H
#define XCMD_CONFG_H

#ifdef __cplusplus
extern   "C" {
#endif

#include "xcmd_define.h"

#define XCMD_LINE_MAX_LENGTH            (128)           /* 命令行支持的最大字符数 */
#define XCMD_HISTORY_MAX_NUM            (16)            /* 支持的历史记录个数, 这个参数对内存的影响很大，建议arduino设置为0，0为不支持 */
#define XCMD_PARAM_MAX_NUM              (64)             /* 支持输入的参数个数 */
#define XCMD_CMD_MAX_NUM                (48)            /* 完整 Linux 示例命令较多 */

/* Full desktop demo keeps optional features enabled. */
#define XCMD_ENABLE_LOGO                1
#define XCMD_ENABLE_VFS_CMD_COPY        1
#define XCMD_FATFS_PROFILE              1              /* ASCII LFN (CP437) */
#define FF_USE_MKFS                     1              /* RAM disk 首次格式化 */
#define XCMD_ENABLE_DEBUG_MEM_WRITE     1              /* 演示开启 mw；量产建议关闭 */
#define XCMD_ENABLE_DEBUG_EXEC          1              /* 桌面演示 exec 调函数；量产关闭 */
// #define XCMD_DEFAULT_PROMPT           "->"            /* 提示符 */
// #define XCMD_DEFAULT_PROMPT_COLOR     TX_GREEN        /* 提示符颜色 */

#ifdef __cplusplus
        }
#endif

#endif /* XCMD_CONFG_H */

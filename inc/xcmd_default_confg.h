/*
 * @Author: your name
 * @Date: 2021-09-17 23:03:06
 * @LastEditTime: 2021-10-11 21:40:01
 * @LastEditors: Please set LastEditors
 * @Description: In User Settings Edit
 * @FilePath: /xcmd/inc/xcmd_default_confg.h
 */
#ifndef XCMD_DEFAULT_CONFG_H
#define XCMD_DEFAULT_CONFG_H

#ifdef __cplusplus
extern   "C" {
#endif

/*
 * Explicit user-config entry.
 *
 * Define XCMD_CONFG_FILE to a string literal before including any xcmd
 * header, e.g. -DXCMD_CONFG_FILE='"xcmd_confg.h"' or:
 *     #define XCMD_CONFG_FILE "xcmd_confg.h"
 *     #include "xcmd.h"
 */
#ifdef XCMD_CONFG_FILE
#include XCMD_CONFG_FILE
#elif defined(__has_include)
#  if __has_include("xcmd_confg.h")
#    include "xcmd_confg.h"
#  endif
#endif

#define VERSION "2.0.0-rc2"

#ifndef XCMD_LINE_MAX_LENGTH
#define XCMD_LINE_MAX_LENGTH    (64)
#endif

#ifndef XCMD_PRINT_BUF_MAX_LENGTH
#define XCMD_PRINT_BUF_MAX_LENGTH   (128)
#endif  

#ifndef  XCMD_HISTORY_MAX_NUM
#define XCMD_HISTORY_MAX_NUM    (8)
#endif

#ifndef XCMD_PARAM_MAX_NUM
#define XCMD_PARAM_MAX_NUM      (8)
#endif

#ifndef XCMD_PROMPT_MAX_LENGTH
#define XCMD_PROMPT_MAX_LENGTH  (32)
#endif

#ifndef XCMD_ENABLE_INTERACTIVE
#define XCMD_ENABLE_INTERACTIVE (1)
#endif

#ifndef XCMD_ENABLE_UTF8
#define XCMD_ENABLE_UTF8        XCMD_ENABLE_INTERACTIVE
#endif

/* Optional line-only input for builds with XCMD_ENABLE_INTERACTIVE=0.
 * Collects bytes until CR/LF and runs the normal command dispatcher. It does
 * not echo, print a prompt, edit, keep history or complete; a host terminal
 * (for example tools/xcmd_tool) provides those features. */
#ifndef XCMD_ENABLE_LINE_INPUT
#define XCMD_ENABLE_LINE_INPUT  0
#endif

#if XCMD_ENABLE_INTERACTIVE && XCMD_ENABLE_LINE_INPUT
#error "XCMD_ENABLE_LINE_INPUT requires XCMD_ENABLE_INTERACTIVE=0"
#endif

/* Optional built-in "logo" command (ASCII art + __DATE__/__TIME__).
 * Off by default to keep resource-constrained device builds small. */
#ifndef XCMD_ENABLE_LOGO
#define XCMD_ENABLE_LOGO        0
#endif

/* Use the C library vsnprintf() instead of the built-in small formatter.
 * The built-in formatter avoids linking full printf on MCUs. */
#ifndef XCMD_USE_LIBC_PRINTF
#define XCMD_USE_LIBC_PRINTF    0
#endif

#if XCMD_PRINT_BUF_MAX_LENGTH <  (XCMD_LINE_MAX_LENGTH+32)
#undef XCMD_PRINT_BUF_MAX_LENGTH
#define XCMD_PRINT_BUF_MAX_LENGTH   (XCMD_LINE_MAX_LENGTH+32)
#endif 

#ifndef XCMD_DEFAULT_PROMPT
#define XCMD_DEFAULT_PROMPT     "-> "
#endif

#ifndef XCMD_IO_MAX_DEVICES
#define XCMD_IO_MAX_DEVICES     (8)
#endif

#ifdef __cplusplus
        }
#endif

#endif /* XCMD_DEFAULT_CONFG_H */

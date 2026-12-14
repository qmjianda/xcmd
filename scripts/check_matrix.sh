#!/bin/sh
# Compile-time feature matrix: ensure optional cuts still build cleanly.
set -eu
CC=${CC:-gcc}
INC="-Iinc"
fail=0

check() {
    echo "  $*"
    if ! "$@" >/tmp/xcmd-matrix.log 2>&1; then
        cat /tmp/xcmd-matrix.log >&2
        fail=1
    fi
}

echo "feature matrix check"

check "$CC" -fsyntax-only -Wall -Wextra $INC \
    -DXCMD_ENABLE_UTF8=0 src/xcmd_line_editor.c src/xcmd_key.c
check "$CC" -fsyntax-only -Wall -Wextra $INC \
    -DXCMD_ENABLE_INTERACTIVE=0 src/xcmd_session.c src/xcmd_default_cmds.c
check "$CC" -fsyntax-only -Wall -Wextra $INC \
    -DXCMD_ENABLE_INTERACTIVE=0 -DXCMD_ENABLE_LINE_INPUT=1 \
    src/xcmd_session.c src/xcmd_default_cmds.c
check "$CC" -fsyntax-only -Wall -Wextra $INC \
    -DXCMD_USE_LIBC_PRINTF=1 src/xcmd_printf.c src/xcmd_session.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs \
    -DXCMD_ENABLE_VFS_COMPLETE=0 \
    extensions/vfs/xcmd_vfs.c extensions/vfs/xcmd_vfs_cmds.c \
    extensions/vfs/xcmd_vfs_complete.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs \
    -DXCMD_ENABLE_VFS_CMD_BASIC=0 -DXCMD_ENABLE_VFS_CMD_MODIFY=0 \
    -DXCMD_ENABLE_VFS_CMD_COPY=1 extensions/vfs/xcmd_vfs_cmds.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs \
    -DXCMD_ENABLE_VFS_CMD_BASIC=0 -DXCMD_ENABLE_VFS_CMD_MODIFY=1 \
    -DXCMD_ENABLE_VFS_CMD_COPY=0 extensions/vfs/xcmd_vfs_cmds.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/debug_cmds \
    -DXCMD_ENABLE_DEBUG_MEM_READ=0 -DXCMD_ENABLE_DEBUG_MEM_WRITE=0 \
    -DXCMD_ENABLE_DEBUG_HEXDUMP=0 -DXCMD_ENABLE_DEBUG_EXEC=0 \
    extensions/debug_cmds/xcmd_debug_cmds.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/debug_cmds \
    -DXCMD_ENABLE_DEBUG_EXEC=1 extensions/debug_cmds/xcmd_debug_cmds.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/log \
    extensions/log/xcmd_log.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs -Iextensions/xfer \
    extensions/xfer/xcmd_xfer.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs -Iextensions/xfer \
    -DXCMD_ENABLE_XFER_RX=0 -DXCMD_ENABLE_XFER_TX=1 \
    extensions/xfer/xcmd_xfer.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs \
    -DXCMD_FATFS_PROFILE=0 extensions/vfs/xcmd_vfs_fatfs.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs \
    -DXCMD_FATFS_PROFILE=1 extensions/vfs/xcmd_vfs_fatfs.c
check "$CC" -fsyntax-only -Wall -Wextra $INC -Iextensions/vfs \
    -DXCMD_FATFS_PROFILE=2 extensions/vfs/xcmd_vfs_fatfs.c

if [ "$fail" -ne 0 ]; then
    echo "feature matrix check FAILED" >&2
    exit 1
fi
echo "feature matrix check OK"

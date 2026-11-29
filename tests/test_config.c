#include <assert.h>
#include <stddef.h>

#include "xcmd_line_editor.h"

/*
 * This test is compiled twice by the root Makefile:
 *   -DXCMD_LINE_MAX_LENGTH=128 -DXCMD_HISTORY_MAX_NUM=3
 *   -DXCMD_LINE_MAX_LENGTH=128 -DXCMD_HISTORY_MAX_NUM=0
 *
 * It proves that the public XCMD_* macros actually drive the editor layout.
 */
int main(void)
{
    assert(XCMD_LE_LINE_MAX_LEN == XCMD_LINE_MAX_LENGTH);
    assert(XCMD_LE_HISTORY_MAX_NUM == XCMD_HISTORY_MAX_NUM);

    assert(sizeof(((xcmd_line_editor_t *)0)->buffer) ==
           (size_t)(XCMD_LINE_MAX_LENGTH + 1));

#if XCMD_HISTORY_MAX_NUM > 0
    assert(sizeof(((xcmd_line_editor_t *)0)->history.pool) ==
           (size_t)XCMD_HISTORY_MAX_NUM * (XCMD_LINE_MAX_LENGTH + 1));
#else
    assert(XCMD_HISTORY_MAX_NUM == 0);
#endif

    return 0;
}

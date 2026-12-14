#!/bin/sh
# Enforce the five-boundary dependency rules from doc/architecture-model.md.

set -u
fail=0

check_no_match() {
    pattern="$1"
    shift
    if grep -rn "$pattern" "$@"; then
        echo "ERROR: forbidden dependency: $pattern in $*" >&2
        fail=1
    fi
}

# Kernel must not reference any extension/service.
check_no_match "extensions/" src inc

# Input and parser must stay independent of the kernel/cmd layer.
check_no_match "xcmd_session\.h\|xcmd_cmd\.h" src/xcmd_line_editor.c
check_no_match "xcmd_session\.h\|xcmd_cmd\.h" src/xcmd_parser.c
check_no_match "xcmd_session\.h\|xcmd_cmd\.h" src/xcmd_arg.c
check_no_match "xcmd_session\.h\|xcmd_cmd\.h" src/xcmd_printf.c

if [ "$fail" -ne 0 ]; then
    echo "layering check FAILED" >&2
    exit 1
fi

echo "layering check OK"

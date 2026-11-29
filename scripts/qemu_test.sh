#!/bin/sh
# Cross-build xcmd for ARM32/ARM64 Linux user-mode and run under QEMU.
# Requires: arm-linux-gnueabi-gcc, aarch64-linux-gnu-gcc, qemu-arm, qemu-aarch64.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ARM32_CC=${ARM32_CC:-arm-linux-gnueabi-gcc}
ARM64_CC=${ARM64_CC:-aarch64-linux-gnu-gcc}
QEMU_ARM=${QEMU_ARM:-qemu-arm}
QEMU_AARCH64=${QEMU_AARCH64:-qemu-aarch64}
CFLAGS=${CFLAGS:--Os -Wall -Wextra -static}

run_arch() {
    name=$1
    cc=$2
    qemu=$3
    dir="build-qemu-$name"

    echo "===== $name: build"
    make -C "$ROOT" BUILD_DIR="$dir" CC="$cc" CFLAGS="$CFLAGS" \
        "$dir/test_main" \
        "$dir/test_config_128" \
        "$dir/test_config_nohist" \
        "$dir/test_vfs_complete" \
        "$dir/test_vfs_rm" \
        "$dir/linux_min"

    echo "===== $name: unit/integration"
    for t in test_main test_config_128 test_config_nohist test_vfs_complete test_vfs_rm; do
        "$qemu" "$ROOT/$dir/$t"
    done

    echo "===== $name: interactive shell"
    printf 'help\nexit\n' | "$qemu" "$ROOT/$dir/linux_min" | grep -q "Goodbye"
}

run_arch arm32 "$ARM32_CC" "$QEMU_ARM"
run_arch arm64 "$ARM64_CC" "$QEMU_AARCH64"

echo "QEMU ARM32/ARM64 tests passed"

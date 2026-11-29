#!/bin/sh
# Manual VFS smoke test for the Linux example.
# Requires util-linux `script` (pty) and a built example/linux/xcmder.
set -e

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root/example/linux"

if [ ! -x ./xcmder ]; then
    echo "build first: make example-linux" >&2
    exit 1
fi
if ! command -v script >/dev/null 2>&1; then
    echo "util-linux 'script' is required" >&2
    exit 1
fi

{
    sleep 0.4
    printf 'ls\r';            sleep 0.2
    printf 'ls /proc\r';      sleep 0.2
    printf 'ls /dev\r';       sleep 0.2
    printf 'mkdir d\r';       sleep 0.2
    printf 'touch d/a\r';     sleep 0.2
    printf 'rm -r d\r';       sleep 0.2
    printf 'redirect_test > /long\r'; sleep 0.2
    printf 'touch /empty\r';  sleep 0.2
    printf 'cp /empty /long\r'; sleep 0.2
    printf 'ls\r';            sleep 0.2
    printf 'redirect_test > /test.txt\r'; sleep 0.2
    printf 'cat /test.txt\r'; sleep 0.2
    printf 'exit\r';          sleep 0.2
} | timeout 12 script -qec './xcmder' /dev/null

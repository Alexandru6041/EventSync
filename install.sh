#!/bin/sh
set -e
cd "$(dirname "$0")"
L=${LINUX:-$HOME/linux}
P=$PWD/patches/shared.patch

git -C "$L" apply -R --check "$P" 2>/dev/null || git -C "$L" apply "$P"
cp kernel/*.c "$L/kernel/"
cp include/linux/evsync.h "$L/include/linux/"

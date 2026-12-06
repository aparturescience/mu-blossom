#!/usr/bin/env bash
# Build BootShim with the base address the FD is copied to.
set -eo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT/BootShim"

CROSS_PREFIX="${CROSS_PREFIX:-aarch64-none-elf-}"
# Matches the working edk2-blossom configuration: the FV is 2 MiB, and
# BootShim paints a green bar at FB_BASE before jumping into it.
make CROSS_COMPILE="$CROSS_PREFIX" UEFI_BASE=0x50000000 UEFI_SIZE=0x00200000 FB_BASE=0x7EC50000
rm -f BootShim.elf

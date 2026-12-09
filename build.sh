#!/usr/bin/env bash
# Build the Blossom UEFI firmware volume.
#
#   ./build.sh                        DEBUG build, panel (framebuffer) console
#   BUILD_TARGET=RELEASE ./build.sh   release build
#   BLOSSOM_CONSOLE_UART=1 ./build.sh UART console on 0x11002000 instead
#
# Output: workspace/Build/Blossom/<TARGET>_GCC5/FV/BLOSSOM_UEFI.fd (2 MiB)
set -e
cd "$(dirname "$0")"

export CROSS_PREFIX="${CROSS_PREFIX:-aarch64-linux-gnu-}"
export BUILD_TARGET="${BUILD_TARGET:-DEBUG}"

EXTRA=""

# shellcheck disable=SC1091
source scripts/env.sh

if [ -n "${BLOSSOM_CONSOLE_UART:-}" ]; then
  EXTRA="-D BLOSSOM_CONSOLE_UART"
else
  EXTRA=""
fi

build -a AARCH64 -t GCC5 -b "$BUILD_TARGET" \
  -p Platforms/Xiaomi/blossomPkg/blossomPkg.dsc \
  $EXTRA ${EXTRA_BUILD_ARGS:-}

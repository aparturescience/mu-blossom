#!/usr/bin/env bash
# Build the Blossom UEFI firmware volume and pack it into boot-uefi.img.
#
#   ./build.sh                        DEBUG build, panel console
#   BUILD_TARGET=RELEASE ./build.sh   release build
#   BLOSSOM_CONSOLE_UART=1 ./build.sh UART console on 0x11002000 instead
#
# Output:
#   workspace/Build/Blossom/<TARGET>_GCC5/FV/BLOSSOM_UEFI.fd (2 MiB)
#   boot-uefi.img (Android boot image, RAM-bootable with fastboot boot)
set -e
cd "$(dirname "$0")"

export CROSS_PREFIX="${CROSS_PREFIX:-aarch64-linux-gnu-}"
export BUILD_TARGET="${BUILD_TARGET:-DEBUG}"

EXTRA=""
if [ -n "${BLOSSOM_CONSOLE_UART:-}" ]; then
  EXTRA="-D BLOSSOM_CONSOLE_UART"
fi

# shellcheck disable=SC1091
source scripts/env.sh

# Build the firmware volume first. If this fails, set -e stops here and no
# image is packed from a stale build.
build -a AARCH64 -t GCC5 -b "$BUILD_TARGET" \
  -p Platforms/Xiaomi/blossomPkg/blossomPkg.dsc \
  $EXTRA ${EXTRA_BUILD_ARGS:-}

# --- pack boot-uefi.img only after a successful build ---
FD="workspace/Build/Blossom/${BUILD_TARGET}_GCC5/FV/BLOSSOM_UEFI.fd"
if [ ! -f "$FD" ]; then
  echo "build.sh: firmware volume not found: $FD" >&2
  exit 1
fi
FD_SIZE="$(stat -c%s "$FD")"
if [ "$FD_SIZE" -ne 2097152 ]; then
  echo "build.sh: firmware volume size is $FD_SIZE, expected 2097152" >&2
  exit 1
fi

# BootShim must match the firmware volume size.
make -C BootShim CROSS_COMPILE="${CROSS_PREFIX}" \
  UEFI_BASE=0x50000000 UEFI_SIZE=0x00200000 FB_BASE=0x7EC50000

if [ ! -s BootShim/BootShim.bin ]; then
  echo "build.sh: BootShim/BootShim.bin missing or empty" >&2
  exit 1
fi

cat BootShim/BootShim.bin "$FD" | gzip -9 > workspace/UEFI.gz

python3 scripts/mkbootimg_v2.py \
  --kernel workspace/UEFI.gz \
  --ramdisk blobs/initramfs \
  --dtb blobs/dtb \
  --cmdline 'bootopt=64S3,32N2,64N2' \
  --base 0 --kernel_offset 0x40080000 --ramdisk_offset 0x51b00000 \
  --tags_offset 0x47880000 --second_offset 0x40f00000 --dtb_offset 0x47880000 \
  -o boot-uefi.img

echo "build.sh: packed boot-uefi.img ($(stat -c%s boot-uefi.img) bytes)"
# Building

## Prerequisites

Ubuntu 24.04:

```sh
sudo apt-get install git build-essential python3 uuid-dev acpica-tools \
  gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu
```

Two host details matter:

* `iasl` is needed for the ACPI tables. The build stops at `scripts/env.sh`
  without it.
* The BaseTools are built from C with `-Werror`. GCC 15 defaults to C23, where
  `strstr()` returns `const char *` and the tools no longer compile.
  `firstrun.sh` pins them to `-std=gnu17` for this reason.

## First run

```sh
git clone <this repo> mu-blossom
cd mu-blossom
./firstrun.sh
```

`firstrun.sh` does three things:

1. `git clone --depth 1 -b release/202511 https://github.com/microsoft/mu_basecore.git`
   when `mu_basecore/` is missing
2. `git -C mu_basecore submodule update --init --depth 1`
3. `make -C mu_basecore/BaseTools -j$(nproc) BUILD_OPTFLAGS="-O2 -std=gnu17"`

The pin is `release/202511` at `399bca7`. Change `MU_REF` to move it.

## Build the firmware

```sh
./build.sh
```

Equivalent:

```sh
export CROSS_PREFIX=aarch64-linux-gnu-
export BUILD_TARGET=DEBUG
source scripts/env.sh
build -a AARCH64 -t GCC5 -b "$BUILD_TARGET" -p Platforms/Xiaomi/blossomPkg/blossomPkg.dsc
```

Useful switches:

| Command | Result |
| --- | --- |
| `./build.sh` | DEBUG, console on the panel |
| `BUILD_TARGET=RELEASE ./build.sh` | RELEASE |
| `BLOSSOM_CONSOLE_UART=1 ./build.sh` | console on UART0 `0x11002000`, no panel text |
| `CROSS_PREFIX=aarch64-none-elf- ./build.sh` | Arm GNU toolchain instead of the distro one |

`scripts/env.sh` keeps `WORKSPACE=workspace/`, `PACKAGES_PATH` and seeds
`workspace/Conf` from the Mu templates. Mu ships `BaseTools/BuildEnv`, not
`edksetup.sh`; do not source `edksetup.sh` here.

Output: `workspace/Build/Blossom/DEBUG_GCC5/FV/BLOSSOM_UEFI.fd`, 2 MiB.

A full build takes about 13 minutes on 8 cores. Later builds only rebuild what
changed.

## Pack the boot image

`BootShim` is the `boot.img` kernel. It copies the firmware volume from the
payload to `0x50000000` and branches into it. The payload is BootShim followed
by the firmware volume, gzipped:

```sh
make -C BootShim CROSS_COMPILE=aarch64-linux-gnu- \
  UEFI_BASE=0x50000000 UEFI_SIZE=0x00200000 FB_BASE=0x7EC50000

cat BootShim/BootShim.bin \
    workspace/Build/Blossom/DEBUG_GCC5/FV/BLOSSOM_UEFI.fd | gzip -9 > workspace/UEFI.gz

python3 scripts/mkbootimg_v2.py \
  --kernel workspace/UEFI.gz \
  --ramdisk blobs/initramfs \
  --dtb blobs/dtb \
  --cmdline 'bootopt=64S3,32N2,64N2' \
  --base 0 --kernel_offset 0x40080000 --ramdisk_offset 0x51b00000 \
  --tags_offset 0x47880000 --second_offset 0x40f00000 --dtb_offset 0x47880000 \
  -o boot-uefi.img
```

`UEFI_SIZE` must equal the size of the firmware volume file (2 MiB). BootShim
copies exactly that many bytes.

The offsets match the stock boot image: LK loads the kernel at `0x40080000`.
The DTB in `blobs/` has a 64-byte MediaTek header before the real FDT.

## Run it

```sh
fastboot boot boot-uefi.img
```

This is a RAM boot. The phone flash does not change, and a normal reboot returns
to Android.

The console is on the panel. BootShim also paints a green bar at the top of the
framebuffer for half a second before it jumps, so you can see that the shim ran.

## Troubleshooting

| Message | Cause |
| --- | --- |
| `error 2000: Invalid parameter / Invalid ARCH specified` | missing `-a AARCH64` |
| `error: aarch64-linux-gnu-gcc not found in PATH` | install the cross toolchain, or set `CROSS_PREFIX` / `TOOLCHAIN_DIR` |
| `error: iasl not found in PATH` | `apt install acpica-tools` |
| BaseTools fail with `strstr` / `const char *` errors | use `firstrun.sh`, it pins `-std=gnu17` |
| `GenFds` cannot find `FvMain.Fv` | stale `workspace/Build`; delete it and rebuild |

## Clean build

```sh
rm -rf workspace/Build workspace/Conf
./firstrun.sh
./build.sh
```

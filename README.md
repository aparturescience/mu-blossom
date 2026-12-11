# blossom-uefi

Project Mu UEFI firmware for the Xiaomi Redmi 9A and Redmi 9C family
(`blossom` / `dandelion`, MediaTek MT6765 / Helio G25).

> **RAM:** This UEFI assumes a Redmi 9A with 2 GB of RAM. It has not been
> tested on other RAM configurations.

This is a working bring-up: the firmware boots from a `boot.img`, shows a
framebuffer console, runs a menu with the phone buttons, reads the eMMC and
produces ACPI tables. It does not have USB, touch or a working OS boot yet.

Nothing is written to the phone flash. `BootShim` runs as the "kernel" of a
`boot.img`, copies the firmware to `0x50000000` and jumps into it. Start it with
`fastboot boot boot-uefi.img`.

## State

Owned device, reported by the owner after `fastboot boot`:

* the firmware starts and draws the menu on the panel
* the power key and both volume keys drive the menu
* every check in the built-in *Self Test* passes

Not working yet: USB (host and device), touchscreen, SMBIOS, more than one
CPU core, and booting an OS from the eMMC. See [docs/STATUS.md](docs/STATUS.md).

## Hardware

| Item | Value |
| --- | --- |
| SoC | MediaTek MT6765 (Helio G25), 8 cores, Cortex-A53 |
| RAM | 2 GiB DDR at `0x40000000` |
| Firmware volume | `0x50000000`, 2 MiB |
| Framebuffer | `0x7EC50000`, 720x1600, 32 bpp, stride 2944 (BGRA) |
| Console | framebuffer by default, UART `0x11002000` with `BLOSSOM_CONSOLE_UART=1` |
| Interrupt controller | GICv3, distributor `0x0C000000`, redistributor `0x0C100000` |
| Arch timer PPIs | 13 / 14 / 11 / 10 |
| Watchdog | `0x10007000`, disabled in PrePi |
| Cores used | one (`PcdCoreCount = 1`) |
| eMMC | MSDC0 at `0x11230000`, read-only PIO |

## Layout

```
Platforms/Xiaomi/blossomPkg    platform: PrePi, BDS, menu, panel console, keys, ACPI, logo
Silicon/MediaTek/MT6765Pkg    SoC: memory map, UART, reset, MSDC0, USB PHY, PCDs
BootShim                      copies the firmware volume to 0x50000000 and jumps
blobs                         dtb and initramfs for the boot image
scripts                       env.sh, mkbootimg_v2.py
```

The firmware core is `microsoft/mu_basecore` at `release/202511`
(`399bca7`). `firstrun.sh` clones it, it is not committed here.

This tree is **not** a fork of [Project-Silicium/Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium).
It builds on the same Microsoft Project Mu base core, but the platform and the
silicon package are written for this device. See
[docs/MU-SILICIUM.md](docs/MU-SILICIUM.md) for the details, and
[docs/PORTING.md](docs/PORTING.md) for the move to the Mu-Silicium layout.

## Build

Host needs a native compiler, `gcc-aarch64-linux-gnu`, `iasl`, `python3` and
`uuid-dev`.

```sh
./firstrun.sh          # once: clone mu_basecore at the pin, build BaseTools
./build.sh             # DEBUG, panel console
BUILD_TARGET=RELEASE ./build.sh
```

Output: `workspace/Build/Blossom/DEBUG_GCC5/FV/BLOSSOM_UEFI.fd` (2 MiB, padded).

Full steps, the boot image packer and the packing parameters are in
[docs/BUILD.md](docs/BUILD.md).

## Documentation

* [docs/BUILD.md](docs/BUILD.md) - build and pack the boot image
* [docs/STATUS.md](docs/STATUS.md) - what works, what does not, how it was checked
* [docs/ROADMAP.md](docs/ROADMAP.md) - suggested fixes and features, with where to start
* [docs/MU-SILICIUM.md](docs/MU-SILICIUM.md) - which Mu this is, and the Mu-Silicium port

## Credits

* [ajejdsn/edk2-blossom](https://github.com/ajejdsn/edk2-blossom) - the first
  MT6765 port for this device. The memory map, panel setup and device quirks
  come from there.
* [microsoft/mu_basecore](https://github.com/microsoft/mu_basecore) - Project Mu.
* `lk-mt6765` (littlekernel copy of the stock boot loader) - used as the
  reference for the SoC registers.

License: BSD-2-Clause-Patent, as Project Mu.

# mu-blossom

Project Mu (arm-tiano, `release/202511`) UEFI firmware for the Xiaomi Redmi 9A
(`blossom`, MediaTek MT6765 / Helio G25).

The memory map, framebuffer setup and device quirks come from
[ajejdsn/edk2-blossom](https://github.com/ajejdsn/edk2-blossom), which is the
known-working port for this device. This tree rebuilds that platform on top of
`mu_basecore` and fixes what broke in the move.

Nothing is flashed to the phone. `BootShim` runs as the "kernel" of a
`boot.img`, copies the firmware volume to `0x50000000` and jumps into it.

## Device configuration

| Item | Value |
| --- | --- |
| DDR | 2 GiB at `0x40000000` |
| Firmware volume | `0x50000000`, 16 MiB window |
| Framebuffer | `0x7EC50000`, 720x1600, 32 bpp, stride 2944 (BGRA) |
| Console | framebuffer by default, `./build.sh uart` for `0x11002000` |
| Interrupt controller | GICv3, distributor `0x0C000000`, redistributor `0x0C100000` |
| Arch timer PPIs | 13 / 14 / 11 / 10 |
| Watchdog | disabled in PrePi (`0x10007000`) |
| Cores | UEFI runs on one core (`PcdCoreCount = 1`) |

## Layout

```
Platform/Xiaomi/BlossomPkg    platform: PrePi, BDS, panel/FB console, ACPI, logo
Silicon/MediaTek/MT6765Pkg    SoC: memory map, UART, MP core, DXE glue, PSCI reset
BootShim                      copies the FV to 0x50000000 and jumps
blobs                         dtb + empty initramfs for the boot image
scripts                       env.sh, mkbootimg_v2.py
mu_basecore                   submodule, Project Mu release/202511
```

`mu_silicon_arm_tiano` no longer exists as a separate repo: ARM packages live in
`mu_basecore` on this branch, so the DSC pulls `ArmPkg`, `ArmPlatformPkg` and
`EmbeddedPkg` from there.

## Building

Host packages: `gcc-aarch64-none-elf` (Arm GNU 13.3 works), `iasl`, `python3`,
`uuid-dev`, plus `m4`, `bison`, `flex`, `git`, `make`.

```sh
git submodule update --init --recursive
./firstrun.sh            # seeds workspace/Conf and builds BaseTools
./build.sh               # framebuffer console
./build.sh uart          # UART console on 0x11002000
BUILD_TARGET=RELEASE ./build.sh
```

`scripts/env.sh` must stay `set +u` friendly: Mu ships no `edksetup.sh`, only
`BaseTools/BuildEnv`.

Outputs:

* `workspace/Build/Blossom/<TARGET>_GCC5/FV/BLOSSOM_UEFI.fd` (padded to 16 MiB)
* `workspace/UEFI.gz` — `BootShim.bin` + FD, gzipped
* `boot-uefi.img` — header v2 boot image (kernel = `UEFI.gz`, dtb from `blobs/`)

`mkbootimg` is used when it is on `PATH`; otherwise `scripts/mkbootimg_v2.py`
writes the same header (checked by round-tripping through AOSP `unpackbootimg`).

```sh
fastboot boot boot-uefi.img     # RAM-boot only, does not touch the phone's flash
```

## What changed from the fork, and why

1. **Boot image was truncated.** `edk2-blossom` declares a 16 MiB firmware
   device (`PcdFdSize 0x01000000`, FDF region `0x01000000`) but builds BootShim
   with `UEFI_SIZE=0x00200000`, so only the first 2 MiB of the FD was ever
   copied to `0x50000000`. Here the FD is padded to the declared size (0xFF,
   matching erase polarity) and BootShim copies the full 16 MiB.
2. **The GIC driver must match the SoC.** The device tree reports
   `arm,gic-v3` with the distributor at `0x0C000000` and the redistributor
   window at `0x0C100000`. A GICv2-only driver initialises a controller that
   does not exist here, which is how you get a firmware with no timer
   interrupts. The version-detecting `ArmGicDxe` is used, and the CPU interface
   base is back to `0x0C100000` (the value the original MT6765 port used) for a
   GICv2 fallback.
3. **SMBIOS tables no longer match the structures.** `SmbiosPlatformDxe.c` is
   built from positional initializers written against the 2023 SMBIOS
   structures; under Mu's `MdePkg` the fields moved and the compiler rejects
   the bitfield values (`unsigned char:1` overflow). Rather than emit garbage
   tables, the driver is left out of the DSC/FDF until it is rewritten with
   designated initializers.
4. **Mu API moves.** `ArmMmuLib.h` lives in `UefiCpuPkg`; `AsmMacroIoLibV8.h`
   became `AsmMacroLib.h`; `Chipset/AArch64.h` became `AArch64.h`;
   `ArmInvalidateDataCache` no longer exists (PrePi already disables caches and
   MMU, so the call was dropped); `PlatformBootManagerLib` gained the
   `PlatformBootManagerBdsEntry` / `ProcessBootCompletion` / `PriorityBoot` /
   `Deadloop` / `OnDemandConInConnect` hooks, implemented as no-ops here.
5. **Mu requires a reset library.** `MtkHwResetSystemLib` implements
   `HwResetSystemLib` with PSCI `SYSTEM_OFF`/`SYSTEM_RESET` over SMC.
6. **Console drivers.** The vendored 2023 `ConSplitterDxe`/`GraphicsConsoleDxe`
   differ from `MdeModulePkg` only by UGA support, so the Mu versions are used.
7. **Debris not carried over.** The fork has two committed build logs named
   `24` and `4`, and its BootShim paints the first frames green and spins for
   0.5 s before jumping — useful bring-up aids, not firmware.

## Known limitations

* SMBIOS is not produced (see above).
* Only the boot core is started; the MADT describes that one core.
* `boot-uefi.img` was built and unpacked/verified here, but **nothing has been
  run on a phone from this tree**. Treat the first `fastboot boot` as a test.
* The framebuffer console assumes the 720x1600 panel and stride 2944; a
  different panel variant needs its own PCDs.

# Which Mu is this?

Short answer: the base core is genuine Microsoft Project Mu. The platform is
not from Mu-Silicium. It is not an EDK II tree renamed to look like Mu.

## Evidence

* `firstrun.sh` clones `https://github.com/microsoft/mu_basecore.git` at
  `release/202511`, commit `399bca7` (2026-11-20). That is where `MdePkg`,
  `MdeModulePkg`, `ArmPkg`, `ArmPlatformPkg`, `EmbeddedPkg`, `FatPkg`,
  `ShellPkg`, `NetworkPkg`, `UefiCpuPkg` and the BaseTools come from in the
  build log.
* The build uses Mu's own environment: `BaseTools/BuildEnv` (Mu ships no
  `edksetup.sh`), `workspace/Conf` seeded from the Mu templates, and Mu's
  `GCC5` toolchain definition.
* The DSC contains Mu-required library classes that upstream EDK II does not
  demand in the same way, for example `HwResetSystemLib`
  (`MtkHwResetSystemLib`), `StackCheckLib`, `MemoryTypeInfoSecVarCheckLib`,
  `CapsulePersistLib`, `DeviceStateLib`. The tree had to implement
  `HwResetSystemLib` and add the newer `PlatformBootManagerLib` hooks
  (`PlatformBootManagerBdsEntry`, `ProcessBootCompletion`, `PriorityBoot`,
  `Deadloop`, `OnDemandConInConnect`) to link against this base core.
* The platform package moved with the base core: `ArmMmuLib.h` now lives in
  `UefiCpuPkg`, `AsmMacroIoLibV8.h` became `AsmMacroLib.h`, `Chipset/AArch64.h`
  became `AArch64.h`. Those are Mu changes, not EDK II 2023 changes.

## What Mu-Silicium is, and why this is not it

[Project-Silicium/Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium)
is a separate project: a fork of WOA-Project's `mu_andromeda_platforms` that
ports Project Mu to many phones. Its tree looks like this:

```
BootShim/  Common/  Features/  Mu_Basecore/  Platforms/<Vendor>/<device>Pkg
Resources/ Silicon/ Silicium-ACPI/ build_uefi.sh  setup_env.sh
```

This tree has none of `Common/`, `Features/`, `Silicium-ACPI/`, `Resources/`
or `build_uefi.sh`, and there is no Silicium code in the build. It now uses the
same `Platforms/<Vendor>/<device>Pkg` and `Silicon/<Vendor>/<SoCPkg>` layout,
see [PORTING.md](PORTING.md).

Mu-Silicium does support MediaTek: `Silicon/MediaTek/` holds `MT6735Pkg`,
`MT6768Pkg`, `MT6789Pkg` and `MediaTekPkg`. There is no `MT6765Pkg`, so this
device is not supported there today.

## Options

### A. Stay an independent Mu platform (what the tree does now)

Keep `mu_basecore` as the only Mu dependency. Clean, small, easy to review,
and the device port (`MT6765Pkg`, `BlossomPkg`) stays readable.

Cost: no shared drivers with other phones, and the tree must repeat work that
Mu-Silicium already did (I2C, PMIC, USB helpers, ACPI generators).

### B. Port this platform into Mu-Silicium

Add the work as a fork or a pull request:

```
Silicon/MediaTek/MT6765Pkg/          (move from Silicon/MediaTek/MT6765Pkg)
Platforms/Xiaomi/blossomPkg/         (move from Platforms/Xiaomi/blossomPkg)
```

and switch the build to `build_uefi.sh` + `Mu_Basecore` at the pin Mu-Silicium
uses. The parts that must be rewritten to Silicium conventions:

* boot path: Silicium `BootShim` and its `BootShim/UEFI.gzip` layout instead of
  ours (`BootShim.bin` + FD, both gzip'd into the kernel)
* `Common/` libraries: memory map, `MemoryInitPeiLib`, `PlatformBootManagerLib`
  hooks exist there for other SoCs
* ACPI: `Silicium-ACPI` generates the tables from ASL per SoC, ours hand-builds
  FADT/MADT/GTDT/SPCR/DBG2 in C
* `Status.md` entry and a `build_uefi.sh` device list entry

Cost: the base core becomes a moving target (Mu-Silicium tracks newer Mu
releases), and a rebase is needed every time. Benefit: shared code, community
review, and an MT6765 package others can reuse.

### C. Do B later

Land the fixes in this tree first (USB, touch, SMBIOS), then port. The platform
package is the smallest part to move; the drivers are portable either way.

Recommendation: C. Finish one working feature in this tree, then move. Porting
now would mix two problems: the port and the bring-up.

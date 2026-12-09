# Porting to Mu-Silicium

This tree is now laid out like [Project-Silicium/Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium)
so that the work can move there later. The layout is one step of a port, not a
port: the firmware still builds against `mu_basecore` only, and none of the
Mu-Silicium `Common/`, `Features/` or `Silicium-ACPI/` code is used here.

## What changed for the layout

| Before | Now | Why |
| --- | --- | --- |
| `Platform/Xiaomi/BlossomPkg` | `Platforms/Xiaomi/blossomPkg` | Mu-Silicium names the top folder `Platforms/` and the device folder with a lower-case device code, for example `Platforms/Xiaomi/ginkgoPkg` |
| `BlossomPkg.dsc`, `.fdf`, `.dec` | `blossomPkg.dsc`, `.fdf`, `.dec` | same rule |
| SoC drivers listed in the platform DSC | `Silicon/MediaTek/MT6765Pkg/MT6765Pkg.dsc.inc` | Mu-Silicium keeps the SoC components in the SoC package (`MT6768Pkg.dsc.inc`), the platform only includes it |

`Silicon/MediaTek/MT6765Pkg` was already in the right place and keeps its name.

## What is done

* the layout and the SoC include above
* `Silicon/MediaTek/MT6765Pkg/Drivers/MtUsbPhyDxe`: the USB2 PHY power-on
  sequence from `lk/platform/mt6765/mt_musb/mt_musbphy.c`
* PCDs for the two USB register windows and the PHY, taken from the stock DTB
  and from the stock boot loader

`MtUsbPhyDxe` is built but not in `blossomPkg.fdf`. Add its INF to the FDF only
after a test on the phone shows the revision field reads back as `0x40`.

## What is not done

* no USB controller, no `EFI_USB2_HC_PROTOCOL`: the `UsbBusDxe` stack in the FDF
  still has nothing below it
* no I2C and no touch driver
* no `Status.md` or `build_uefi.sh` device entry; those files live in Mu-Silicium
* the boot path and the ACPI tables still use this tree's own code

## Order that gives the least risk

1. finish USB on this tree (controller, then a test with `UsbKbDxe`)
2. finish touch on this tree (I2C, then the panel's touch chip)
3. only then move the two packages into a Mu-Silicium fork, replace our boot
   path and ACPI with the Silicium ones, and open a pull request

A port that lands in Mu-Silicium before USB and touch work only moves bugs into
a tree with more users.

## Rules for the next steps

* one driver per commit, each with the file and the function it came from
* keep register bases in the SoC `.dec` as PCDs, not as literals in the driver
* add a driver to the FDF only after a test on the phone
* say in the commit message what was tested and what was not

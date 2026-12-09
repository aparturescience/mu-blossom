# Status

Checked on the owner's phone (Redmi 9A, `dandelion`, 2 GiB) unless marked
otherwise. "Reported" means the owner saw it after `fastboot boot`; nothing here
was checked in an emulator.

## Works

| Item | How it was checked |
| --- | --- |
| Firmware entry and DXE hand-over | BootShim bar, then the menu appears |
| Panel console | text on the 720x1600 panel |
| Graphics output protocol | Self Test: `Graphics output` ok |
| Power key, volume up, volume down | menu navigation, all three keys |
| Timer interrupts (10 ms) | Self Test: `Timer interrupts` ok |
| `Stall()` timing | Self Test: `Stall (100 ms) timing` ok |
| Memory allocation and memory map | Self Test: `Memory allocation + read back`, `Memory map (sorted, no overlap)` ok |
| Architectural protocols | Self Test: 13 protocols present, ok |
| ACPI tables and checksums | Self Test: `ACPI tables + checksums` ok |
| eMMC block reads | Self Test: `Block device reads` ok |
| Variable store | Self Test: `Variable store (set/get/delete)` ok |
| Real time clock | Self Test: `Real time clock` ok |
| Watchdog disable | Self Test: `Watchdog timer disable` ok |

The ACPI tables that are produced: DSDT, FADT, MADT, GTDT, SPCR, DBG2, and a
root PCI SSDT.

## Does not work

| Item | State |
| --- | --- |
| USB host (keyboard, stick, hub) | no controller driver. `UsbBusDxe`, `UsbKbDxe`, `UsbMouseDxe` and `UsbMassStorageDxe` are in the FDF, but nothing brings up the MT6765 USB controller, so nothing enumerates. `MtUsbPhyDxe` powers the PHY only; it is not in the FDF and was never run on a phone. |
| USB device mode (fastboot over USB) | `FastbootTransportUsbDxe` is in the FDF without a USB device driver below it. |
| Touchscreen | no I2C driver and no touch driver. The panel's touch node is `mediatek,touch` in the stock DTB; the chip, bus and GPIOs are not wired into the firmware. |
| SMBIOS | the 2023 `SmbiosPlatformDxe` used positional initializers that no longer match Mu's structures. It is left out of the FDF instead of producing broken tables. |
| More than one CPU core | PrePi starts the boot core only; the MADT describes one core. |
| OS boot | the menu has an XNU hand-off entry, but XNU does not reach a working state on this firmware. No Windows or Linux EFI boot was tried from this tree. |
| Writing to the eMMC | `Msdc0ProbeDxe` is a read-only PIO path. No writes, no partition changes. |
| Backlight control, brightness | the panel is set up by LK; the firmware does not touch brightness. |
| Battery state, charging | not implemented. |

## Not checked

* a second device or a different panel variant
* RELEASE builds on hardware (the owner runs DEBUG)
* the UART console build on hardware
* anything after a full power cycle with the boot image flashed to `boot`

## Known gaps in this documentation

* `README.md` in the previous history claimed the firmware volume was 16 MiB
  and that BootShim copies 16 MiB. The build produces 2 MiB and BootShim is
  built with `UEFI_SIZE=0x00200000`. The 2 MiB values are the ones that work.
* The same text claimed the green BootShim bar had been removed. It is still in
  `BootShim/BootShim.S` and still runs.

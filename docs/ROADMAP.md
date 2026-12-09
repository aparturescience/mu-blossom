# Suggestions

The owner asked for suggestions only; nothing here is started. Items are in the
order that gives the most useful firmware for the least risk.

Source of reference code: `lk-mt6765` is a copy of the stock MediaTek boot
loader. Its `platform/mt6765` and `platform/common` trees know the real
registers for this SoC, and its `dev` tree has the panel, keypad and USB code.
The stock firmware sources (`vendor/mediatek`) use the same names.

## 1. USB host (keyboard and mass storage)

Why first: it is the difference between a demo and a usable firmware. A USB
keyboard gives the menu real input, and a stick gives a place to load an OS
image from.

What is there now: the EDK II USB stack is in the FDF. What is missing is the
controller. The DTB says the controller is `usb0@11200000` with
`mediatek,mt6765-usb20`; the USB PHY SIF is at `0x11210000`. The stock boot
loader brings it up in `lk/platform/common/mt_ssusb/mt_ssusb.c` and its IPPC
registers, and `lk/platform/mt6765/mt_musb/mt_musbphy.c` for the PHY.

Work:

1. the PHY power-on is done in `Silicon/MediaTek/MT6765Pkg/Drivers/MtUsbPhyDxe`
   (built, not in the FDF, not tested). Next: the IPPC/QMU controller init from
   `mt_ssusb.c`, and the two register windows in the memory map
2. add `MdeModulePkg/Bus/Pci/XhciDxe` or the MUSB host driver, depending on
   which controller mode the port exposes
3. confirm with `UsbKbDxe` in the Self Test: the menu should list the keyboard
   and the USB bus should show one controller

Risk: medium. The 3.3 V `ldo_vusb33` rail comes from the MT6357 PMIC over pwrap;
if it is off, the port stays dead.

## 2. Touchscreen

Why: the phone has no other input when the buttons are not enough, and a
touch UI (or just a button list) makes the menu usable.

Needs three layers:

1. **I2C master.** The stock boot loader has `lk/platform/mt6765/mt_i2c.c`
   (I2C0..I2C3 at `0x11007000`-style windows). Port that as an I2C host
   controller on top of `EmbeddedPkg` `I2cBusConfigurationManagement` or a small
   custom driver.
2. **Pin setup.** The touch reset and interrupt GPIOs and the bus muxing are in
   the stock DTB and in `pinctrl@1000b000`. The GPIO block is `gpio@10005000`,
   the same one `BlossomKeyDxe` already uses.
3. **Touch driver.** The chip is not named in the DTB we ship (`mediatek,touch`
   is a generic node). Read the chip ID from `/sys/bus/i2c/devices` on a rooted
   phone, or from the stock kernel defconfig, before writing the driver. Then a
   `SimplePointer` producer is enough for the menu.

Risk: medium. I2C is simple; the panel variant and the chip are the unknown.

## 3. SMBIOS

Why: a real firmware advertises the board. Some OS installers read SMBIOS and
will not boot without it.

`SmbiosPlatformDxe.c` is in the tree but not in the FDF. It uses positional
initializers that do not match the current structures in Mu's `MdePkg`. Rewrite
it with designated initializers, keep the out-of-band field order from
`Smbios.h`, then add the INF back to the `blossomPkg.fdf` and run
`dmidecode` from a Linux live image to check the result.

Risk: low. No hardware registers involved.

## 4. More CPU cores

Why: Windows and Linux expect all cores in the MADT, and a single-core firmware
is slow for image loading.

PrePi starts one core. `PcdCoreCount = 1`, and the MADT describes one core.
Starting the others needs a PSCI `CPU_ON` call per core, a spin table or a PSCI
based `ArmPsciMpCoreInfo`, then the ARM MP Core DXE. The GIC driver already
handles GICv3 redistributors.

Risk: high. A wrong PSCI call on a secondary core hangs the phone with no
output.

## 5. Boot an OS from the eMMC

Why: the point of the firmware.

Today the only storage path is a read-only PIO MSDC0 driver, used by the Self
Test. To boot:

1. make `Msdc0ProbeDxe` a full `MmcHost` producer (interrupts, DMA, writes),
   then `MdeModulePkg` `MmcDxe` and `FatPkg` can mount an ESP on the userdata or
   an SD card partition
2. add `BdsDxe` boot options for `\EFI\BOOT\BOOTAA64.EFI`
3. keep writes opt-in: a `PCD` that defaults to read-only, so a bug cannot
   damage the phone's partitions

Risk: high. This is block writes to the user's phone.

## 6. Smaller items

* **Battery and charging state in the menu.** The MT6357 fuel gauge is read over
  pwrap, which `BlossomKeyDxe` already talks to.
* **Brightness keys.** The MT6357 backlight is a PWM channel; the stock boot
  loader sets it in `lk/dev/lcm`.
* **RELEASE build check.** `BUILD_TARGET=RELEASE ./build.sh` builds, but was not
  run on hardware. It may show different timing behaviour.
* **Second panel variant.** The console assumes 720x1600, stride 2944, at
  `0x7EC50000`. Make the panel PCDs (size, stride, base) so a different variant
  is one `-D` away.
* **Crash reporting.** Mu has `AdvLoggerPkg` and `MsWheaPkg`, but they are not
  in `mu_basecore`. A small crash dump into a fixed DRAM page would help the
  next bring-up, the same idea as the XNU checkpoint ladder.

## What not to do

* Do not add a flash write path before the eMMC driver is stable.
* Do not enable `PcdCoreCount > 1` before PSCI is proven on one core.
* Do not chase the XNU hand-off until USB or storage can load a payload; the
  hand-off code cannot be debugged without a way to read a log back.

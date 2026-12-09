/** @file
  USB2 PHY power-on for the MediaTek MT6765.

  Ported from lk/platform/mt6765/mt_musb/mt_musbphy.c, function
  mt_usb_phy_poweron(), non-FPGA path. The sequence clears the UART and GPIO
  overrides that the boot loader leaves on the PHY, turns off the BC 1.1
  switch, enables the VBUS comparator and writes the PHY revision field.

  Limits of this first step:
  * the controller (IPPC, QMU, MAC) is not programmed, so no port is usable;
  * the USB clock gate and the ldo_vusb33 rail are not touched. If a read-back
    of register 0x18 does not show 0x40 in bits 24..31, a clock or rail is off;
  * nothing was checked on a phone. The driver is in the DSC but not in the
    FDF, so it does not run yet.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/PcdLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiDriverEntryPoint.h>

//
// PHY register offsets. The stock boot loader uses 32-bit accesses here.
//
#define USBPHY_REV              0x18
#define USBPHY_CTRL             0x20
#define USBPHY_POWER            0x68
#define USBPHY_UART             0x6C

#define USBPHY_REV_MASK         0xFF000000U
#define USBPHY_REV_6765         0x40000000U

//
// USBPHY_REV (0x18)
//
#define REV_BC11_SW_EN          BIT23
#define REV_OTG_VBUSCMP_EN      BIT20

//
// USBPHY_CTRL (0x20)
//
#define CTRL_GPIO_MODE          BIT8
#define CTRL_GPIO_CTL           BIT9
#define CTRL_DP_100K_EN         BIT16
#define CTRL_DM_100K_EN         BIT17
#define CTRL_DP_100K_MODE       BIT18

//
// USBPHY_POWER (0x68)
//
#define POWER_FORCE_SUSPENDM    BIT18

//
// USBPHY_UART (0x6C)
//
#define UART_FORCE_UART_EN      BIT16

STATIC
UINT32
PhyRead32 (
  IN UINTN  Offset
  )
{
  return MmioRead32 ((UINTN)PcdGet64 (PcdUsbPhyBase) + Offset);
}

STATIC
VOID
PhyWrite32 (
  IN UINTN   Offset,
  IN UINT32  Value
  )
{
  MmioWrite32 ((UINTN)PcdGet64 (PcdUsbPhyBase) + Offset, Value);
}

STATIC
VOID
PhySet32 (
  IN UINTN   Offset,
  IN UINT32  Mask
  )
{
  PhyWrite32 (Offset, PhyRead32 (Offset) | Mask);
}

STATIC
VOID
PhyClear32 (
  IN UINTN   Offset,
  IN UINT32  Mask
  )
{
  PhyWrite32 (Offset, PhyRead32 (Offset) & ~Mask);
}

/**
  Power on the USB2 PHY. Same order as the stock boot loader.
**/
STATIC
VOID
MtUsbPhyPowerOn (
  VOID
  )
{
  //
  // Leave UART mode.
  //
  PhyClear32 (USBPHY_POWER, BIT26);            // force_uart_en
  PhyClear32 (USBPHY_UART, UART_FORCE_UART_EN);

  //
  // Leave GPIO mode.
  //
  PhyClear32 (USBPHY_CTRL, CTRL_GPIO_CTL | CTRL_GPIO_MODE);

  //
  // No BC 1.1 switch.
  //
  PhyClear32 (USBPHY_REV, REV_BC11_SW_EN);

  //
  // DP 100k mode on, DP/DM 100k enable off, VBUS comparator on.
  //
  PhySet32 (USBPHY_CTRL, CTRL_DP_100K_MODE);
  PhyClear32 (USBPHY_CTRL, CTRL_DP_100K_EN | CTRL_DM_100K_EN);
  PhySet32 (USBPHY_REV, REV_OTG_VBUSCMP_EN);

  //
  // Release suspend.
  //
  PhyClear32 (USBPHY_POWER, POWER_FORCE_SUSPENDM);

  //
  // PHY revision field.
  //
  PhyClear32 (USBPHY_REV, USBPHY_REV_MASK);
  PhySet32 (USBPHY_REV, USBPHY_REV_6765);

  MicroSecondDelay (800);
}

/**
  Driver entry point. Powers the PHY and prints what the registers report.
**/
EFI_STATUS
EFIAPI
MtUsbPhyEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  UINT32  Rev;

  MtUsbPhyPowerOn ();

  Rev = PhyRead32 (USBPHY_REV);

  DEBUG ((
    DEBUG_INFO,
    "MtUsbPhy: base 0x%lx rev 0x%08x (revision field 0x%02x, expect 0x40)\n",
    (UINT64)PcdGet64 (PcdUsbPhyBase),
    Rev,
    (Rev & USBPHY_REV_MASK) >> 24
    ));

  if ((Rev & USBPHY_REV_MASK) != USBPHY_REV_6765) {
    DEBUG ((DEBUG_WARN, "MtUsbPhy: revision field wrong, check the USB clock and ldo_vusb33\n"));
  }

  return EFI_SUCCESS;
}

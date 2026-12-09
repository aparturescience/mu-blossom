##
#  MediaTek MT6765 silicon package.
#
#  Include this file from a platform DSC. It brings in the drivers that are a
#  property of the SoC, in the same way MT6768Pkg.dsc.inc does in Mu-Silicium.
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
##

[Components]
  #
  # SoC services: memory map report, hardware reset.
  #
  Silicon/MediaTek/MT6765Pkg/Drivers/MT6765PkgDxe/MT6765PkgDxe.inf

  #
  # eMMC host controller (MSDC0, 0x11230000), read-only PIO.
  #
  Silicon/MediaTek/MT6765Pkg/Drivers/Msdc0ProbeDxe/Msdc0ProbeDxe.inf

  #
  # USB2 PHY power-on. Ported from the stock boot loader, see the driver
  # header. It is built but not yet in blossomPkg.fdf: add the INF to the FDF
  # only after a test on the phone.
  #
  Silicon/MediaTek/MT6765Pkg/Drivers/MtUsbPhyDxe/MtUsbPhyDxe.inf

/** @file
  PSCI reset implementation for the MediaTek MT6765.

  Project Mu's ResetSystemRuntimeDxe consumes the HwResetSystemLib class, and
  mu_basecore no longer ships an instance of it. On this SoC the reset paths
  live in ATF, so everything is forwarded over PSCI SMC calls.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/ArmSmcLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/ResetSystemLib.h>

#define PSCI_SYSTEM_OFF    0x84000008
#define PSCI_SYSTEM_RESET  0x84000009

STATIC
VOID
PsciCall (
  IN UINTN  Function
  )
{
  ARM_SMC_ARGS  Args;

  ZeroMem (&Args, sizeof (Args));
  Args.Arg0 = Function;
  ArmCallSmc (&Args);

  /* PSCI SYSTEM_OFF/RESET do not return; ATF may fail the call instead. */
  DEBUG ((DEBUG_ERROR, "MT6765: PSCI function 0x%x returned\n", Function));
  CpuDeadLoop ();
}

VOID
EFIAPI
ResetCold (
  VOID
  )
{
  PsciCall (PSCI_SYSTEM_RESET);
}

VOID
EFIAPI
ResetWarm (
  VOID
  )
{
  PsciCall (PSCI_SYSTEM_RESET);
}

VOID
EFIAPI
ResetShutdown (
  VOID
  )
{
  PsciCall (PSCI_SYSTEM_OFF);
}

VOID
EFIAPI
ResetPlatformSpecific (
  IN UINTN  DataSize,
  IN VOID   *ResetData
  )
{
  PsciCall (PSCI_SYSTEM_RESET);
}

VOID
EFIAPI
ResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  switch (ResetType) {
    case EfiResetCold:
    case EfiResetWarm:
      PsciCall (PSCI_SYSTEM_RESET);
      break;
    case EfiResetShutdown:
      PsciCall (PSCI_SYSTEM_OFF);
      break;
    case EfiResetPlatformSpecific:
    default:
      PsciCall (PSCI_SYSTEM_RESET);
      break;
  }
}

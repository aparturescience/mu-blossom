/**

  Copyright (c) 2011-2017, ARM Limited. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiPei.h>

#include <Library/CacheMaintenanceLib.h>
#include <Library/DebugAgentLib.h>
#include <Library/PrePiLib.h>
#include <Library/PrintLib.h>
#include <Library/PrePiHobListPointerLib.h>
#include <Library/TimerLib.h>
#include <Library/PerformanceLib.h>

#include <Ppi/GuidedSectionExtraction.h>
#include <Ppi/ArmMpCoreInfo.h>
#include <Ppi/SecPerformance.h>

#include "PrePi.h"

VOID EFIAPI ProcessLibraryConstructorList(VOID);

char* uart_reg0 = (char*)0x11002000;
char* uart_reg1 = (char*)0x11002014;

volatile UINT32* wdt_mode_reg = (volatile UINT32*)0x10007000;

VOID DisableWDT()
{
  UINT32 reg = *wdt_mode_reg;
  reg &= ~(1u << 0);   // clear EN (bit 0)
  reg |= 0x22000000u;  // MTK key
  *wdt_mode_reg = reg;
}

void PrintUart(char* str) {
    char c = str[0];
    int i = 0;
    while(c) {
    	while ( !((*uart_reg1) & 0x20) ) {}
		*uart_reg0 = c;
        c = str[++i];
    }
}


VOID UartInit(VOID)
{
  //PrintUart("Initializing SerialPort\r\n");
  SerialPortInitialize();
  //PrintUart("SerialPort initialized\r\n");

  DEBUG((EFI_D_INFO, "\nEDK II on Memetek MT6765 (AArch64)\n"));
  DEBUG(
      (EFI_D_INFO, "Firmware version %s built %a %a\n\n",
       (CHAR16 *)PcdGetPtr(PcdFirmwareVersionString), __TIME__, __DATE__));
}

VOID Main (IN  UINT64  StartTimeStamp)
{
  EFI_HOB_HANDOFF_INFO_TABLE  *HobList;
  EFI_STATUS                  Status;

  UINTN MemoryBase     = 0;
  UINTN MemorySize     = 0;
  UINTN UefiMemoryBase = 0;
  UINTN UefiMemorySize = 0;
  UINTN StacksBase     = 0;
  UINTN StacksSize     = 0;

  // Architecture-specific initialization
  // Enable Floating Point
  ArmEnableVFP();

  /* Enable program flow prediction, if supported */
  ArmEnableBranchPrediction();

  // Declare UEFI region
  MemoryBase     = FixedPcdGet32(PcdSystemMemoryBase);
  MemorySize     = FixedPcdGet32(PcdSystemMemorySize);
  UefiMemoryBase = FixedPcdGet32(PcdUefiMemPoolBase);
  UefiMemorySize = FixedPcdGet32(PcdUefiMemPoolSize);
  StacksSize     = FixedPcdGet32(PcdPrePiStackSize);
  StacksBase     = UefiMemoryBase + UefiMemorySize - StacksSize;

  DEBUG(
      (EFI_D_INFO | EFI_D_LOAD,
       "UEFI Memory Base = 0x%llx, Size = 0x%llx, Stack Base = 0x%llx, Stack "
       "Size = 0x%llx\n",
       (VOID *)UefiMemoryBase, UefiMemorySize, (VOID *)StacksBase, StacksSize));

  // Declare the PI/UEFI memory region
  // Set up HOB
  HobList = HobConstructor(
      (VOID *)UefiMemoryBase, UefiMemorySize, (VOID *)UefiMemoryBase,
      (VOID *)StacksBase);
  PrePeiSetHobList (HobList);

  // Invalidate cache
  InvalidateDataCacheRange(
      (VOID *)(UINTN)PcdGet64(PcdFdBaseAddress), PcdGet32(PcdFdSize));

  // Initialize MMU
  Status = MemoryPeim(UefiMemoryBase, UefiMemorySize);

  if (EFI_ERROR(Status)) {
    DEBUG((EFI_D_ERROR, "Failed to configure MMU\n"));
    CpuDeadLoop();
  }

  DEBUG((EFI_D_LOAD | EFI_D_INFO, "MMU configured from device config\n"));

  // Add HOBs
  BuildStackHob ((UINTN)StacksBase, StacksSize);

  // TODO: Call CpuPei as a library
  BuildCpuHob (40, PcdGet8 (PcdPrePiCpuIoSize));

  // Set the Boot Mode
  SetBootMode (BOOT_WITH_FULL_CONFIGURATION);

  // Initialize Platform HOBs (CpuHob and FvHob)
  Status = PlatformPeim ();
  ASSERT_EFI_ERROR (Status);

  // Now, the HOB List has been initialized, we can register performance information
  //PERF_START (NULL, "PEI", NULL, StartTimeStamp);

  // SEC phase needs to run library constructors by hand.
  ProcessLibraryConstructorList ();

  // Assume the FV that contains the SEC (our code) also contains a compressed FV.
  Status = DecompressFirstFv ();
  ASSERT_EFI_ERROR (Status);

  // Load the DXE Core and transfer control to it
  Status = LoadDxeCoreFromFv (NULL, 0);
  ASSERT_EFI_ERROR (Status);
}

VOID
CEntryPoint ()
{
  volatile UINT32 *fb = (volatile UINT32 *)0x7EC50000;

  // Stage 0: reached CEntryPoint - paint whole screen blue.
  for (UINTN i = 0; i < 720u * 1600u; i++) fb[i] = 0x00FF0000u;

  // Stage 1: disable WDT. If this hangs, screen stays blue.
  DisableWDT();

  // Stage 2: WDT disabled - paint green.
  for (UINTN i = 0; i < 720u * 1600u; i++) fb[i] = 0x0000FF00u;

  UartInit();

  // Stage 3: UartInit done - paint red.
  for (UINTN i = 0; i < 720u * 1600u; i++) fb[i] = 0x000000FFu;

  Main(0);
}

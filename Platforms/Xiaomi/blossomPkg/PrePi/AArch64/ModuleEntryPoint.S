#include <Library/PcdLib.h>
#include <AsmMacroLib.h>
#include <AArch64.h>

#define LoadConstantToReg(Data, Reg) \
  ldr  Reg, =Data

.text
.align 3

GCC_ASM_IMPORT (CEntryPoint)
GCC_ASM_IMPORT (ArmWriteCpacr)
GCC_ASM_IMPORT (ArmEnableInstructionCache)
GCC_ASM_IMPORT (ArmEnableDataCache)
GCC_ASM_IMPORT (ArmInvalidateTlb)

GCC_ASM_EXPORT (_ModuleEntryPoint)

.global _StackBase 
.global _StackSize

_StackBase:
  .quad FixedPcdGet32(PcdPrePiStackBase)

_StackSize:
  .quad FixedPcdGet32(PcdPrePiStackSize)


_ModuleEntryPoint:  
  /* Install exception handler FIRST so any fault is observable. */
  adr x0, VectorTable
  msr vbar_el1, x0
  isb

  /* Immediate marker: paint a RED bar at the LK framebuffer so the
     firmware entry point is unmistakable. */
  ldr x0, =0x7EC50000
  mov w1, #0xFF
  mov x2, #720 * 64
_RedBar:
  str w1, [x0], #4
  subs x2, x2, #1
  b.ne _RedBar

  mov x0, #0

  /* Know about the current CPU index */
  mrs x3, mpidr_el1
  mov x2, x3
  mov x1, #0x0000100
  and x2, x2, x1
  cmp x2, #0x0
  mov x0, #0
  beq _CpuIndex

  mov x0, #4
_CpuIndex:
  mov x2, x3
  mov x1, #0xf
  and x2, x2, x1
  add x0, x0, x2

  /* Keep the CPU index in x19 */
  mov x19, x0


  /* First ensure all interrupts are disabled */
  bl ASM_PFX(ArmDisableInterrupts)

  /* Ensure that the MMU and caches are off */
  bl ASM_PFX(ArmDisableCachesAndMmu)
 
  /* Invalide I-Cache */
  bl ASM_PFX(ArmInvalidateInstructionCache)
  
  /* Invalidate TLB */
  bl ASM_PFX(ArmInvalidateTlb)

_SetupExceptionVector:
  /* vbar already installed at entry; re-install after TLB invalidate. */
  adr x0, VectorTable
  msr vbar_el1, x0
  isb

  /* Get current EL in x0 */
  mrs x0, CurrentEl

  /* Check if we are in EL1 */
  cmp x0, #0x4
  b.eq _SetupEl1VBar

  cmp x0, #0x5
  b.eq _SetupEl1VBar
  
_SetupEl1VBar:
  /* vbar already installed above */
    
_DonNotTrap_VFP_SIMD:
  mrs x0, CPACR_EL1
  /* Bit 20 and 21 */
  orr x0, x0, #0x300000
  msr CPACR_EL1, x0
    
_SetupPrimaryCoreStack:
  ldr x0, _StackBase     /* Stack base arg0 */
  ldr x1, _StackSize     /* Stack size arg1 */
  
  add x4, x0, x1
  add sp, x4, #0

_EnableCache: 
  /* Mu's ArmLib no longer exports ArmInvalidateDataCache (whole-cache
     set/way invalidate). Caches were just disabled by
     ArmDisableCachesAndMmu, so there is nothing stale to drop here. */
  bl ASM_PFX(ArmEnableInstructionCache)
  bl ASM_PFX(ArmEnableDataCache)

_PrepareArguments:
  /* x0 = _StackBase and x1 = _StackSize */
  ldr x0, _StackBase     /* Stack base arg0 */
  ldr x1, _StackSize     /* Stack size arg1 */

  bl CEntryPoint

.align 11
VectorTable:
.rept 16
  b ExceptionHandler
  .space 124
.endr

ExceptionHandler:
  /* Paint a YELLOW bar over the red one so a fault is observable. */
  ldr x0, =0x7EC50000
  ldr w1, =0x0000FFFF
  mov x2, #720 * 64
_YellowBar:
  str w1, [x0], #4
  subs x2, x2, #1
  b.ne _YellowBar
  b .                      /* halt */

.align 3
dead:  
  b dead                      /* We should never get here */
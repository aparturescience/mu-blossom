/** @file
  Blossom (Xiaomi Redmi 9A family, MT6765) physical memory map.

  Values taken from ajejdsn/edk2-blossom, the tree that actually boots on this
  device with 2 GiB of DDR. The older xiaomi-blossom-dev map is what made DXE
  fall over: it claimed 3 GiB of RAM, had overlapping HLOS/ATF descriptors and
  left the display and MTK firmware carve-outs in the wrong place.

  Layout notes:
    - everything below 0x40000000 is register space (GIC, UART, MSDC, GPIO,
      PMIC, DSI/CSI...), reported as MMIO instead of reserved RAM;
    - HLOS regions are the DDR LK hands over; they are split around the ATF
      and MTK firmware reservations so no two descriptors overlap;
    - the memory attributes enum in ArmPkg has no XN variants, so the *_XN
      aliases below resolve to their non-XN counterparts.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef _BLOSSOM_DEVICE_MEMORY_MAP_H_
#define _BLOSSOM_DEVICE_MEMORY_MAP_H_

#include <Library/ArmLib.h>

#include <Configuration/BlossomDisplay.h>

#define MAX_ARM_MEMORY_REGION_DESCRIPTOR_COUNT 128

/* Below flag is used for system memory */
#define SYSTEM_MEMORY_RESOURCE_ATTR_CAPABILITIES                               \
  EFI_RESOURCE_ATTRIBUTE_PRESENT | EFI_RESOURCE_ATTRIBUTE_INITIALIZED |        \
      EFI_RESOURCE_ATTRIBUTE_TESTED | EFI_RESOURCE_ATTRIBUTE_UNCACHEABLE |     \
      EFI_RESOURCE_ATTRIBUTE_WRITE_COMBINEABLE |                               \
      EFI_RESOURCE_ATTRIBUTE_WRITE_THROUGH_CACHEABLE |                         \
      EFI_RESOURCE_ATTRIBUTE_WRITE_BACK_CACHEABLE |                            \
      EFI_RESOURCE_ATTRIBUTE_EXECUTION_PROTECTABLE

typedef enum { NoHob, AddMem, AddDev, HobOnlyNoCacheSetting, MaxMem } DeviceMemoryAddHob;

#define MEMORY_REGION_NAME_MAX_LENGTH 32

typedef struct {
  CHAR8                        Name[MEMORY_REGION_NAME_MAX_LENGTH];
  EFI_PHYSICAL_ADDRESS         Address;
  UINT64                       Length;
  DeviceMemoryAddHob           HobOption;
  EFI_RESOURCE_TYPE            ResourceType;
  EFI_RESOURCE_ATTRIBUTE_TYPE  ResourceAttribute;
  EFI_MEMORY_TYPE              MemoryType;
  ARM_MEMORY_REGION_ATTRIBUTES ArmAttributes;
} ARM_MEMORY_REGION_DESCRIPTOR_EX, *PARM_MEMORY_REGION_DESCRIPTOR_EX;

#define MEM_RES EFI_RESOURCE_MEMORY_RESERVED
#define MMAP_IO EFI_RESOURCE_MEMORY_MAPPED_IO
#define SYS_MEM EFI_RESOURCE_SYSTEM_MEMORY

#define SYS_MEM_CAP SYSTEM_MEMORY_RESOURCE_ATTR_CAPABILITIES
#define INITIALIZED EFI_RESOURCE_ATTRIBUTE_INITIALIZED
#define WRITE_COMBINEABLE EFI_RESOURCE_ATTRIBUTE_WRITE_COMBINEABLE
#define UNCACHEABLE EFI_RESOURCE_ATTRIBUTE_UNCACHEABLE

#define Reserv EfiReservedMemoryType
#define Conv EfiConventionalMemory
#define BsData EfiBootServicesData
#define BsCode EfiBootServicesCode
#define RtData EfiRuntimeServicesData
#define RtCode EfiRuntimeServicesCode
#define MmIO EfiMemoryMappedIO

/* The ARM attribute enum has no XN variants; keep the alias names readable. */
#define NS_DEVICE ARM_MEMORY_REGION_ATTRIBUTE_DEVICE
#define DEVICE ARM_MEMORY_REGION_ATTRIBUTE_DEVICE
#define WRITE_THROUGH ARM_MEMORY_REGION_ATTRIBUTE_WRITE_THROUGH
#define WRITE_THROUGH_XN ARM_MEMORY_REGION_ATTRIBUTE_WRITE_THROUGH
#define WRITE_BACK ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK
#define WRITE_BACK_XN ARM_MEMORY_REGION_ATTRIBUTE_WRITE_BACK
#define UNCACHED_UNBUFFERED ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED
#define UNCACHED_UNBUFFERED_XN ARM_MEMORY_REGION_ATTRIBUTE_UNCACHED_UNBUFFERED

static ARM_MEMORY_REGION_DESCRIPTOR_EX gDeviceMemoryDescriptorEx[] = {
/*                                                    EFI_RESOURCE_ EFI_RESOURCE_ATTRIBUTE_ EFI_MEMORY_TYPE ARM_REGION_ATTRIBUTE_
     MemLabel(32 Char.),  MemBase,    MemSize, BuildHob, ResourceType, ResourceAttribute, MemoryType, CacheAttributes
*/

//--------------------- Register space ---------------------
    /* GIC, UART, MSDC, GPIO, PMIC, DSI/CSI, audio: no RAM below 0x40000000. */
    {"MMIO Peripherals",  0x00000000, 0x40000000,  AddDev, MMAP_IO, UNCACHEABLE, MmIO,   DEVICE},

//--------------------- DDR: 0x40000000 + 2 GiB ---------------------
    {"HLOS Low",          0x40000000, 0x00C00000,  AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},  // 12 MiB, LK handover

    /* UEFI runtime workspace */
    {"UEFI Stack",        0x40C00000, 0x00040000,  AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},     // 256 KiB
    {"CPU Vectors",       0x40C40000, 0x00010000,  AddMem, SYS_MEM, SYS_MEM_CAP, BsCode, WRITE_BACK},     // 64 KiB

    /* HLOS handover, split around the MTK firmware and ATF reservations.
       The reservations are DRAM owned by firmware, so they are declared as system
       memory carrying the reserved memory type: DxeCore then reports them as
       EfiReservedMemoryType at their real address instead of appending them after
       the RAM entries, which would leave GetMemoryMap() unsorted. */
    {"HLOS Mid",          0x40C50000, 0x06B30000,  AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},  // 107 MiB
    {"MTK Reserved",      0x47780000, 0x00600000,  AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},  // SCP/SSPM/MCUPM/DSP, 6 MiB
    {"ATF Reserved",      0x47D80000, 0x00050000,  AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},  // EL3/PSCI, 320 KiB
    {"HLOS Main",         0x47DD0000, 0x08230000,  AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},  // 130 MiB

    /* FD: BootShim copies the firmware here, must be executable. */
    {"UEFI FD",           0x50000000, 0x01000000,  AddMem, SYS_MEM, SYS_MEM_CAP, BsCode, WRITE_BACK},     // 16 MiB

    {"HLOS High",         0x51000000, 0x2DC50000,  AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},  // 733 MiB

    /* Framebuffer: address is fixed by LK and published as
       PcdMipiFrameBufferAddress; 720x1600 with a 2944-byte line stride. */
    {"Display Reserved",  BLOSSOM_DISPLAY_RESERVED_BASE, BLOSSOM_DISPLAY_RESERVED_SIZE, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},

    {"HLOS Extended",     0x80000000, 0x40000000,  AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},  // upper 1 GiB

    /* Terminator for MMU */
    { "Terminator", 0, 0, 0, 0, 0, 0, 0}};

#endif

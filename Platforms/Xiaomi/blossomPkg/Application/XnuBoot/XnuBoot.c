/** @file
  XNU boot loader for Blossom (Redmi 9A / MT6765).
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi.h>
#include <Library/ArmLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/SimpleFileSystem.h>
#include <Guid/FileInfo.h>

#define MH_MAGIC_64    0xFEEDFACFU
#define LC_SEGMENT_64  0x00000019U
#define LC_UNIXTHREAD  0x00000005U
#define LC_MAIN        0x80000028U

#define DRAM_BASE           0x40000000ULL   /* LK hands DDR over at 0x40000000 */
#define DRAM_SIZE           0x80000000ULL   /* 2 GiB: this unit is a 2 GB Redmi 9A */
#define DRAM_TOP            (DRAM_BASE + DRAM_SIZE)   /* 0xC0000000 */
#define RAM_SCAN_HI         ((UINT32)DRAM_TOP)
#define PAYLOAD_WINDOW_HI   0x55800000U
#define MAX_PLAN_SEGS       20
#define PHYS_BASE           0x44000000ULL
#define MIN_VMADDR          0xfffffff00427c000ULL
#define KERNEL_TOTAL_SIZE   0x40DE000ULL
#define ADT_PHYS            0x48100000ULL
#define BOOTARGS_PHYS       0x480F0000ULL
#define ENTRY_PC            0xfffffff007437488ULL
#define BOOTARGS_SIZE       736
#define MAX_KERNEL_BYTES    (256ULL * 1024 * 1024)

#pragma pack(1)
typedef struct { UINT32 Magic; INT32 CpuType; INT32 CpuSubType; UINT32 FileType; UINT32 NCcmds; UINT32 SizeOfCmds; UINT32 Flags; UINT32 Reserved; } MACH_HEADER_64;
typedef struct { UINT32 Cmd; UINT32 CmdSize; } LOAD_COMMAND;
typedef struct { UINT32 Cmd; UINT32 CmdSize; CHAR8 SegName[16]; UINT64 VmAddr; UINT64 VmSize; UINT64 FileOff; UINT64 FileSize; INT32 MaxProt; INT32 InitProt; UINT32 NSects; UINT32 Flags; } SEGMENT_COMMAND_64;
typedef struct { UINT32 Cmd; UINT32 CmdSize; UINT64 EntryOff; UINT64 StackSize; } ENTRY_POINT_COMMAND;
#pragma pack()

typedef struct { CHAR8 Name[17]; UINT64 VmAddr; UINT64 VmSize; UINT64 FileOff; UINT64 FileSize; } PLAN_SEG;

static PLAN_SEG  gSegs[MAX_PLAN_SEGS];
static UINTN     gNumSegs = 0;
static UINT64    gMinVm = MIN_VMADDR;
static UINT64    gTotalSize = KERNEL_TOTAL_SIZE;
static VOID     *gKernelBuf = NULL;
static UINTN     gKernelSize = 0;
static VOID     *gAdtBuf = NULL;
static UINTN     gAdtSize = 0;

static VOID
StallMs (UINTN ms)
{
  gBS->Stall ((UINTN)ms * 1000);
}
STATIC VOID
PrintMachO (IN VOID *Buffer, IN UINTN Size)
{
  MACH_HEADER_64      *Hdr;
  LOAD_COMMAND        *Lc;
  SEGMENT_COMMAND_64  *Seg;
  UINTN               I, Off;
  if (Size < sizeof (MACH_HEADER_64)) { Print (L"  too small\r\n"); return; }
  Hdr = (MACH_HEADER_64 *)Buffer;
  if (Hdr->Magic != MH_MAGIC_64) { Print (L"  not Mach-O\r\n"); return; }
  Print (L"  Mach-O 64: cputype=%d ncmds=%u\r\n", Hdr->CpuType, Hdr->NCcmds);
  Off = sizeof (MACH_HEADER_64);
  for (I = 0; I < Hdr->NCcmds && Off + sizeof (LOAD_COMMAND) <= Size; I++) {
    Lc = (LOAD_COMMAND *)((UINT8 *)Buffer + Off);
    if (Lc->CmdSize == 0 || Off + Lc->CmdSize > Size) break;
    if (Lc->Cmd == LC_SEGMENT_64 && Lc->CmdSize >= sizeof (SEGMENT_COMMAND_64)) {
      Seg = (SEGMENT_COMMAND_64 *)Lc;
      {
        CHAR8  SegNameBuf[17];
        CopyMem (SegNameBuf, Seg->SegName, 16);
        SegNameBuf[16] = 0;
        Print (L"    seg %-16a  vm=%016lx  vmsz=%08lx  fileoff=%08lx  filesz=%08lx\r\n",
               SegNameBuf, Seg->VmAddr, Seg->VmSize, Seg->FileOff, Seg->FileSize);
      }
    } else if (Lc->Cmd == LC_UNIXTHREAD) {
      Print (L"    LC_UNIXTHREAD\r\n");
    }
    Off += Lc->CmdSize;
  }
}

STATIC EFI_STATUS
ParseMachOPlan (IN VOID *Buffer, IN UINTN Size)
{
  MACH_HEADER_64      *Hdr;
  LOAD_COMMAND        *Lc;
  SEGMENT_COMMAND_64  *Seg;
  UINTN               I, Off;

  if (Size < sizeof (MACH_HEADER_64)) return EFI_INVALID_PARAMETER;
  Hdr = (MACH_HEADER_64 *)Buffer;
  if (Hdr->Magic != MH_MAGIC_64) return EFI_INVALID_PARAMETER;

  gNumSegs = 0;
  gMinVm = 0xFFFFFFFFFFFFFFFFULL;
  gTotalSize = 0;

  Off = sizeof (MACH_HEADER_64);
  for (I = 0; I < Hdr->NCcmds && Off + sizeof (LOAD_COMMAND) <= Size; I++) {
    Lc = (LOAD_COMMAND *)((UINT8 *)Buffer + Off);
    if (Lc->CmdSize == 0 || Off + Lc->CmdSize > Size) break;
    if (Lc->Cmd == LC_SEGMENT_64 && Lc->CmdSize >= sizeof (SEGMENT_COMMAND_64)) {
      Seg = (SEGMENT_COMMAND_64 *)Lc;
      if (Seg->VmSize == 0) { Off += Lc->CmdSize; continue; }
      if (gNumSegs < MAX_PLAN_SEGS) {
        CopyMem (gSegs[gNumSegs].Name, Seg->SegName, 16);
        gSegs[gNumSegs].Name[16] = 0;
        gSegs[gNumSegs].VmAddr = Seg->VmAddr;
        gSegs[gNumSegs].VmSize = Seg->VmSize;
        gSegs[gNumSegs].FileOff = Seg->FileOff;
        gSegs[gNumSegs].FileSize = Seg->FileSize;
        if (Seg->VmAddr < gMinVm) gMinVm = Seg->VmAddr;
        gNumSegs++;
      }
    }
    Off += Lc->CmdSize;
  }

  if (gNumSegs > 0) {
    UINT64 maxEnd = 0;
    for (I = 0; I < gNumSegs; I++) {
      UINT64 end = gSegs[I].VmAddr + gSegs[I].VmSize;
      if (end > maxEnd) maxEnd = end;
    }
    gTotalSize = maxEnd - gMinVm;
  }
  if (gTotalSize == 0) gTotalSize = KERNEL_TOTAL_SIZE;
  if (gMinVm == 0xFFFFFFFFFFFFFFFFULL) gMinVm = MIN_VMADDR;

  Print (L"  parsed %u segments, minvm=%016lx totalsize=%08lx\r\n",
         (UINT32)gNumSegs, gMinVm, gTotalSize);
  return EFI_SUCCESS;
}
STATIC EFI_STATUS
FatReadFile (IN EFI_FILE_PROTOCOL *Root, IN CHAR16 *Name, IN UINTN Limit, OUT UINTN *FileSize, OUT VOID **Buffer)
{
  EFI_STATUS          Status;
  EFI_FILE_PROTOCOL   *File;
  EFI_FILE_INFO       *Info;
  UINTN               InfoSize, ReadSize;
  VOID                *Buf;

  *FileSize = 0;
  *Buffer = NULL;
  Status = Root->Open (Root, &File, Name, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) return Status;
  InfoSize = 0;
  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status == EFI_BUFFER_TOO_SMALL) {
    Info = AllocatePool (InfoSize);
    if (Info == NULL) { File->Close (File); return EFI_OUT_OF_RESOURCES; }
    Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info);
    if (EFI_ERROR (Status)) { FreePool (Info); File->Close (File); return Status; }
    Print (L"  file %s size=%lu\r\n", Name, Info->FileSize);
    if (Limit == 0) Limit = 64 * 1024;
    if ((UINTN)Info->FileSize < Limit) Limit = (UINTN)Info->FileSize;
    Buf = AllocatePool (Limit + 1);
    if (Buf == NULL) { FreePool (Info); File->Close (File); return EFI_OUT_OF_RESOURCES; }
    ReadSize = Limit;
    Status = File->Read (File, &ReadSize, Buf);
    if (EFI_ERROR (Status)) { FreePool (Buf); FreePool (Info); File->Close (File); return Status; }
    *FileSize = ReadSize;
    *Buffer = Buf;
    FreePool (Info);
  }
  File->Close (File);
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
FatCopyRange (IN VOID *Dst, IN UINTN DstSize, IN VOID *Src, IN UINTN SrcSize, IN UINTN CopyLen)
{
  if (Dst == NULL || Src == NULL) return EFI_INVALID_PARAMETER;
  if (CopyLen > DstSize) return EFI_BAD_BUFFER_SIZE;
  if (CopyLen > SrcSize) return EFI_BAD_BUFFER_SIZE;
  CopyMem (Dst, Src, CopyLen);
  return EFI_SUCCESS;
}

STATIC VOID
AdtWalk (IN VOID *Base, IN UINTN Size, IN UINTN Offset, IN UINTN Depth)
{
  UINT8   *p;
  UINTN   i;
  CHAR8   nameBuf[33];
  if (Offset + 32 > Size) return;
  p = (UINT8 *)Base + Offset;
  CopyMem (nameBuf, p, 32);
  nameBuf[32] = 0;
  for (i = 31; i > 0 && (nameBuf[i] == 0 || nameBuf[i] == ' '); i--) nameBuf[i] = 0;
  if (Depth < 8) {
    UINTN j;
    for (j = 0; j < Depth; j++) Print (L"  ");
    Print (L"node: %a\r\n", nameBuf);
  }
}

STATIC EFI_STATUS
LoadAdtSidecar (IN EFI_FILE_PROTOCOL *Root, OUT VOID **Buf, OUT UINTN *Size)
{
  EFI_STATUS  Status;
  VOID        *B;
  UINTN       Sz;
  UINTN       Limit = 16 * 1024 * 1024;
  *Buf = NULL;
  *Size = 0;
  Status = FatReadFile (Root, L"KERNEL.ADT", Limit, &Sz, &B);
  if (EFI_ERROR (Status) || B == NULL) Status = FatReadFile (Root, L"kernel.adt", Limit, &Sz, &B);
  if (EFI_ERROR (Status) || B == NULL) { Print (L"  no KERNEL.ADT found\r\n"); return EFI_NOT_FOUND; }
  *Buf = B; *Size = Sz;
  gAdtBuf = B; gAdtSize = Sz;
  Print (L"  loaded ADT %lu bytes\r\n", (UINT64)Sz);
  AdtWalk (B, Sz, 0, 0);
  return EFI_SUCCESS;
}

/*
  ADT properties are name[32], a little-endian UINT32 length, then the value,
  so dram-size sits at name + 36 -- not name + 40.  Writing at +40 lands four
  bytes into the following property (nvram-bank-size in the shipped ADT) and
  corrupts that property name.

  The value is forced to DRAM_SIZE.  On this board the ADT is the only place
  the kernel learns how much physical memory it owns, so a 4 GiB value left
  here makes it run past the top of DDR at 0xC0000000.
*/
STATIC VOID
PatchAdtDramSize (VOID *Base, UINTN Size)
{
  UINT8   *p = (UINT8 *)Base;
  UINTN   i;
  UINT32  Len;

  for (i = 0; i + 36 + 4 <= Size; i++) {
    if (AsciiStrnCmp ((CHAR8 *)p + i, "dram-size", 10) != 0) continue;
    Len = *(UINT32 *)(p + i + 32);
    if (Len != 4 && Len != 8) {
      Print (L"  dram-size length %u is not 4 or 8, not patching\r\n", Len);
      return;
    }
    if (i + 36 + Len > Size) return;
    if (Len == 8) {
      UINT64 val = DRAM_SIZE;
      CopyMem (p + i + 36, &val, 8);
    } else {
      UINT32 val = (UINT32)DRAM_SIZE;
      CopyMem (p + i + 36, &val, 4);
    }
    Print (L"  patched dram-size at %lu to %08lx\r\n", (UINT64)i, (UINT64)DRAM_SIZE);
    return;
  }
  Print (L"  no dram-size property found\r\n");
}

STATIC VOID
DisableMmuAndCaches (VOID)
{
  ArmDisableInterrupts ();
  ArmDisableDataCache ();
  ArmDisableInstructionCache ();
  ArmDisableMmu ();
}

STATIC EFI_STATUS
BootXnuKernel (VOID)
{
  EFI_STATUS  Status;
  UINTN       I;
  UINT64      PhysBase = PHYS_BASE;
  UINT64      MinVm = gMinVm;
  UINT8       *BootArgs;

  Print (L"\r\n=== BootXnuKernel ===\r\n");
  Print (L"  numsegs=%u minvm=%016lx totalsize=%08lx\r\n", (UINT32)gNumSegs, MinVm, gTotalSize);

  if (gTotalSize == 0 || gTotalSize > MAX_KERNEL_BYTES) { Print (L"  bad TotalSize\r\n"); return EFI_INVALID_PARAMETER; }
  if (PhysBase + gTotalSize > RAM_SCAN_HI) { Print (L"  PhysBase+TotalSize exceeds RAM\r\n"); return EFI_INVALID_PARAMETER; }
  if (gKernelBuf == NULL || gKernelSize == 0) { Print (L"  no kernel buffer\r\n"); return EFI_NOT_READY; }

  for (I = 0; I < gNumSegs; I++) {
    UINT64  dstAddr = PhysBase + (gSegs[I].VmAddr - MinVm);
    UINT8   *dst = (UINT8 *)(UINTN)dstAddr;
    UINTN   copyLen = (UINTN)gSegs[I].FileSize;
    UINTN   zeroLen;

    if (gSegs[I].FileOff + copyLen > gKernelSize) { Print (L"  seg file range OOB\r\n"); return EFI_INVALID_PARAMETER; }
    if (dstAddr + gSegs[I].VmSize > RAM_SCAN_HI) { Print (L"  seg dst OOB\r\n"); return EFI_INVALID_PARAMETER; }

    Status = FatCopyRange (dst, (UINTN)gSegs[I].VmSize, (UINT8 *)gKernelBuf + gSegs[I].FileOff, gKernelSize - (UINTN)gSegs[I].FileOff, copyLen);
    if (EFI_ERROR (Status)) { Print (L"  seg copy failed: %r\r\n", Status); return Status; }
    zeroLen = (UINTN)(gSegs[I].VmSize - gSegs[I].FileSize);
    if (zeroLen > 0) SetMem (dst + copyLen, zeroLen, 0);
    Print (L"  copied seg %u (%lu bytes) to %016lx\r\n", (UINT32)I, (UINT64)copyLen, dstAddr);
  }

  if (gAdtBuf != NULL && gAdtSize > 0) {
    if (ADT_PHYS + gAdtSize > RAM_SCAN_HI) { Print (L"  ADT OOB\r\n"); return EFI_INVALID_PARAMETER; }
    CopyMem ((VOID *)(UINTN)ADT_PHYS, gAdtBuf, gAdtSize);
    Print (L"  copied ADT %lu bytes to %016lx\r\n", (UINT64)gAdtSize, ADT_PHYS);
  } else {
    Print (L"  WARNING: no ADT loaded\r\n");
  }

  BootArgs = (UINT8 *)(UINTN)BOOTARGS_PHYS;
  SetMem (BootArgs, BOOTARGS_SIZE, 0);
  {
    UINT64 adtPtr = ADT_PHYS;
    UINT64 adtLen = gAdtSize;
    UINT64 memSize = DRAM_SIZE;
    UINT32 bootFlags = 0;
    CopyMem (BootArgs + 96, &adtPtr, 8);
    CopyMem (BootArgs + 104, &adtLen, 8);
    { CHAR8 cmd[] = "rd=md0 nand-enable-reformat=1 -v"; CopyMem (BootArgs + 108, cmd, sizeof (cmd)); }
    CopyMem (BootArgs + 720, &bootFlags, 4);
    CopyMem (BootArgs + 728, &memSize, 8);
  }
  Print (L"  boot_args built at %016lx\r\n", BOOTARGS_PHYS);

  Print (L"  stalling 3s before handoff...\r\n");
  StallMs (3000);

  {
    UINTN                 MapSize = 0, MapKey, DescSize;
    EFI_MEMORY_DESCRIPTOR *Map = NULL;
    UINT32                DescVer;
    EFI_STATUS            Ms;
    Ms = gBS->GetMemoryMap (&MapSize, Map, &MapKey, &DescSize, &DescVer);
    MapSize += 2 * DescSize;
    Map = AllocatePool (MapSize);
    if (Map == NULL) { Print (L"  alloc map failed\r\n"); return EFI_OUT_OF_RESOURCES; }
    Ms = gBS->GetMemoryMap (&MapSize, Map, &MapKey, &DescSize, &DescVer);
    if (EFI_ERROR (Ms)) { Print (L"  GetMemoryMap failed: %r\r\n", Ms); FreePool (Map); return Ms; }
    Ms = gBS->ExitBootServices (gImageHandle, MapKey);
    if (EFI_ERROR (Ms)) {
      MapSize += 2 * DescSize;
      Ms = gBS->GetMemoryMap (&MapSize, Map, &MapKey, &DescSize, &DescVer);
      if (!EFI_ERROR (Ms)) Ms = gBS->ExitBootServices (gImageHandle, MapKey);
    }
    if (EFI_ERROR (Ms)) Print (L"  ExitBootServices failed: %r\r\n", Ms);
  }

  DisableMmuAndCaches ();
  Print (L"  jumping to %016lx\r\n", ENTRY_PC);
  {
    VOID (*Entry)(VOID) = (VOID (*)(VOID))(UINTN)ENTRY_PC;
    Entry ();
  }
  for (;;) { }
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
UefiMain (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_STATUS                Status;
  EFI_HANDLE                *Handles;
  UINTN                     Count, I;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL               *Root, *File;
  EFI_FILE_INFO                  *Info;
  UINTN                          InfoSize, ReadSize;
  CHAR16                         *Candidates[] = { L"KERNEL.BIN", L"kernel.macho", L"xnu.macho", L"kernel", L"mach_kernel" };
  UINTN                          NCand = 5, ci;
  BOOLEAN                        FoundKernel = FALSE;

  gImageHandle = ImageHandle;
  Print (L"XnuBoot 1.0 - XNU boot loader (Redmi 9A / MT6765)\r\n");

  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid, NULL, &Count, &Handles);
  if (EFI_ERROR (Status)) { Print (L"no simple file systems: %r\r\n", Status); return Status; }

  for (I = 0; I < Count; I++) {
    Status = gBS->HandleProtocol (Handles[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
    if (EFI_ERROR (Status)) continue;
    Status = Fs->OpenVolume (Fs, &Root);
    if (EFI_ERROR (Status)) continue;
    Print (L"\r\n[volume %u]\r\n", (UINT32)I);

    for (ci = 0; ci < NCand; ci++) {
      UINTN  fsize = 0;
      VOID   *fbuf = NULL;
      Status = FatReadFile (Root, Candidates[ci], 64 * 1024, &fsize, &fbuf);
      if (EFI_ERROR (Status) || fbuf == NULL) continue;
      Print (L"  found %s (%lu bytes read)\r\n", Candidates[ci], (UINT64)fsize);
      {
        MACH_HEADER_64 *Hdr = (MACH_HEADER_64 *)fbuf;
        if (Hdr->Magic == MH_MAGIC_64) {
          Print (L"  valid Mach-O header\r\n");
          PrintMachO (fbuf, fsize);
          if (fbuf) FreePool (fbuf);
          fbuf = NULL;

          Status = Root->Open (Root, &File, Candidates[ci], EFI_FILE_MODE_READ, 0);
          if (!EFI_ERROR (Status)) {
            InfoSize = 0;
            Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
            if (Status == EFI_BUFFER_TOO_SMALL) {
              Info = AllocatePool (InfoSize);
              if (Info) {
                File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info);
                if ((UINT64)Info->FileSize <= MAX_KERNEL_BYTES) {
                  fbuf = AllocatePool ((UINTN)Info->FileSize);
                  if (fbuf) {
                    ReadSize = (UINTN)Info->FileSize;
                    Status = File->Read (File, &ReadSize, fbuf);
                    if (!EFI_ERROR (Status)) {
                      fsize = ReadSize;
                      gKernelBuf = fbuf;
                      gKernelSize = fsize;
                      FoundKernel = TRUE;
                      Print (L"  loaded full kernel %lu bytes\r\n", (UINT64)fsize);
                      ParseMachOPlan (fbuf, fsize);
                    }
                  }
                }
                FreePool (Info);
              }
            }
            File->Close (File);
          }
          if (FoundKernel) break;
        } else {
          if (fbuf) FreePool (fbuf);
        }
      }
    }

    {
      VOID  *adtBuf = NULL;
      UINTN  adtSize = 0;
      Status = LoadAdtSidecar (Root, &adtBuf, &adtSize);
      if (!EFI_ERROR (Status)) PatchAdtDramSize (adtBuf, adtSize);
    }

    Root->Close (Root);
    if (FoundKernel) break;
  }

  FreePool (Handles);

  if (!FoundKernel) { Print (L"\r\nNo kernel found.\r\n"); return EFI_NOT_FOUND; }
  Print (L"\r\nKernel loaded: %lu bytes, %u segments\r\n", (UINT64)gKernelSize, (UINT32)gNumSegs);

  Status = BootXnuKernel ();
  Print (L"BootXnuKernel returned: %r\r\n", Status);
  return Status;
}

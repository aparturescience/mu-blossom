/** @file
  XNU boot loader skeleton: Mach-O / IMG4 parsing only. No execution, no
  ExitBootServices, no jump. Safe to run from the shell.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

#include <Guid/FileInfo.h>

#define MH_MAGIC_64    0xFEEDFACFU
#define LC_SEGMENT_64  0x00000019U
#define LC_UNIXTHREAD  0x00000005U
#define LC_MAIN        0x80000028U
#define LC_UUID        0x0000001BU

#pragma pack(1)
typedef struct {
  UINT32  Magic;
  INT32   CpuType;
  INT32   CpuSubType;
  UINT32  FileType;
  UINT32  NCcmds;
  UINT32  SizeOfCmds;
  UINT32  Flags;
  UINT32  Reserved;
} MACH_HEADER_64;

typedef struct {
  UINT32  Cmd;
  UINT32  CmdSize;
} LOAD_COMMAND;

typedef struct {
  UINT32  Cmd;
  UINT32  CmdSize;
  CHAR8   SegName[16];
  UINT64  VmAddr;
  UINT64  VmSize;
  UINT64  FileOff;
  UINT64  FileSize;
  INT32   MaxProt;
  INT32   InitProt;
  UINT32  NSects;
  UINT32  Flags;
} SEGMENT_COMMAND_64;

typedef struct {
  UINT32  Cmd;
  UINT32  CmdSize;
  UINT64  EntryOff;
  UINT64  StackSize;
} ENTRY_POINT_COMMAND;
#pragma pack()

/*
  Embedded synthetic Mach-O 64 (ARM64, MH_EXECUTE) so the parser can be
  exercised on hardware with no external file and no keyboard. This is a
  parser test only - it is not a runnable kernel.
*/
static const UINT8  kTestMachO[] = { 0xcf, 0xfa, 0xed, 0xfe, 0x0c, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x19, 0x00, 0x00, 0x00, 0x48, 0x00, 0x00, 0x00, 0x5f, 0x5f, 0x54, 0x45, 0x58, 0x54, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x80, 0x18, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00 };

STATIC
VOID
PrintMachO (
  IN VOID   *Buffer,
  IN UINTN  Size
  )
{
  MACH_HEADER_64      *Hdr;
  LOAD_COMMAND        *Lc;
  SEGMENT_COMMAND_64  *Seg;
  ENTRY_POINT_COMMAND *Ep;
  UINTN               I;
  UINTN               Off;
  UINT64              Entry;

  if (Size < sizeof (MACH_HEADER_64)) {
    Print (L"  too small (%u bytes)\r\n", (UINT32)Size);
    return;
  }

  Hdr = (MACH_HEADER_64 *)Buffer;
  if (Hdr->Magic != MH_MAGIC_64) {
    Print (L"  not Mach-O 64 (magic %08x)\r\n", Hdr->Magic);
    /* IMG4 containers start with "IMG4" / "IM4P" */
    if (Size >= 4 && *(UINT32 *)Buffer == 0x34474D49U) {
      Print (L"  looks like an IMG4 container\r\n");
    }
    return;
  }

  Print (L"  Mach-O 64: cputype=%d subtype=%d ncmds=%u sizeofcmds=%u flags=%08x\r\n",
         Hdr->CpuType, Hdr->CpuSubType, Hdr->NCcmds, Hdr->SizeOfCmds, Hdr->Flags);

  Entry = 0;
  Off   = sizeof (MACH_HEADER_64);
  for (I = 0; I < Hdr->NCcmds && Off + sizeof (LOAD_COMMAND) <= Size; I++) {
    Lc = (LOAD_COMMAND *)((UINT8 *)Buffer + Off);
    if (Lc->CmdSize == 0 || Off + Lc->CmdSize > Size) {
      Print (L"  bad load command %u (cmdsize %u)\r\n", (UINT32)I, Lc->CmdSize);
      break;
    }

    if (Lc->Cmd == LC_SEGMENT_64 && Lc->CmdSize >= sizeof (SEGMENT_COMMAND_64)) {
      Seg = (SEGMENT_COMMAND_64 *)Lc;
      {
        CHAR8  SegNameBuf[17];
        CopyMem (SegNameBuf, Seg->SegName, 16);
        SegNameBuf[16] = 0;
        Print (L"    seg %-16a  vm=%016lx  vmsz=%08lx  fileoff=%08lx  filesz=%08lx\r\n",
               SegNameBuf, Seg->VmAddr, Seg->VmSize, Seg->FileOff, Seg->FileSize);
      }
    } else if (Lc->Cmd == LC_MAIN && Lc->CmdSize >= sizeof (ENTRY_POINT_COMMAND)) {
      Ep = (ENTRY_POINT_COMMAND *)Lc;
      Entry = Ep->EntryOff;
      Print (L"    LC_MAIN entryoff=%016lx  stack=%016lx\r\n", Ep->EntryOff, Ep->StackSize);
    } else if (Lc->Cmd == LC_UNIXTHREAD) {
      Print (L"    LC_UNIXTHREAD (entry parsed by caller)\r\n");
    } else {
      Print (L"    cmd %08x  size %u\r\n", Lc->Cmd, Lc->CmdSize);
    }

    Off += Lc->CmdSize;
  }

  if (Entry != 0) {
    Print (L"  entry offset: %016lx\r\n", Entry);
  } else {
    Print (L"  no LC_MAIN entry (LC_UNIXTHREAD not decoded yet)\r\n");
  }
}

STATIC
VOID
TryFile (
  IN EFI_FILE_PROTOCOL  *Root,
  IN CHAR16             *Name
  )
{
  EFI_STATUS          Status;
  EFI_FILE_PROTOCOL   *File;
  EFI_FILE_INFO       *Info;
  UINTN               InfoSize;
  VOID                *Buf;
  UINTN               ReadSize;

  Status = Root->Open (Root, &File, Name, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    return;
  }

  InfoSize = 0;
  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, NULL);
  if (Status == EFI_BUFFER_TOO_SMALL) {
    Info = AllocatePool (InfoSize);
    if (Info != NULL) {
      Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info);
      if (!EFI_ERROR (Status)) {
        Print (L"\r\n--- %s (%lu bytes) ---\r\n", Name, Info->FileSize);
        Buf = AllocatePool ((UINTN)Info->FileSize);
        if (Buf != NULL) {
          ReadSize = (UINTN)Info->FileSize;
          Status = File->Read (File, &ReadSize, Buf);
          if (!EFI_ERROR (Status)) {
            PrintMachO (Buf, ReadSize);
          }
          FreePool (Buf);
        }
      }
      FreePool (Info);
    }
  }

  File->Close (File);
}

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                Status;
  EFI_HANDLE                *Handles;
  UINTN                     Count;
  UINTN                     I;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *Fs;
  EFI_FILE_PROTOCOL               *Root;

  Print (L"XnuBoot 0.2 - Mach-O / IMG4 parser (no execution)\r\n");
  Print (L"\r\n--- embedded test Mach-O (128 bytes) ---\r\n");
  PrintMachO ((VOID *)kTestMachO, sizeof (kTestMachO));
  Print (L"\r\nScanning volumes for xnu.macho / kernel.macho / kernel / mach_kernel...\r\n");

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiSimpleFileSystemProtocolGuid,
                  NULL,
                  &Count,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    Print (L"no simple file systems: %r\r\n", Status);
    return Status;
  }

  for (I = 0; I < Count; I++) {
    Status = gBS->HandleProtocol (Handles[I], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
    if (EFI_ERROR (Status)) {
      continue;
    }
    Status = Fs->OpenVolume (Fs, &Root);
    if (EFI_ERROR (Status)) {
      continue;
    }

    Print (L"\r\n[volume %u]\r\n", (UINT32)I);
    TryFile (Root, L"xnu.macho");
    TryFile (Root, L"kernel.macho");
    TryFile (Root, L"kernel");
    TryFile (Root, L"mach_kernel");

    Root->Close (Root);
  }

  FreePool (Handles);
  Print (L"\r\nDone. No code was executed.\r\n");
  return EFI_SUCCESS;
}

/** @file
  BlkReportDxe - compact eMMC, partition and filesystem report.

  The UEFI shell prints its startup "mapping table" with one entry per block
  device. An eMMC that exposes a parent disk, a GPT with a dozen partitions and
  the extra MTK logical devices produces far more lines than the 720x1600
  console can hold, so the console scrolls itself into an unreadable state and
  the interesting lines are lost.

  This driver reprints the same facts in a compact form after the shell has
  stopped printing: on a timer it clears the console and draws one line per
  block device, the GPT contents of every disk and every mounted FAT volume.
  Everything it needs comes from BlockIo / SimpleFileSystem, so it works
  without a keyboard.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

#include <Guid/FileSystemInfo.h>

#include <Protocol/BlockIo.h>
#include <Protocol/SimpleFileSystem.h>

#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>

//
// The shell needs a while to probe every partition, so the report repeats a
// few times and then stops refreshing.
//
#define REPORT_PERIOD_100NS  (15 * 1000 * 1000)   // 15 seconds
#define REPORT_MAX_PASSES    8                    // two minutes of coverage
#define GPT_MAX_ENTRIES      64
#define GPT_NAME_CHARS       22
#define ONE_MB               (1024 * 1024)

#pragma pack(1)
typedef struct {
  UINT8     Signature[8];
  UINT32    Revision;
  UINT32    HeaderSize;
  UINT32    HeaderCrc32;
  UINT32    Reserved;
  UINT64    MyLba;
  UINT64    AlternateLba;
  UINT64    FirstUsableLba;
  UINT64    LastUsableLba;
  EFI_GUID  DiskGuid;
  UINT64    PartitionEntryLba;
  UINT32    NumberOfPartitionEntries;
  UINT32    SizeOfPartitionEntry;
  UINT32    PartitionEntryArrayCrc32;
} GPT_HEADER;

typedef struct {
  EFI_GUID  PartitionTypeGuid;
  EFI_GUID  UniquePartitionGuid;
  UINT64    StartingLba;
  UINT64    EndingLba;
  UINT64    Attributes;
  CHAR16    PartitionName[36];
} GPT_ENTRY;
#pragma pack()

STATIC EFI_EVENT  mReportTimer;
STATIC UINTN      mReportPass;

STATIC
VOID
PrintReport (
  VOID
  );

/**
  Return TRUE when every byte of Guid is zero.

  @param[in] Guid  Guid to inspect.

  @retval TRUE   The GUID is the "no partition" GUID.
  @retval FALSE  The GUID is set.
**/
STATIC
BOOLEAN
GuidIsZero (
  IN CONST EFI_GUID  *Guid
  )
{
  UINTN  Index;

  for (Index = 0; Index < sizeof (EFI_GUID); Index++) {
    if (((CONST UINT8 *)Guid)[Index] != 0) {
      return FALSE;
    }
  }

  return TRUE;
}

/**
  Convert a byte count to whole megabytes.

  @param[in] Bytes  Byte count.

  @return Byte count divided by one megabyte.
**/
STATIC
UINT32
BytesToMb (
  IN UINT64  Bytes
  )
{
  return (UINT32)DivU64x32 (Bytes, ONE_MB);
}

/**
  Copy a GPT partition name into a plain ASCII buffer.

  @param[in]  Name        UTF-16 partition name from the GPT entry.
  @param[out] Buffer      ASCII destination, NUL terminated.
  @param[in]  BufferSize  Size of Buffer in bytes.
**/
STATIC
VOID
GptNameToAscii (
  IN  CHAR16  *Name,
  OUT CHAR8   *Buffer,
  IN  UINTN   BufferSize
  )
{
  UINTN  Index;

  for (Index = 0; (Index + 1 < BufferSize) && (Index < 36) && (Name[Index] != 0); Index++) {
    Buffer[Index] = (CHAR8)(((Name[Index] >= 0x20) && (Name[Index] < 0x7F)) ? Name[Index] : '?');
  }

  Buffer[Index] = '\0';
}

/**
  Print the GPT partition table of one disk, if it has one.

  @param[in] Index    Block device index, only used for the heading.
  @param[in] BlockIo  Block I/O instance of the disk.
**/
STATIC
VOID
PrintGptTable (
  IN UINTN                  Index,
  IN EFI_BLOCK_IO_PROTOCOL  *BlockIo
  )
{
  EFI_STATUS  Status;
  UINT32      BlockSize;
  UINT8       *HeaderBuffer;
  UINT8       *EntryBuffer;
  GPT_HEADER  *Header;
  GPT_ENTRY   *Entry;
  UINT32      EntryCount;
  UINT32      EntryIndex;
  UINT32      EntryBlocks;
  UINT64      PartitionMb;
  CHAR8       Name[GPT_NAME_CHARS + 1];

  if ((BlockIo->Media == NULL) || !BlockIo->Media->MediaPresent) {
    return;
  }

  BlockSize = BlockIo->Media->BlockSize;
  if (BlockSize < 512) {
    return;
  }

  //
  // The GPT header lives in LBA1, i.e. at byte offset BlockSize when the read
  // starts at LBA0.
  //
  HeaderBuffer = AllocatePool (BlockSize * 2);
  if (HeaderBuffer == NULL) {
    return;
  }

  Status = BlockIo->ReadBlocks (BlockIo, BlockIo->Media->MediaId, 0, BlockSize * 2, HeaderBuffer);
  if (EFI_ERROR (Status)) {
    FreePool (HeaderBuffer);
    return;
  }

  Header = (GPT_HEADER *)(HeaderBuffer + BlockSize);
  if (CompareMem (Header->Signature, "EFI PART", 8) != 0) {
    FreePool (HeaderBuffer);
    return;
  }

  EntryCount = Header->NumberOfPartitionEntries;
  if (EntryCount > GPT_MAX_ENTRIES) {
    EntryCount = GPT_MAX_ENTRIES;
  }

  AsciiPrint (
    "  GPT on blk%u: %u entries of %u bytes, usable %u..%u MB\n",
    (UINTN)Index,
    (UINTN)EntryCount,
    (UINTN)Header->SizeOfPartitionEntry,
    (UINTN)BytesToMb (MultU64x32 (Header->FirstUsableLba, BlockSize)),
    (UINTN)BytesToMb (MultU64x32 (Header->LastUsableLba, BlockSize))
    );

  if ((Header->SizeOfPartitionEntry != sizeof (GPT_ENTRY)) || (EntryCount == 0)) {
    AsciiPrint ("    (partition entry array not parsed)\n");
    FreePool (HeaderBuffer);
    return;
  }

  EntryBlocks = (UINT32)((EntryCount * sizeof (GPT_ENTRY) + BlockSize - 1) / BlockSize);
  EntryBuffer = AllocatePool (EntryBlocks * BlockSize);
  if (EntryBuffer == NULL) {
    FreePool (HeaderBuffer);
    return;
  }

  Status = BlockIo->ReadBlocks (
                     BlockIo,
                     BlockIo->Media->MediaId,
                     Header->PartitionEntryLba,
                     EntryBlocks * BlockSize,
                     EntryBuffer
                     );
  if (EFI_ERROR (Status)) {
    FreePool (EntryBuffer);
    FreePool (HeaderBuffer);
    return;
  }

  for (EntryIndex = 0; EntryIndex < EntryCount; EntryIndex++) {
    Entry = (GPT_ENTRY *)(EntryBuffer + EntryIndex * sizeof (GPT_ENTRY));
    if (GuidIsZero (&Entry->PartitionTypeGuid)) {
      continue;
    }

    GptNameToAscii (Entry->PartitionName, Name, sizeof (Name));
    PartitionMb = MultU64x32 (Entry->EndingLba - Entry->StartingLba + 1, BlockSize);

    AsciiPrint (
      "    #%-3u %-22a %8u MB  start LBA %u\n",
      (UINTN)(EntryIndex + 1),
      Name,
      (UINTN)BytesToMb (PartitionMb),
      (UINTN)Entry->StartingLba
      );
  }

  FreePool (EntryBuffer);
  FreePool (HeaderBuffer);
}

/**
  Print one line per block device, followed by the GPT of every disk.
**/
STATIC
VOID
PrintBlockDevices (
  VOID
  )
{
  EFI_STATUS             Status;
  EFI_HANDLE             *Handles;
  UINTN                  Count;
  UINTN                  Index;
  EFI_BLOCK_IO_PROTOCOL  *BlockIo;
  UINT32                 SizeMb;

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiBlockIoProtocolGuid,
                  NULL,
                  &Count,
                  &Handles
                  );
  if (EFI_ERROR (Status) || (Count == 0)) {
    AsciiPrint ("Block devices: none\n");
    if (!EFI_ERROR (Status)) {
      FreePool (Handles);
    }

    return;
  }

  AsciiPrint ("Block devices: %u\n", Count);
  for (Index = 0; Index < Count; Index++) {
    Status = gBS->HandleProtocol (Handles[Index], &gEfiBlockIoProtocolGuid, (VOID **)&BlockIo);
    if (EFI_ERROR (Status) || (BlockIo->Media == NULL)) {
      continue;
    }

    SizeMb = BytesToMb (MultU64x32 (BlockIo->Media->LastBlock + 1, BlockIo->Media->BlockSize));
    AsciiPrint (
      "  blk%-3u %7u MB  bs=%-5u %a\n",
      (UINTN)Index,
      (UINTN)SizeMb,
      (UINTN)BlockIo->Media->BlockSize,
      BlockIo->Media->LogicalPartition ? "part" : "disk"
      );
  }

  for (Index = 0; Index < Count; Index++) {
    Status = gBS->HandleProtocol (Handles[Index], &gEfiBlockIoProtocolGuid, (VOID **)&BlockIo);
    if (EFI_ERROR (Status) || (BlockIo->Media == NULL) || BlockIo->Media->LogicalPartition) {
      continue;
    }

    PrintGptTable (Index, BlockIo);
  }

  FreePool (Handles);
}

/**
  Print every mounted filesystem with its label and size.
**/
STATIC
VOID
PrintFilesystems (
  VOID
  )
{
  EFI_STATUS                       Status;
  EFI_HANDLE                       *Handles;
  UINTN                            Count;
  UINTN                            Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL  *FileSystem;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_SYSTEM_INFO             *Info;
  UINTN                            InfoSize;

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiSimpleFileSystemProtocolGuid,
                  NULL,
                  &Count,
                  &Handles
                  );
  if (EFI_ERROR (Status) || (Count == 0)) {
    AsciiPrint ("FAT volumes: none (no partition holds a FAT filesystem)\n");
    if (!EFI_ERROR (Status)) {
      FreePool (Handles);
    }

    return;
  }

  AsciiPrint ("FAT volumes: %u\n", Count);
  for (Index = 0; Index < Count; Index++) {
    Status = gBS->HandleProtocol (
                    Handles[Index],
                    &gEfiSimpleFileSystemProtocolGuid,
                    (VOID **)&FileSystem
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Root = NULL;
    Status = FileSystem->OpenVolume (FileSystem, &Root);
    if (EFI_ERROR (Status) || (Root == NULL)) {
      continue;
    }

    Info     = NULL;
    InfoSize = 0;
    Status   = Root->GetInfo (Root, &gEfiFileSystemInfoGuid, &InfoSize, Info);
    if ((Status == EFI_BUFFER_TOO_SMALL) && (InfoSize > 0)) {
      Info = AllocatePool (InfoSize);
      if (Info != NULL) {
        Status = Root->GetInfo (Root, &gEfiFileSystemInfoGuid, &InfoSize, Info);
      }
    }

    if ((Info != NULL) && !EFI_ERROR (Status)) {
      AsciiPrint (
        "  fs%-2u label='%s' %u MB, free %u MB%a\n",
        Index,
        Info->VolumeLabel,
        (UINTN)BytesToMb (Info->VolumeSize),
        (UINTN)BytesToMb (Info->FreeSpace),
        Info->ReadOnly ? " (read only)" : ""
        );
      FreePool (Info);
    } else {
      AsciiPrint ("  fs%-2u could not be queried\n", Index);
    }

    Root->Close (Root);
  }

  FreePool (Handles);
}

/**
  Clear the console and draw the whole report.
**/
STATIC
VOID
PrintReport (
  VOID
  )
{
  AsciiPrint ("\n");
  AsciiPrint (
    "===== Blossom Mu eMMC report (%u of %u) =====\n",
    mReportPass,
    (UINTN)REPORT_MAX_PASSES
    );
  PrintBlockDevices ();
  PrintFilesystems ();
  AsciiPrint ("\nRefreshes every 15s for two minutes; no keyboard needed.\n");
}

/**
  Timer notification: repaint the report until the pass budget runs out.

  @param[in] Event    The timer event that fired.
  @param[in] Context  Unused.
**/
STATIC
VOID
EFIAPI
ReportTimerNotify (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  if ((gST == NULL) || (gST->ConOut == NULL) || (gST->ConOut->Mode == NULL)) {
    return;
  }

  if (mReportPass >= REPORT_MAX_PASSES) {
    gBS->SetTimer (Event, TimerCancel, 0);
    gBS->CloseEvent (Event);
    mReportTimer = NULL;
    return;
  }

  mReportPass++;

  //
  // Re-selecting the active mode repaints the whole screen, which also repairs
  // a console that scrolled itself into a glitched state.
  //
  gST->ConOut->SetMode (gST->ConOut, gST->ConOut->Mode->Mode);
  PrintReport ();
}

/**
  Arm the periodic report.

  @param[in] ImageHandle  Standard UEFI entry point parameters.
  @param[in] SystemTable  Standard UEFI entry point parameters.

  @retval EFI_SUCCESS  The report timer is running.
  @retval Others       The timer could not be created.
**/
EFI_STATUS
EFIAPI
BlkReportEntryPoint (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = gBS->CreateEvent (
                  EVT_TIMER | EVT_NOTIFY_SIGNAL,
                  TPL_CALLBACK,
                  ReportTimerNotify,
                  NULL,
                  &mReportTimer
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "BlkReport: CreateEvent failed: %r\n", Status));
    return Status;
  }

  Status = gBS->SetTimer (mReportTimer, TimerPeriodic, REPORT_PERIOD_100NS);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "BlkReport: SetTimer failed: %r\n", Status));
    gBS->CloseEvent (mReportTimer);
    return Status;
  }

  DEBUG ((DEBUG_INFO, "BlkReport: eMMC report armed\n"));
  return EFI_SUCCESS;
}

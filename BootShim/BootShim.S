/*
 * BootShim.S
 *
 * The Android boot loader (LK) decompresses this image to 0x40080000 and
 * jumps here.  Copy the appended payload (the UEFI FD) to UEFI_BASE, clean
 * the copied code out of the data cache, paint a green confirmation bar at
 * FB_BASE, wait half a second and branch into the firmware.
 *
 * Build defines: UEFI_BASE, UEFI_SIZE, FB_BASE
 */

_Head:
    adr     x1, _Payload
    b       _Start

/* Fake Linux arm64 Image header; LK only looks at text_offset/image_size. */
_StackBase:
    .quad   UEFI_BASE
_StackSize:
    .quad   UEFI_SIZE
_FbBase:
    .quad   FB_BASE
    .quad   0
    .quad   0
    .quad   0
    .ascii  "ARM\x64"
    .long   0

_Start:
    mov     x4, x1
    ldr     x5, _StackBase
    cmp     x4, x5
    b.eq    _Entry

    ldr     x6, _StackSize

_CopyLoop:
    ldp     x2, x3, [x4], #16
    stp     x2, x3, [x5], #16
    subs    x6, x6, #16
    b.ne    _CopyLoop

_Entry:
    ldr     x5, _StackBase
    ldr     x6, _StackSize

    /* Clean the copied code out to the point of unification so the
       instruction fetches after the branch see the new contents. */
    mov     x7, x5
    add     x8, x5, x6
    bic     x7, x7, #63

_CleanLoop:
    dc      cvau, x7
    add     x7, x7, #64
    cmp     x7, x8
    b.lo    _CleanLoop

    dsb     sy
    ic      iallu
    dsb     sy
    isb

    /* Paint a green bar at the LK framebuffer: proves BootShim ran. */
    ldr     x9, _FbBase
    mov     w10, #0xFF00
    mov     x11, #32

_FbRow:
    mov     x12, #720
_FbPixel:
    str     w10, [x9], #4
    subs    x12, x12, #1
    b.ne    _FbPixel
    subs    x11, x11, #1
    b.ne    _FbRow

    dsb     sy

    /* Half a second so the bar is visible before the jump. */
    mrs     x12, cntfrq_el0
    lsr     x12, x12, #1
    mrs     x13, cntpct_el0
    add     x12, x12, x13

_DelayLoop:
    mrs     x13, cntpct_el0
    cmp     x13, x12
    b.lo    _DelayLoop

    isb
    br      x5

_Dead:
    wfe
    b       _Dead

.text
.align 4

_Payload:
    /* The UEFI FD is appended here by build.sh. */

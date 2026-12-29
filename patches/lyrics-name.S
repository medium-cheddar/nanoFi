@ patch 27 0307B05A
#include "fw.inc"
@ r5 is the native extensionless track name; r8 is the candidate LRC name.
    movs r1, #0
next_unit:
    ldrh.w r0, [r5, r1, lsl #1]
    ldrh.w r2, [r8, r1, lsl #1]
    cbz r0, suffix
    subs r3, r0, #97
    cmp r3, #25
    it ls
    subls r0, #32
    subs r3, r2, #97
    cmp r3, #25
    it ls
    subls r2, #32
    cmp r0, r2
    bne retry
    adds r1, #1
    cmp r1, #124          @ Leave four units plus the terminator in the candidate buffer.
    blo next_unit
retry:
    .short 0xe000 | (((0x0307b0aa - (PATCH_BASE + (. - _patch_start) + 4)) >> 1) & 0x7ff)
suffix:
    @ The native directory iterator already filters for LRC. Confirm the
    @ extension begins here, so a longer matching prefix cannot open a file.
    cmp r2, #'.'
    bne retry
    adds r1, #4
    ldrh.w r0, [r8, r1, lsl #1]
    cmp r0, #0
    bne retry
    .org _patch_start + 0x3a

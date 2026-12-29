@ patch 33 03084472
#include "fw.inc"
@ Stock passes 64 interleaved signed 16-bit frames. Preserve the two
@ six-halfword peak arrays and use the same six 10-frame windows.
    push {r4-r7}
    ldr  r4, =0x0300b7c4
    add.w r5, r4, #12
    mov r3, r5
window:
    movs r1, #10
    movs r6, #0
    movs r7, #0
sample:
    ldrsh.w r2, [r0], #2
    cmp  r2, #0
    it mi
    negmi r2, r2
    cmp  r2, r6
    it hi
    movhi r6, r2
    ldrsh.w r2, [r0], #2
    cmp  r2, #0
    it mi
    negmi r2, r2
    cmp  r2, r7
    it hi
    movhi r7, r2
    subs r1, #1
    bne sample
    ssat r6, #16, r6
    ssat r7, #16, r7
    strh.w r6, [r4], #2
    strh.w r7, [r5], #2
    cmp r4, r3
    bne window
    pop {r4-r7}
    bx lr
    .ltorg
    .org _patch_start + 0x86

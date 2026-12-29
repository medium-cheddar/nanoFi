@ patch 0 03051550
#include "fw.inc"
    movw r3, #0x123
    cmp r2, r3
    bne 1f
    cmp r0, #0x8b
    bne 3f
    movs r3, #2
    b 2f
1:  cmp r2, #8
    bne 3f
    cmp r0, #0x70
    beq 4f
    cmp r0, #0x7c
    bne 3f
    movs r3, #3
2:  fb 0x030515a0
3:  fb 0x0307d090
4:  movs r0, #0
    bx lr
    .org _patch_start + 0x40

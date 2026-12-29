@ patch 32 0307b2d8
#include "fw.inc"
@ r2 still holds the parent node ID from the shared setter.
    cmp.w r2, #0x128
    bne 1f
    adr r3, timeout_storage
    ldrb r1, [r3, r1]
1:  cmp r0, #0x8b
    it eq
    addeq r0, #0xaa
    fb 0x0307d090

@ Map stored timeout indices to the five displayed indices.
timeout_get:
    ldrb r3, [r7, #24]
    adr r0, timeout_display
    ldrb r0, [r0, r3]
    strh r0, [r4, #12]
    strh r1, [r6, #4]
    .short 0xe000 | (((0x0307b490 - (PATCH_BASE + (. - _patch_start) + 4)) >> 1) & 0x7ff)
    .balign 4
timeout_display:
    .byte 1, 2, 3, 3, 3, 3, 4, 0
timeout_storage = timeout_display + 8
    .byte 7, 0, 1, 2, 6

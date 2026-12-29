@ patch 1 0307b162
#include "fw.inc"
@ r4 is the SAVE source, r7 live settings. Shorten the adjacent stock
@ byte copies to fit the preset identity copy before the native load call.
    add.w r2, r4, #0x230
    add.w r3, r7, #0x230

    .macro restore_byte offset, value, limit, fallback
    ldrb \value, [r2, #\offset]
    cmp \value, #\limit
    it hi
    movhi \value, \fallback
    strb \value, [r3, #\offset]
    .endm

    restore_byte 0x0f, r1, 1, r6
    restore_byte 0x0e, r1, 1, r6
    restore_byte 0x16, r1, 1, r0
    restore_byte 0x11, r0, 8, r6   @ Off plus eight SD catalog rows.
    restore_byte 0x12, r0, 7, r6

    ldrd r2, r3, [r4, #0x270]
    strd r2, r3, [r7, #0x270]
    fb 0x0307b1b2
    .org _patch_start + 0x50  @ Fail the build if the stock copy span is exceeded.

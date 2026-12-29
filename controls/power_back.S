@ patch 0 03063816
#include "fw.inc"
@ Only the native single Power-release case reaches this block.
@ The screen-off path still enters the stock wake handler.
    ldrb r0, [r7]
    cbnz r0, wake
    str.w r5, [r9, #16]      @ consume the native short-release count (r5 = 0)
    movw r0, #0x1000
    movt r0, #0x4000         @ native Back release
    .short 0xe000 | (((0x03063c64 - (PATCH_BASE + (. - _patch_start) + 4)) >> 1) & 0x7ff)
wake:
@ Existing wake handler starts at 0x03063828.

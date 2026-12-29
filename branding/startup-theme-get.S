@ patch 32 0307b220
#include "fw.inc"
@ The original UART diagnostic string's only caller is retired by the menu patch.
    cmp r0, #6
    fbeq 0x0307b404
    cmp r0, #0x10         @ Startup node 0x113 minus 0x103.
    fbne 0x0307b3ae
    ldrb.w r0, [r7, #0x25c]
    fb 0x0307b3f4
    .org _patch_start + 28

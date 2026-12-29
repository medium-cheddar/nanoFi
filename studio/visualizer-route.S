@ patch 27 0307c890
#include "fw.inc"
#include "play_syms.inc"
@ Only call module 35 while the native playback callback is installed.
    ldr r0, =0x03004038
    ldr r0, [r0]
    ldr r1, =0x030643a3
    cmp r0, r1
    bne 1f
    fbl gl_viz_render
1:  fb 0x0307cf44
    .ltorg

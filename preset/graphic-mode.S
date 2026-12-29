@ patch 0 03051590
#include "fw.inc"
@ The native Equalizer leaf confirms the selected stock mode.
    movs r2, #0
    strb.w r2, [r5, #0x241]
    fb 0x0307d3fc
    .org _patch_start + 0x10

@ patch 32 0307b2be
#include "fw.inc"
#include "eq-overlay.h"
    ldr.w r2, [r8, #0x14]
    ldrh  r2, [r2]
    cmp   r2, #0x86
#if EQ_DISPLAY_PREVIEW
    bne.n passthrough
#else
    fbne  0x0307d090
#endif
    fb    0x03051510
#if EQ_DISPLAY_PREVIEW
passthrough:
    .short 0xe000 | (((0x0307b2d8 - (PATCH_BASE + (. - _patch_start) + 4)) >> 1) & 0x7ff)
#endif
    .org _patch_start + 0x1a

@ patch 0 0306503a
#include "fw.inc"
@ Preflight presents the matching first frame or the native shutdown logo.
    movs r0, #0
    fbl 0x0305062c
    fbl 0x0306a9ec
    .org _patch_start + 16

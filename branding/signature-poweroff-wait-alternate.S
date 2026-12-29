@ patch 0 03064cdc
#include "fw.inc"
@ Preserve the ten native watchdog waits and their existing exit.
frame:
    mov r0, r4
    fbl 0x0305062c
    fbl 0x0306a9ec
    fbl 0x03067090
    adds r4, #1
    cmp r4, #10
    blo frame
    .org _patch_start + 26

@ patch 0 03065080
#include "fw.inc"
@ Preserve the ten native watchdog waits and their existing exit.
frame:
    mov r0, r4
    fbl 0x0305062c
    fbl 0x0306a9ec
    fbl 0x03067090
    adds r4, #1
    uxth r4, r4
    cmp r4, #10
    blo frame
    .org _patch_start + 26    @ stock LDR at 0306509a supplies the following store

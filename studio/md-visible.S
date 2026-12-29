@ patch 0 03051530
#include "fw.inc"
@ Keep the native visualization gate and skip PCM sampling when OLED is off.
    ldr r0, =0x0300c800
    ldrb r0, [r0]
    cbnz r0, 1f
    fb 0x030825f2
1:  movs r0, #0
    bx lr
    .ltorg
    .org _patch_start + 0x20

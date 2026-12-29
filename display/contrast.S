@ patch 4 0307a3e4
#include "fw.inc"
@ Live adjustment sends the contrast command, then uses the same table as
@ the boot and wake paths. Those paths already sent the command.
    push {r4, lr}
    mov r4, r0
    movs r0, #0x81
    fbl 0x0307a022
    mov r0, r4
    pop.w {r4, lr}
    fb 0x0307a410

    .org 0x2c
    cmp r0, #7
    it hi
    movhi r0, #0
    adr r1, contrast
    ldrb r0, [r1, r0]
    fb 0x0307a022
    .balign 4
contrast:
    .byte 1, 19, 37, 53, 80, 110, 150, 194

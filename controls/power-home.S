@ patch 0 03051624
#include "fw.inc"
@ Stock Power scan: r0 is held ticks, r5 is scanner state, r6 is zero.
    ldr r2, =0x03004a84
    ldrb r2, [r2]
    movs r3, #4              @ Settings returns Home with its icon selected.
    cmp r2, #10
    beq supported
    movs r3, #2              @ Native Home payload from the music browser.
    cmp r2, #3               @ Now Playing.
    beq supported
    cmp r2, #9               @ Music browser.
    bne stock
supported:
    cmp r0, #156             @ First scan slot at approximately two seconds.
    blo repeat
    movw r0, #801
    str r0, [r5, #60]
    str r6, [r5, #48]
    str r6, [r5, #40]
    sub sp, #32              @ Native window post copies 32 bytes.
    str r3, [sp]
    str r6, [sp, #4]
    str r6, [sp, #8]
    str r6, [sp, #12]
    str r6, [sp, #16]
    str r6, [sp, #20]
    str r6, [sp, #24]
    str r6, [sp, #28]
    movs r0, #0
    mov r1, sp
    fbl 0x0306bbca
    add sp, #32
    fb 0x03067844
stock:
    subs r0, #51
    cmp r0, #49
    bhs repeat
    fb 0x030677c0
repeat:
    fb 0x030677ce
    .ltorg
    .org _patch_start + 0x7c

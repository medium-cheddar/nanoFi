@ patch 0 03050628
#include "fw.inc"
@ The stock startup hook enters with its original saved register frame.
    fb 0x03051878

@ r0 is the native shutdown loop index. Return this frame's delay in r0.
shutdown_frame:
    push {r4-r6, lr}
    mov r4, r0
    ldr r0, =0x0300c3ec
    ldrb r0, [r0]
    cmp r0, #2
    bhs native
    add.w r0, r4, r0, lsl #4
    add.w r0, r0, #304
    movs r4, #70
    b draw
native:
    movs r0, #1
    movs r4, #250
draw:
    fbl 0x030697a8
    fbl 0x0306a736
    mov r0, r4
    pop {r4-r6, pc}
    .ltorg
    .org _patch_start + 0x30

@ patch 0 030515a0
#include "fw.inc"
@ r3 is the action. Check playback ownership before touching shared overlay RAM.
    ldr r0, =0x0300457c
    ldr r0, [r0]
    cbnz r0, reject
    ldr r1, =0x0300c01c
    ldr r0, [r1]
    cbnz r0, reject
    ldrh r0, [r1, #0x1e]
    cmp r0, #3
    beq reject
    push {r3, lr}
    movs r0, #66
    movs r1, #5
    fbl load_module
    pop.w {r0, lr}
    fb 0x03095800
reject:
    movs r0, #0x7e
    b notice
    .ltorg
    .org _patch_start + 0x40

@ Resident dialog entry at 0x030515e0. r0 is the message string record.
notice:
    push {r4, lr}
    sub sp, #16
    movs r1, #0x38
    strh r1, [sp]
    strh r0, [sp, #2]
    movs r1, #2
    str r1, [sp, #4]
    movs r1, #1
    strh r1, [sp, #8]
    ldr r0, =0x0300e6a4
    ldr r1, =0x0300465c
    mov r2, sp
    fbl 0x03059e0c
    movs r0, #0xe2
    fbl msg_post
    movs r0, #0
    add sp, #16
    pop {r4, pc}
    .ltorg
    .org _patch_start + 0x84

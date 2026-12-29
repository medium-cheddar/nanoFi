@ patch 0 03051878
#include "fw.inc"
@ The boot hook enters with r4-r6 and LR saved by the stock startup routine.
    ldr r0, =0x0300c3ec
    ldrb r0, [r0]
    cmp r0, #3
    beq done
    cmp r0, #2
    beq snowsky
    cmp r0, #1
    ite eq
    movweq r5, #277
    movne r5, #205
    movs r4, #0
    b custom
snowsky:
    movs r4, #240
    movs r5, #0
render:
    fbl 0x03067090
    mov r0, r4
    cbz r5, draw
    @ 36 moving disc frames, then 27 authored frames at half cadence.
    cmp r4, #36
    ite lo
    andlo r0, r4, #3
    subhs r0, r4, #36
    it hs
    lsrhs r0, r0, #1
    adds r0, r5
draw:
    fbl 0x030697a8
    fbl 0x0306a736
    movs r0, #25
    fbl 0x0306a9ec
    adds r4, #1
    cbz r5, factory
custom:
    cmp r4, #90
    blo render
    b done
factory:
    cmp.w r4, #276
    blo render
done:
    movs r0, #0
    pop {r4-r6, pc}
    .ltorg
    .org _patch_start + 0x6e

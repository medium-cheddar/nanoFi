@ patch 00 0x03056d5c
@ Codepage-to-Unicode (r0 = character, r1 = 1 for a double-byte character).
@ Stock reads a 2-byte table entry from eMMC, uncached, for every character of
@ every tag that is not UTF-16. All eight tables map 0x00-0x7f to itself, so
@ return ASCII at once. The rest is the stock routine with its duplicated
@ single/double-byte table read merged to make room. Same slot, no cave/RAM.
@ 0x03056db8-0x03056dc3 becomes unreachable; play_count_stub.S uses it.
#include "fw.inc"
    .balign 4
    cmp.n   r1, #1
    beq.n   1f
    cmp.n   r0, #128
    it      cc
    bxcc    lr
1:  push    {r0, r1, r4, r5, r6, lr}
    mov     r6, r1
    sub.n   sp, #8
    ldr.n   r0, [pc, #0x74]     @ settings
    ldr.n   r1, [pc, #0x78]     @ language -> table
    ldrb.n  r0, [r0, #16]
    ldrh.w  r5, [sp, #8]
    ldrb.n  r0, [r1, r0]
    ldr.n   r1, [pc, #0x64]     @ resource base
    ldr.n   r1, [r1]
    add.w   r4, r1, r0, lsl #17
    cmp.n   r6, #1
    bne.n   2f
    movs.n  r1, #2                  @ double-byte: swap to table order
    add.n   r0, sp, #8
    fbl     0x03059a4a
2:  ldrh.w    r0, [sp, #8]
    movs.n  r2, #2
    add.w   r0, r4, r0, lsl #1
    mov     r1, sp
    fbl     0x03069f5a
    ldrh.w  r0, [sp, #8]
    ldrh.w  r1, [sp]
    cbz     r0, 3f                  @ as stock: character 0 returns the entry
    cbnz    r1, 3f
    mov     r0, r5                  @ empty entry: stock fallback
    mov     r1, r6
    fbl     0x03056c34
    mov     r1, r0
3:  uxth    r0, r1
    add.n   sp, #16
    pop     {r4, r5, r6, pc}

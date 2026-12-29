@ MusicDeInit may see a zero track count while playback vectors are owned.
@ Reuse the stock cleanup when any playback vector is still installed.
    .syntax unified
    .thumb
    .text

    .global gl_deinit_gate
    .type gl_deinit_gate, %function
gl_deinit_gate:
    ldrh r0, [r0]
    cbnz r0, full_cleanup
    ldr r1, =0x03004000
    ldr r2, [r1, #104]
    ldr r3, =0x030826c3
    cmp r2, r3
    beq full_cleanup
    ldr r2, [r1, #108]
    ldr r3, =0x03082887
    cmp r2, r3
    beq full_cleanup
    ldr r2, [r1, #56]
    ldr r3, =0x030643a3
    cmp r2, r3
    bne idle_return
full_cleanup:
    ldr pc, =0x03083fd9
idle_return:
    bx lr
    .ltorg
    .size gl_deinit_gate, .-gl_deinit_gate

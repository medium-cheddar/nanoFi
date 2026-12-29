#if NANOFI_VISUALIZERS
    .syntax unified
    .thumb
    .text
    .global gl_viz_tap
    .type gl_viz_tap,%function
    .thumb_func
gl_viz_tap:
    push {r0, lr}
    ldr r0, [r7, #12]    @ Stock output pointer, already left aligned for I2S.
    ldr r1, [r7, #28]    @ Stock output length, now in 32-bit sample words.
    bl gl_viz_capture
    pop {r0, lr}
    ldr pc, =0x03059b99  @ Original call, with the incoming R0 intact.
    .ltorg
    .size gl_viz_tap, .-gl_viz_tap
#endif

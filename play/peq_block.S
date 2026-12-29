/*
 * peq_block_run(const struct peq_band *band, int hist[5], int *buf, u32 count)
 *
 * One biquad band over count (>= 1) Q12 samples of one channel, in place.
 * hist = {x1, x2, y1, y2, residue}; y1, y2 and residue are updated.
 * Bit-exact with peq_bank_stage() in peq_bank.h, including saturation at
 * +/-PEQ_HEADROOM and the carried rounding residue.
 *
 * r0-r4 b0,b1,b2,a1,a2   r5,r6 x history   r7,r8 y history
 * r9:r10 accumulator, biased by 1 << 27 (rounding)   r12 buf   lr count
 * The loop is unrolled twice so the histories swap roles instead of moving.
 */
#if NANOPEQ_MODE == 4 && NANOFI_PRESET_OVERLAY
    .syntax unified
    .cpu cortex-m3
    .thumb
    .text

    .macro STEP x1 x2 y1 y2 clamp back
    smlal r9, r10, r2, \x2
    ldr   \x2, [r12]
    smlal r9, r10, r4, \y2
    smlal r9, r10, r3, \y1
    smlal r9, r10, r1, \x1
    smlal r9, r10, r0, \x2
    lsrs  \y2, r9, #28
    orr   \y2, \y2, r10, lsl #4
    add   r10, r10, #0x4000000
    cmp   r10, #0x8000000
    bhs   \clamp
    bic   r9, r9, #0xf0000000
\back:
    movs  r10, #0
    str   \y2, [r12], #4
    subs  lr, lr, #1
    .endm

    .macro CLAMP y back
    subs  r10, r10, #0x4000000
    ite   mi
    movmi \y, #0xc0000000
    mvnpl \y, #0xc0000000
    mov   r9, #0x8000000
    b     \back
    .endm

    .global peq_block_run
    .type peq_block_run, %function
    .thumb_func
peq_block_run:
    push  {r1, r4-r11, lr}
    mov   r12, r2
    mov   lr, r3
    ldrd  r5, r6, [r1]
    ldrd  r7, r8, [r1, #8]
    ldr   r9, [r1, #16]
    add   r9, r9, #0x8000000
    ldm   r0, {r0-r4}
    mov   r10, #0
1:  STEP  r5 r6 r7 r8 3f 2
    beq   5f
    STEP  r6 r5 r8 r7 4f 6
    bne   1b
    b     7f
5:  mov   r11, r7
    mov   r7, r8
    mov   r8, r11
7:  pop   {r1}
    sub   r9, r9, #0x8000000
    strd  r7, r8, [r1, #8]
    str   r9, [r1, #16]
    pop   {r4-r11, pc}
3:  CLAMP r8 2b
4:  CLAMP r7 6b
    .size peq_block_run, . - peq_block_run
#endif

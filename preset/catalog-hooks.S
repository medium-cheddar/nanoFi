@ patch 0 030516b8
#include "fw.inc"
#include "eq-overlay.h"
@ Verified dead V3 LRC diagnostic region. Preserve the stock getter ABI.
    cmp r5, #0x86
    bne 1f
    push {r0-r4, lr}
    @ Handle zero can be a live file, and -1 is the closed sentinel.
    @ Check native playback dispatch before loading a shared overlay.
    ldr r3, =0x03004038
    ldr r3, [r3]
    ldr r4, =0x0306ab13
    cmp r3, r4
    bne 2f
    @ 0x0300c01c is not tested: it can stay set after playback closes.
    movs r0, #65
    movs r1, #5
    fbl load_module
    fbl EQ_CACHE_LABELS
2:  pop.w {r0-r4, lr}
1:  fb 0x0307b29e

    .org _patch_start + 0x2c
@ All four stock list paths pass the same language ID, buffer and capacity.
    @ Read the literals fixed by catalog-confirm.S within the same resident patch range.
    .equ cache_tag, _patch_start + (0x03051524 - PATCH_BASE)
    ldr r3, [r4, #20]
    ldrh r3, [r3]
    cmp r3, #0x86
    bne 3f
    ldrd r3, ip, cache_tag
    ldr r3, [r3]
    cmp r3, ip
    fbeq EQ_RENDER_LABEL
    @ Shared stock IDs must never give a Bluetooth message in the PEQ menu.
    @ This menu has no child ID above 0x8a.
    cmp r0, #0x88
    it hs
    movhs r0, #0x7f
3:  fb 0x030690f0
    .ltorg
    .org _patch_start + 0x58

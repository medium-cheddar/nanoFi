@ patch 1 0307ab54
#include "fw.inc"
@ Preserve native SAVE bytes 0x252–0x259. Use the adjacent tagged word at
@ 0x25c, the spare settings word used by SNOWYDAY's V3 screensaver prototype.
    ldrh.w r3, [sp, #0x51a]
    strh.w r3, [ip, #0x252]
    lsrs r3, r3, #8
    cmp r3, #1
    it hi
    strbhi.w r0, [ip, #0x253]
    ldr.w r3, [sp, #0x51c]
    str.w r3, [ip, #0x254]
    ldrh.w r3, [sp, #0x520]
    strh.w r3, [ip, #0x258]

    ldr.w r3, [sp, #0x524]
    push {r2}
    movw r2, #0x5400
    movt r2, #0x4e46
    subs r3, r3, r2
    cmp r3, #3
    it hi
    movhi r3, #0
    adds r3, r2
    str.w r3, [ip, #0x25c]
    pop {r2}
    b.n done
    .org _patch_start + 0x48
done:

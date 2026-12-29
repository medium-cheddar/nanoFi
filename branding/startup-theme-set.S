@ patch 32 0307c5fc
#include "fw.inc"
@ r0 is the option node minus 0x100. Use the native settings save tail.
    cmp r0, #0xe
    _t32_bcc 3, 0x0307d0fa
    subs r0, #0x15
    cmp r0, #3
    _t32_bcc 8, 0x0307d14a
    movw r3, #0x5400
    movt r3, #0x4e46
    adds r0, r3
    str.w r0, [r5, #0x25c]
    fb 0x0307d30e
    .org _patch_start + 36

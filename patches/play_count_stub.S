@ patch 00 0x03056db8
@ Stub for play_count_once: Z set -> countAll(r0, r1), else info[0].
#include "fw.inc"
    beq.n   1f
    ldrh.n  r0, [r4, #0]
    bx      lr
1:  fb      0x0305d1cc

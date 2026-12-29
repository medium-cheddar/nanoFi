@ patch 00 0x0306048c
@ Session setup (0x03060478): do not count the card a second time.
@ Module 33 (0x030832fe / 0x030834c6) has just stored countAll(filter, mode) in
@ info[0] when it calls this from 0x030835a2; stock walks every folder again
@ for the same number. Only callers in the 0x0308xxxx overlay (module 33) and
@ modes 1 and 3 reuse it. Every other caller still counts, as in stock.
@ In: r0 = info[242], r4 = info, r8 = filter. Needs tag_ascii_fast.patch
@ (the stub uses the bytes it frees at 0x03056db8).
#include "fw.inc"
    rsb.w   r7, r0, #11             @ 10 -> 1, 9 -> 2, anything else -> 3
    cmp.n   r7, #3
    it      hi
    movhi.n r7, #3
    ldr.n   r2, [sp, #28]           @ caller
    lsrs.n  r2, r2, #19             @ bit 0 set only for 0x0308xxxx
    ands.n  r2, r7                  @ NZ: module 33 and mode 1 or 3
    mov     r1, r7
    mov     r0, r8
    fbl     0x03056db8

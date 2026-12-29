@ patch 0 03051550
#include "fw.inc"
@ unsigned eq_text_swap(const struct eq_file *file)
@ Resident because it replaces its caller. Modules 67 and 68 run in module 65's
@ window. Flag 1 reloads module 65's code only, then this returns into it.
@ Private module memory is replaced. Catalog and volume are outside it.
    push {r4, lr}
    mov r4, r0
    movs r0, #67
    movs r1, #1
    fbl load_module
    mov r0, r4
    fbl 0x03095800
    mov r4, r0
    cbz r0, 1f
    movs r0, #68
    movs r1, #1
    fbl load_module
    fbl 0x03095800
    mov r4, r0
1:  movs r0, #65
    movs r1, #1
    fbl load_module
    mov r0, r4
    pop {r4, pc}
    .org _patch_start + 0x40

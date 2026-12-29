@ patch 32 0307e458
#include "fw.inc"
@ Populate five rows for the existing About layout and scroll handler.
    adr.w r1, empty
    adr.w r0, title
    strd r0, r1, [r6, #4]
    adr.w r0, software
    adr.w r2, version
    strd r0, r2, [r6, #20]
    adr.w r0, hardware
    adr.w r2, hardware_version
    strd r0, r2, [r6, #36]
    adr.w r0, build_id
    strd r0, r1, [r6, #52]
    adr.w r0, repository
    strd r0, r1, [r6, #68]
    ldr r7, =0x03005e7c
    fb 0x0307e4cc
    .ltorg
    .org _patch_start + (0x0307e49c - PATCH_BASE)
title:
    .hword 'n','a','n','o','F','i',' ',0x2014,' '
    .hword 'H','I','G','H',' ','F','I','D','E','L','I','T','Y',0
    .org _patch_start + (0x0307e4cc - PATCH_BASE)
    movs r0, #5
    strh r0, [r7, #0]
    .equ software, _patch_start + (0x0307e58c - PATCH_BASE)
    .equ version, _patch_start + (0x0307e5b0 - PATCH_BASE)
    .equ hardware, _patch_start + (0x0307e420 - PATCH_BASE)
    .equ hardware_version, _patch_start + (0x0307e448 - PATCH_BASE)
    .equ build_id, _patch_start + (0x0307e5c4 - PATCH_BASE)
    .equ empty, _patch_start + (0x0307e5e0 - PATCH_BASE)
    .equ repository, _patch_start + (0x0307e5ec - PATCH_BASE)
    strh r5, [r7, #4]
    movs r0, #1
    strh r0, [r7, #6]
    strh r5, [r7, #2]
    ldrh r0, [r7, #0]
    cmp r0, #0
    .hword 0xbfc4, 0x4b53      @ Stock ITT GT and row-buffer base load.
    mov.w ip, #60              @ Native scroll byte limit including the UTF-16 terminator.
    .hword 0xdd41              @ Stock BLE to the renderer setup.
    @ Five 96-byte rows use the original four-row 480-byte allocation.
    add.w r1, r4, r4, lsl #1
    add.w r8, r3, r1, lsl #5
    add.w r1, r6, r4, lsl #4
    movs r0, #0

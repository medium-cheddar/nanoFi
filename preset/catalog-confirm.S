@ patch 0 03051510
#include "fw.inc"
#include "eq-overlay.h"
    .balign 4
@ Dead V3 LRC diagnostic body. The menu owns an already loaded catalog.
    ldr r3, cache_tag
    ldr r3, [r3]
    ldr r2, cache_magic
    cmp r3, r2
    itt ne
    movne r0, #0
    bxne lr
    mov r0, r1
    fb EQ_MENU_CONFIRM
    @ Shared with catalog-hooks.S.
    .org _patch_start + 0x14
cache_tag:
    .word EQ_CACHE_TAG
    .org _patch_start + 0x18
cache_magic:
    .word EQ_CACHE_MAGIC
    .org _patch_start + 0x20

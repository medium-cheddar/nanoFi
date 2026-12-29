/* Upper 7 KiB of the playback diagnostic ring, shared by menu and playback.
 * Refresh overwrites this region. Reload the module after refresh.
 * Modules 65, 67 and 68 take turns in RAM. CATALOG and VOLUME outlive each exchange.
 */
MEMORY {
    RAM (rwx) : ORIGIN = 0x03095800, LENGTH = 0x1460
    CATALOG (rw) : ORIGIN = 0x03096c60, LENGTH = 0x2a0
    VOLUME (rw) : ORIGIN = 0x03096f00, LENGTH = 0x500
}
SECTIONS
{
    .text : ALIGN(4) {
        __eq_start = .;
        KEEP(*(.text.entry))
        *(.text*) *(.rodata*) *(.data*)
        . = ALIGN(4);
    } > RAM
    .bss (NOLOAD) : ALIGN(4) {
        __eq_bss = .;
        *(.bss*) *(COMMON)
        . = ALIGN(4);
        __eq_end = .;
    } > RAM
    .catalog (NOLOAD) : ALIGN(8) { *(.catalog*) } > CATALOG
    .volume (NOLOAD) : { eq_shared_volume = .; . += LENGTH(VOLUME); } > VOLUME
    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) *(.note*) }
}

#ifndef NANOFI_PRESET_SHARED_H
#define NANOFI_PRESET_SHARED_H

#include "fat32.h"
#include "fw.h"

/* Modules 65, 67 and 68 link this at one address (preset/overlay.ld). It holds
 * the mounted volume, sector buffer and parser while their code is exchanged. */
extern struct eq_volume eq_shared_volume;
#define volume eq_shared_volume
_Static_assert(sizeof(struct eq_volume) == 0x500, "update VOLUME in overlay.ld");

#define fw_read_sectors FW(0x0306c076, int, u32 dev, u32 lba, u32 count, void *buf)

/* The context is the native device number. */
static inline int read_device(void *context, uint32_t lba, uint8_t *sector)
{
    return fw_read_sectors((u32)context, lba, 1, sector);
}

#endif

#ifndef NANOFI_EXFAT_H
#define NANOFI_EXFAT_H

#include "fat32.h"

/* The exFAT volume boot sector is already in volume->sector. */
enum eq_status eq_mount_exfat(struct eq_volume *volume, uint32_t start, uint32_t sectors);
/* Visitor receives a UTF-16 filename and a null short alias. */
enum eq_status eq_discover_exfat_binary(struct eq_volume *volume, eq_visit visitor, void *context);
enum eq_status eq_discover_exfat_kinds(struct eq_volume *volume, unsigned kinds,
                                       eq_visit visitor, void *context);
enum eq_status eq_read_exfat_binary(struct eq_volume *volume, const char *name, uint32_t *size);

enum eq_status eq_read_exfat_label(struct eq_volume *volume, const uint16_t *label, uint32_t *size);

#endif

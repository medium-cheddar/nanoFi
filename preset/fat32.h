#ifndef NANOFI_PRESET_FAT32_H
#define NANOFI_PRESET_FAT32_H

#include <stdint.h>
#include "compile.h"

#define EQ_SECTOR_BYTES 512
#define EQ_SHORT_NAME_BYTES 13
#define EQ_LONG_NAME_UNITS 260

struct eq_volume {
    int (*read)(void *context, uint32_t lba, uint8_t sector[EQ_SECTOR_BYTES]);
    void *context;
    uint32_t fat, data, root, cluster_count;
    uint32_t cluster_sectors;
    uint8_t exfat;
    _Alignas(4) uint8_t sector[EQ_SECTOR_BYTES]; /* Native sector-read destination. */
    union {
        uint16_t long_name[EQ_LONG_NAME_UNITS];
        struct apo_parser parser;
    } scratch;
};

enum eq_status { EQ_OK, EQ_MISSING, EQ_INVALID, EQ_IO, EQ_LIMIT };

/* The caller supplies the mounted FAT32 partition's LBA and size, not an MBR. */
enum eq_status eq_mount(struct eq_volume *volume, uint32_t start, uint32_t sectors);

/* Preset kinds double as a discovery mask. */
enum eq_kind { EQ_KIND_EQB = 1, EQ_KIND_TXT = 2 };

struct eq_file {
    uint32_t first_sector, size, cluster;
    uint8_t kind, contiguous;
};

/* Names and file metadata are borrowed for the call. A long name is UTF-16
 * or null. The visitor must not reenter the volume. */
typedef int (*eq_visit)(void *context, const char alias[EQ_SHORT_NAME_BYTES],
                        const uint16_t *long_name, const struct eq_file *file);
enum eq_status eq_discover(struct eq_volume *volume, eq_visit visitor, void *context);
enum eq_status eq_discover_kinds(struct eq_volume *volume, unsigned kinds,
                                 eq_visit visitor, void *context);

/* Parse a discovered TXT file into volume->scratch.parser, following FAT32 or
 * exFAT clusters. Reads at most APO_MAX_BYTES through volume->sector. */
enum eq_status eq_parse_text(struct eq_volume *volume, const struct eq_file *file,
                             unsigned capacity);

/* Reselect by name from the current /EQ directory. On failure out is untouched. */
enum eq_status eq_select(struct eq_volume *volume, const char *name,
                         unsigned capacity, unsigned rate,
                         struct preset_coefficients *out);

/* On success the binary data resides in volume->sector until the next read. */
enum eq_status eq_read_binary(struct eq_volume *volume, const char *name, uint32_t *size);

/* Reopen by an exact UTF-16 name copied out of discovery scratch. */
enum eq_status eq_read_binary_label(struct eq_volume *volume, const uint16_t *label, uint32_t *size);

/* Binary selection reads a single data sector into the existing volume scratch. */
enum eq_status eq_discover_binary(struct eq_volume *volume, eq_visit visitor, void *context);
enum eq_status eq_select_binary(struct eq_volume *volume, const char *name, unsigned rate,
                                struct preset_coefficients *out);

#endif

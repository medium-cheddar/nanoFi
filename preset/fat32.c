#include "fat32.h"
#include "binary.h"
#if __STDC_HOSTED__
#include <string.h>
#else
int strcmp(const char *, const char *);
#endif

#define DIRECTORY_SECTORS 128
#define FAT_END 0x0ffffff8u

struct entry {
    char name[EQ_SHORT_NAME_BYTES];
    uint32_t cluster, size;
};

static int matches(const uint8_t *row, const char *literal, unsigned length)
{
    for (unsigned i = 0; i < length; ++i)
        if (row[i] != (uint8_t)literal[i])
            return 0;
    return 1;
}

static uint32_t le16(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | le16(p + 2) << 16;
}

static int good_cluster(const struct eq_volume *v, uint32_t cluster)
{
    return cluster >= 2 && cluster - 2 < v->cluster_count;
}

enum eq_status eq_mount(struct eq_volume *v, uint32_t start, uint32_t sectors)
{
    v->cluster_count = 0;
    if (!sectors || start > UINT32_MAX - sectors)
        return EQ_INVALID;
    if (v->read(v->context, start, v->sector))
        return EQ_IO;
    const uint8_t *b = v->sector;
    uint32_t per = b[13], reserved = le16(b + 14), copies = b[16];
    uint32_t total = le32(b + 32), fat_size = le32(b + 36);
    uint32_t root = le32(b + 44), flags = le16(b + 40);
    if (le16(b + 510) != 0xaa55 || le16(b + 11) != EQ_SECTOR_BYTES
        || le16(b + 17) || le16(b + 19) || le16(b + 22) || le16(b + 42)
        || !per || per > 128 || (per & (per - 1)) || !reserved || !copies
        || total > sectors || total <= reserved || !fat_size
        || fat_size > (total - reserved) / copies)
        return EQ_INVALID;
    unsigned active_fat = flags & 0x80 ? flags & 15 : 0;
    if (active_fat >= copies)
        return EQ_INVALID;
    uint32_t data = reserved + copies * fat_size;
    uint32_t count = (total - data) / per;
    if (count < 65525 || count >= 0x0ffffff5 || root < 2 || root - 2 >= count
        || fat_size <= (count + 1) / 128)
        return EQ_INVALID;
    v->fat = start + reserved + active_fat * fat_size;
    v->data = start + data;
    v->root = root;
    v->cluster_count = count;
    v->cluster_sectors = per;
    v->exfat = 0;
    return EQ_OK;
}

static uint32_t first_sector(const struct eq_volume *v, uint32_t cluster)
{
    return v->data + (cluster - 2) * v->cluster_sectors;
}

static enum eq_status next_cluster(struct eq_volume *v, uint32_t *cluster)
{
    if (v->read(v->context, v->fat + *cluster / 128, v->sector))
        return EQ_IO;
    *cluster = le32(v->sector + (*cluster % 128) * 4) & 0x0fffffffu;
    return *cluster >= FAT_END || good_cluster(v, *cluster) ? EQ_OK : EQ_INVALID;
}

static int short_name(char *name, const uint8_t *row)
{
    unsigned pos = 0;
    for (unsigned i = 0; i < 11; ++i) {
        if (row[i] == ' ')
            continue;
        if (row[i] < 0x21 || row[i] > 0x7e || row[i] == '.' ||
            row[i] == '/' || row[i] == '\\')
            return 0;
        if (i == 8)
            name[pos++] = '.';
        name[pos++] = row[i];
    }
    name[pos] = 0;
    return pos != 0;
}

struct lfn_state {
    unsigned remaining, slots;
    uint8_t checksum;
};

static void lfn_slot(struct eq_volume *v, struct lfn_state *state, const uint8_t *row)
{
    unsigned order = row[0] & 31;
    if ((row[0] & 0xa0) || !order || order > 20 || row[12] || le16(row + 26)) {
        state->slots = 0;
        return;
    }
    if (row[0] & 0x40)
        *state = (struct lfn_state){order, order, row[13]};
    if (!state->slots || order != state->remaining || row[13] != state->checksum) {
        state->slots = 0;
        return;
    }
    static const uint8_t positions[] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    for (unsigned i = 0; i < sizeof positions; ++i)
        v->scratch.long_name[(order - 1) * 13 + i] = le16(row + positions[i]);
    --state->remaining;
}

static const uint16_t *lfn_name(struct eq_volume *v, const struct lfn_state *state,
                                const uint8_t *row, const char *extension)
{
    if (!state->slots || state->remaining)
        return 0;
    uint8_t checksum = 0;
    for (unsigned i = 0; i < 11; ++i)
        checksum = ((checksum >> 1) | (checksum << 7)) + row[i];
    if (checksum != state->checksum)
        return 0;
    unsigned length = 0, end = state->slots * 13;
    while (length < end && v->scratch.long_name[length]) {
        uint16_t ch = v->scratch.long_name[length++];
        if (ch < 32 || ch == 0xffff || ch == '/' || ch == '\\')
            return 0;
    }
    if (length < 5 || length > 255 || v->scratch.long_name[length - 4] != '.'
        || (v->scratch.long_name[length - 3] | 32) != (extension[0] | 32)
        || (v->scratch.long_name[length - 2] | 32) != (extension[1] | 32)
        || (v->scratch.long_name[length - 1] | 32) != (extension[2] | 32))
        return 0;
    if (length < end)
        for (unsigned i = length + 1; i < end; ++i)
            if (v->scratch.long_name[i] != 0xffff)
                return 0;
    v->scratch.long_name[length] = 0;
    return v->scratch.long_name;
}

static unsigned preset_kind(const uint8_t *extension, unsigned kinds)
{
    if (kinds & EQ_KIND_EQB && matches(extension, "EQB", 3))
        return EQ_KIND_EQB;
    return kinds & EQ_KIND_TXT && matches(extension, "TXT", 3) ? EQ_KIND_TXT : 0;
}

/* Search just the root for EQ, then inspect its entries in directory order. */
static enum eq_status scan(struct eq_volume *v, uint32_t cluster, const char *name,
                           int root, struct entry *found, eq_visit visitor, void *context,
                           unsigned kinds, const uint16_t *label)
{
    int lookup = name || label;
    unsigned scanned = 0;
    struct lfn_state lfn = {0};
    while (good_cluster(v, cluster)) {
        for (unsigned i = 0; i < v->cluster_sectors; ++i) {
            if (++scanned > DIRECTORY_SECTORS)
                return EQ_LIMIT;
            if (v->read(v->context, first_sector(v, cluster) + i, v->sector))
                return EQ_IO;
            for (unsigned offset = 0; offset < EQ_SECTOR_BYTES; offset += 32) {
                const uint8_t *row = v->sector + offset;
                if (!row[0])
                    return lookup ? EQ_MISSING : EQ_OK;
                if (!root && row[0] != 0xe5 && row[11] == 0x0f) {
                    lfn_slot(v, &lfn, row);
                    continue;
                }
                const uint16_t *long_name = !root && row[0] != 0xe5 && !(row[11] & 24)
                    ? lfn_name(v, &lfn, row, (const char *)row + 8) : 0;
                lfn.slots = 0;
                if (row[0] == 0xe5 || row[11] & 8 || !!(row[11] & 16) != root)
                    continue;
                unsigned kind = root ? (unsigned)matches(row, "EQ         ", 11) : preset_kind(row + 8, kinds);
                if (!kind)
                    continue;
                struct entry entry;
                if (!short_name(entry.name, row) || (name && strcmp(name, entry.name)))
                    continue;
                if (label) {
                    unsigned j = 0;
                    if (!long_name)
                        continue;
                    while (long_name[j] && long_name[j] == label[j])
                        ++j;
                    if (long_name[j] != label[j])
                        continue;
                }
                entry.cluster = (le16(row + 20) << 16) | le16(row + 26);
                entry.size = le32(row + 28);
                if (!good_cluster(v, entry.cluster)
                    || (!root && (!entry.size || entry.size > (kind == EQ_KIND_TXT ? APO_MAX_BYTES : EQB_MAX_BYTES))))
                    continue;
                if (lookup) {
                    *found = entry;
                    return EQ_OK;
                }
                struct eq_file file = {first_sector(v, entry.cluster), entry.size, entry.cluster, kind, 0};
                if (!visitor(context, entry.name, long_name, &file))
                    return EQ_OK;
            }
        }
        enum eq_status result = next_cluster(v, &cluster);
        if (result != EQ_OK)
            return result;
    }
    return lookup ? EQ_MISSING : EQ_OK;
}

enum eq_status eq_discover_kinds(struct eq_volume *v, unsigned kinds,
                                 eq_visit visitor, void *context)
{
    if (!v->cluster_count || !visitor)
        return EQ_INVALID;
    struct entry folder;
    enum eq_status result = scan(v, v->root, "EQ", 1, &folder, 0, 0, 0, 0);
    return result == EQ_OK ? scan(v, folder.cluster, 0, 0, 0, visitor, context, kinds, 0) : result;
}

enum eq_status eq_select(struct eq_volume *v, const char *name,
                         unsigned capacity, unsigned rate,
                         struct preset_coefficients *out)
{
    if (!v->cluster_count || !name || !out)
        return EQ_INVALID;
    struct entry folder, file;
    enum eq_status result = scan(v, v->root, "EQ", 1, &folder, 0, 0, 0, 0);
    if (result != EQ_OK)
        return result;
    result = scan(v, folder.cluster, name, 0, &file, 0, 0, EQ_KIND_TXT, 0);
    if (result != EQ_OK)
        return result;

    struct eq_file location = {first_sector(v, file.cluster), file.size, file.cluster, EQ_KIND_TXT, 0};
    result = eq_parse_text(v, &location, capacity);
    if (result != EQ_OK)
        return result;
    return preset_compile(&v->scratch.parser.preset, rate, out) ? EQ_OK : EQ_INVALID;
}

enum eq_status eq_discover(struct eq_volume *v, eq_visit visitor, void *context)
{
    return eq_discover_kinds(v, EQ_KIND_TXT, visitor, context);
}

enum eq_status eq_discover_binary(struct eq_volume *v, eq_visit visitor, void *context)
{
    return eq_discover_kinds(v, EQ_KIND_EQB, visitor, context);
}

static enum eq_status read_binary(struct eq_volume *v, const char *name,
                                  const uint16_t *label, uint32_t *size)
{
    if (!v->cluster_count || (!name && !label) || !size)
        return EQ_INVALID;
    struct entry folder, file;
    enum eq_status result = scan(v, v->root, "EQ", 1, &folder, 0, 0, 0, 0);
    if (result != EQ_OK)
        return result;
    result = scan(v, folder.cluster, name, 0, &file, 0, 0, EQ_KIND_EQB, label);
    if (result != EQ_OK)
        return result;
    if (v->read(v->context, first_sector(v, file.cluster), v->sector))
        return EQ_IO;
    *size = file.size;
    return EQ_OK;
}

enum eq_status eq_read_binary(struct eq_volume *v, const char *name, uint32_t *size)
{
    return read_binary(v, name, 0, size);
}

enum eq_status eq_read_binary_label(struct eq_volume *v, const uint16_t *label, uint32_t *size)
{
    return label && *label ? read_binary(v, 0, label, size) : EQ_INVALID;
}

enum eq_status eq_select_binary(struct eq_volume *v, const char *name, unsigned rate,
                                struct preset_coefficients *out)
{
    uint32_t size;
    if (!out)
        return EQ_INVALID;
    enum eq_status result = eq_read_binary(v, name, &size);
    if (result != EQ_OK)
        return result;
    return eqb_decode(v->sector, size, rate, out) ? EQ_OK : EQ_INVALID;
}

#include "exfat.h"
#include "binary.h"

#define EXFAT_EOC 0xfffffff8u
#define DIRECTORY_LIMIT 128u

struct stream {
    uint32_t cluster, size;
    uint8_t contiguous;
};

static uint32_t le(const uint8_t *p, unsigned bytes)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < bytes; ++i)
        value |= (uint32_t)p[i] << (8 * i);
    return value;
}

static int valid_cluster(const struct eq_volume *v, uint32_t cluster)
{
    return cluster >= 2 && cluster - 2 < v->cluster_count;
}

enum eq_status eq_mount_exfat(struct eq_volume *v, uint32_t start, uint32_t sectors)
{
    const uint8_t *b = v->sector;
    unsigned shift = b[109], copies = b[110], active = b[106] & 1;
    uint32_t total = le(b + 72, 4), fat = le(b + 80, 4), fat_len = le(b + 84, 4);
    uint32_t heap = le(b + 88, 4), count = le(b + 92, 4), root = le(b + 96, 4);
    v->cluster_count = 0;
    if (le(b + 3, 4) != 0x41465845 || le(b + 7, 4) != 0x20202054
        || b[108] != 9 || shift > 16 || le(b + 510, 2) != 0xaa55
        || le(b + 76, 4) || !total || total > sectors || start > UINT32_MAX - total
        || (copies != 1 && copies != 2) || active >= copies || fat < 24
        || heap <= fat || heap >= total || !fat_len || fat_len > (heap - fat) / copies
        || !count || count > (total - heap) >> shift || fat_len <= (count + 1) / 128
        || root < 2 || root - 2 >= count)
        return EQ_INVALID;
    v->fat = start + fat + active * fat_len;
    v->data = start + heap;
    v->root = root;
    v->cluster_count = count;
    v->cluster_sectors = 1u << shift;
    v->exfat = 1;
    return EQ_OK;
}

static unsigned fold(unsigned c)
{
    return c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c;
}

static int matches_name(const uint16_t *entry, const char *name, unsigned length)
{
    for (unsigned i = 0; i < length; ++i)
        if (!name[i] || fold(entry[i]) != fold((unsigned char)name[i]))
            return 0;
    return !name[length];
}

static uint16_t checksum(uint16_t sum, const uint8_t *entry, int primary)
{
    for (unsigned i = 0; i < 32; ++i)
        if (!primary || (i != 2 && i != 3))
            sum = (uint16_t)((sum >> 1 | sum << 15) + entry[i]);
    return sum;
}

static enum eq_status scan(struct eq_volume *v, struct stream dir, const char *name,
                           int directory, struct stream *out, eq_visit visitor, void *context,
                           const uint16_t *label_to_find, unsigned kinds)
{
    int lookup = name || label_to_find;
    uint16_t *label = v->scratch.long_name;
    unsigned length = 0, copied = 0;

    uint32_t cluster = dir.cluster;
    unsigned scanned = 0, pending = 0;
    uint16_t expected_sum = 0, sum = 0;
    struct stream file = {0};
    while (valid_cluster(v, cluster)) {
        uint32_t first = v->data + (cluster - 2) * v->cluster_sectors;
        for (unsigned i = 0; i < v->cluster_sectors; ++i) {
            if (dir.size && scanned >= dir.size / EQ_SECTOR_BYTES)
                return lookup ? EQ_MISSING : EQ_OK;
            if (++scanned > DIRECTORY_LIMIT)
                return EQ_LIMIT;
            if (v->read(v->context, first + i, v->sector))
                return EQ_IO;
            for (unsigned offset = 0; offset < EQ_SECTOR_BYTES; offset += 32) {
                const uint8_t *entry = v->sector + offset;
                if (!entry[0])
                    return lookup ? EQ_MISSING : EQ_OK;
                if (entry[0] == 0x85) {
                    copied = length = 0;
                    pending = entry[1] >= 2 && entry[1] <= 18 && !!(entry[4] & 16) == directory
                        ? entry[1] : 0;
                    if (pending) {
                        expected_sum = le(entry + 2, 2);
                        sum = checksum(0, entry, 1);
                    }
                } else if (entry[0] == 0xc0 && pending && !length) {
                    file.cluster = le(entry + 20, 4);
                    file.size = le(entry + 24, 4);
                    file.contiguous = !!(entry[1] & 2);
                    length = entry[3];
                    unsigned needed = 1 + (length + 14) / 15;
                    if (length && pending == needed && (entry[1] & 1) &&
                        valid_cluster(v, file.cluster) && file.size &&
                        !le(entry + 12, 4) && !le(entry + 28, 4) &&
                        le(entry + 8, 4) == file.size) {
                        sum = checksum(sum, entry, 0);
                        --pending;
                        continue;
                    }
                    pending = 0;
                } else if (entry[0] == 0xc1 && pending && copied < length) {
                    unsigned end = copied + 15;
                    if (end > length)
                        end = length;
                    for (unsigned j = 0; copied < end; ++j)
                        label[copied++] = le(entry + 2 + 2 * j, 2);
                    sum = checksum(sum, entry, 0);
                    if (--pending == 0 && copied == length && sum == expected_sum) {
                        label[length] = 0;
                        unsigned matched = 0;
                        if (label_to_find)
                            while (matched < length && label_to_find[matched] &&
                                   label[matched] == label_to_find[matched])
                                ++matched;
                        if ((name && matches_name(label, name, length)) ||
                            (label_to_find && matched == length && !label_to_find[matched])) {
                            *out = file;
                            return EQ_OK;
                        }
                        unsigned kind = 0;
                        if (!lookup && length > 4 && label[length - 4] == '.') {
                            const uint16_t *extension = label + length - 3;
                            if (file.size <= EQB_MAX_BYTES && matches_name(extension, "EQB", 3))
                                kind = EQ_KIND_EQB;
                            else if (file.size <= APO_MAX_BYTES && matches_name(extension, "TXT", 3))
                                kind = EQ_KIND_TXT;
                        }
                        if (kind & kinds) {
                            struct eq_file location = {
                                v->data + (file.cluster - 2) * v->cluster_sectors, file.size,
                                file.cluster, kind, file.contiguous,
                            };
                            if (!visitor(context, 0, label, &location))
                                return EQ_OK;
                        }
                    }
                } else {
                    pending = 0;
                }
            }
        }
        if (dir.contiguous) {
            ++cluster;
        } else {
            if (v->read(v->context, v->fat + cluster / 128, v->sector))
                return EQ_IO;
            cluster = le(v->sector + (cluster % 128) * 4, 4);
            if (cluster >= EXFAT_EOC)
                return lookup ? EQ_MISSING : EQ_OK;
        }
    }
    return EQ_INVALID;
}

enum eq_status eq_discover_exfat_kinds(struct eq_volume *v, unsigned kinds,
                                       eq_visit visitor, void *context)
{
    struct stream folder;
    if (!visitor)
        return EQ_INVALID;
    enum eq_status result = scan(v, (struct stream){.cluster = v->root}, "EQ", 1, &folder, 0, 0, 0, 0);
    if (result != EQ_OK)
        return result;
    if (folder.size % EQ_SECTOR_BYTES)
        return EQ_INVALID;
    return scan(v, folder, 0, 0, 0, visitor, context, 0, kinds);
}

enum eq_status eq_discover_exfat_binary(struct eq_volume *v, eq_visit visitor, void *context)
{
    return eq_discover_exfat_kinds(v, EQ_KIND_EQB, visitor, context);
}

static enum eq_status read_binary(struct eq_volume *v, const char *name,
                                  const uint16_t *label, uint32_t *size)
{
    struct stream folder, file;
    enum eq_status result = scan(v, (struct stream){.cluster = v->root}, "EQ", 1, &folder, 0, 0, 0, 0);
    if (result != EQ_OK)
        return result;
    if (folder.size % EQ_SECTOR_BYTES)
        return EQ_INVALID;
    result = scan(v, folder, name, 0, &file, 0, 0, label, 0);
    if (result != EQ_OK)
        return result;
    if (file.size > EQB_MAX_BYTES)
        return EQ_INVALID;
    if (v->read(v->context, v->data + (file.cluster - 2) * v->cluster_sectors, v->sector))
        return EQ_IO;
    *size = file.size;
    return EQ_OK;
}

enum eq_status eq_read_exfat_binary(struct eq_volume *v, const char *name, uint32_t *size)
{
    return read_binary(v, name, 0, size);
}

enum eq_status eq_read_exfat_label(struct eq_volume *v, const uint16_t *label, uint32_t *size)
{
    return label && *label ? read_binary(v, 0, label, size) : EQ_INVALID;
}

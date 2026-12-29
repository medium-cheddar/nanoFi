#include "exfat.h"
#include <assert.h>
#include <string.h>

static uint8_t sectors[5][EQ_SECTOR_BYTES];

static int read_sector(void *context, uint32_t lba, uint8_t *data)
{
    (void)context;
    assert(lba < 5);
    memcpy(data, sectors[lba], EQ_SECTOR_BYTES);
    return 0;
}

static void entry_set(uint8_t *set, const char *name, unsigned cluster, int directory)
{
    unsigned len = strlen(name), entries = 2 + (len + 14) / 15;
    memset(set, 0, entries * 32);
    set[0] = 0x85;
    set[1] = entries - 1;
    set[4] = directory ? 16 : 0;
    set[32] = 0xc0;
    set[33] = 3; /* Allocated, contiguous. */
    set[35] = len;
    set[41] = set[57] = directory ? 4 : 0;
    set[40] = set[56] = directory ? 0 : 32;
    set[52] = cluster;
    for (unsigned i = 0; i < len; ++i) {
        uint8_t *entry = set + 64 + (i / 15) * 32;
        entry[0] = 0xc1;
        entry[2 + 2 * (i % 15)] = name[i];
    }
    uint16_t sum = 0;
    for (unsigned i = 0; i < entries * 32; ++i)
        if (i != 2 && i != 3)
            sum = (sum >> 1 | sum << 15) + set[i];
    set[2] = sum;
    set[3] = sum >> 8;
}

static int visit(void *context, const char *alias, const uint16_t *name, const struct eq_file *file)
{
    assert(file->size == 32 && file->first_sector == 4);
    const char *expected = "Dusk Reference preset.eqb";
    assert(!alias);
    for (; *expected; ++expected, ++name)
        assert(*name == (uint8_t)*expected);
    assert(!*name);
    ++*(unsigned *)context;
    return 1;
}

static void put32(uint8_t *field, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        field[i] = value >> (8 * i);
}

static void test_large_clusters(void)
{
    struct eq_volume volume = {0};
    uint8_t *boot = volume.sector;
    const uint32_t partition = 2048, total = 125000000, heap = 4096;
    memcpy(boot + 3, "EXFAT   ", 8);
    put32(boot + 72, total);
    put32(boot + 80, 24);
    put32(boot + 84, heap - 24);
    put32(boot + 88, heap);
    put32(boot + 92, (total - heap) / 256);
    put32(boot + 96, 2);
    boot[108] = 9;
    boot[109] = 8;
    boot[110] = 1;
    boot[510] = 0x55;
    boot[511] = 0xaa;
    assert(eq_mount_exfat(&volume, partition, total) == EQ_OK);
    assert(volume.cluster_sectors == 256 && volume.data == partition + heap);
    boot[109] = 17;
    assert(eq_mount_exfat(&volume, partition, total) == EQ_INVALID);
}

int main(void)
{
    test_large_clusters();
    struct eq_volume volume = {
        .read = read_sector, .data = 1, .root = 2,
        .cluster_count = 4, .cluster_sectors = 1,
    };
    const char *long_name = "Dusk Reference preset.eqb";
    entry_set(sectors[1], "EQ", 3, 1);
    for (unsigned i = 0; i < 15; ++i)
        sectors[2][i * 32] = 0x01; /* Inactive records before the entry set. */
    uint8_t set[128];
    entry_set(set, long_name, 5, 0);
    memcpy(sectors[2] + 480, set, 32);
    memcpy(sectors[3], set + 32, 96);
    memcpy(sectors[4], "EQB1", 4);

    uint16_t saved[32] = {0};
    for (unsigned i = 0; long_name[i]; ++i)
        saved[i] = (uint8_t)long_name[i];
    unsigned count = 0;
    assert(eq_discover_exfat_binary(&volume, visit, &count) == EQ_OK && count == 1);
    uint32_t size;
    assert(eq_read_exfat_binary(&volume, "DUSK REFERENCE PRESET.EQB", &size) == EQ_OK);
    assert(size == 32 && !memcmp(volume.sector, "EQB1", 4));
    assert(eq_read_exfat_binary(&volume, "Dusk", &size) == EQ_MISSING);
    assert(eq_read_exfat_label(&volume, saved, &size) == EQ_OK && size == 32);
    saved[0] = 'd';
    assert(eq_read_exfat_label(&volume, saved, &size) == EQ_MISSING);
    saved[0] = 'D';

    sectors[3][64 + 2] ^= 1; /* Corrupt a secondary without updating the checksum. */
    count = 0;
    assert(eq_discover_exfat_binary(&volume, visit, &count) == EQ_OK && count == 0);
    assert(eq_read_exfat_binary(&volume, long_name, &size) == EQ_MISSING);
    assert(eq_read_exfat_label(&volume, saved, &size) == EQ_MISSING);

    entry_set(sectors[2], "PRESET1.EQB", 5, 0);
    sectors[2][96] = 0;
    assert(eq_read_exfat_binary(&volume, "PRESET1.EQB", &size) == EQ_OK && size == 32);
}

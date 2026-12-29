#include "fat32.h"
#include "binary.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct disk {
    FILE *stream;
    unsigned reads;
    unsigned fail_on;
};

static int read_sector(void *context, uint32_t lba, uint8_t *sector)
{
    struct disk *disk = context;
    if (++disk->reads == disk->fail_on)
        return -1;
    return fseek(disk->stream, (long)lba * EQ_SECTOR_BYTES, SEEK_SET)
        || fread(sector, 1, EQ_SECTOR_BYTES, disk->stream) != EQ_SECTOR_BYTES;
}

struct catalog {
    unsigned count;
    int good, bad, alias;
    char saved_alias[EQ_SHORT_NAME_BYTES];
};

static int collect(void *context, const char *name, const uint16_t *long_name, const struct eq_file *file)
{
    assert(file->size && file->first_sector);
    struct catalog *c = context;
    ++c->count;
    if (!strcmp(name, "GOOD.TXT"))
        c->good = 1;
    else if (!strcmp(name, "BAD.TXT"))
        c->bad = 1;
    else if (!strncmp(name, "KADENZ", 6) && strstr(name, ".TXT")) {
        const char expected[] = "Kadenz Balanced.txt";
        assert(long_name);
        for (unsigned i = 0; i < sizeof expected; ++i)
            assert(long_name[i] == (unsigned char)expected[i]);
        c->alias = 1;
        strcpy(c->saved_alias, name);
    }
    return 1;
}

struct binary_name {
    char alias[EQ_SHORT_NAME_BYTES];
    uint16_t label[EQ_LONG_NAME_UNITS];
};

static int collect_binary(void *context, const char *alias, const uint16_t *long_name, const struct eq_file *file)
{
    assert(file->size && file->first_sector);
    const char expected[] = "Kadenz Balanced.eqb";
    assert(long_name);
    for (unsigned i = 0; i < sizeof expected; ++i)
        assert(long_name[i] == (unsigned char)expected[i]);
    struct binary_name *saved = context;
    strcpy(saved->alias, alias);
    memcpy(saved->label, long_name, sizeof expected * sizeof *long_name);
    return 1;
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    struct disk disk = {.stream = fopen(argv[1], "rb")};
    assert(disk.stream);
    struct eq_volume volume = {.read = read_sector, .context = &disk};
    assert(eq_mount(&volume, 2048, 129024) == EQ_OK);
    struct catalog catalog = {0};
    unsigned before = disk.reads;
    assert(eq_discover(&volume, collect, &catalog) == EQ_OK);
    assert(catalog.count == 3 && catalog.good && catalog.bad && catalog.alias);
    assert(disk.reads - before <= 4);

    struct apo_preset expected;
    struct preset_coefficients reference, result;
    const char source[] = "Preamp: -2.12345 dB\nFilter: ON PK Fc 1000.12345 Hz Gain 2.12345 dB Q 1.12345\n";
    assert(apo_parse(source, sizeof source - 1, 10, &expected) == 0);
    for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
        assert(preset_compile(&expected, rate, &reference));
        assert(eq_select(&volume, "GOOD.TXT", 10, rate, &result) == EQ_OK);
        assert(result.count == 1 && result.preamp == reference.preamp);
        assert(memcmp(result.bands, reference.bands, sizeof result.bands) == 0);
        assert(eq_select(&volume, catalog.saved_alias, 10, rate, &result) == EQ_OK);
        assert(result.count == reference.count && result.preamp == reference.preamp);
        assert(memcmp(result.bands, reference.bands, sizeof result.bands) == 0);
    }

    struct preset_coefficients previous = result;
    assert(eq_select(&volume, "BAD.TXT", 10, 44100, &result) == EQ_INVALID);
    assert(eq_select(&volume, "OUTSIDE.TXT", 10, 44100, &result) == EQ_MISSING);
    assert(eq_select(&volume, "GOOD.TXT", 0, 44100, &result) == EQ_INVALID);
    assert(eq_select(&volume, "GOOD.TXT", 10, 96000, &result) == EQ_INVALID);
    disk.fail_on = disk.reads + 3;
    assert(eq_select(&volume, "GOOD.TXT", 10, 44100, &result) == EQ_IO);
    assert(memcmp(result.bands, previous.bands, sizeof result.bands) == 0);
    assert(result.count == previous.count && result.preamp == previous.preamp);
    if (argc == 3) {
        struct binary_name saved = {0};
        assert(eq_discover_binary(&volume, collect_binary, &saved) == EQ_OK);
        const char *alias = saved.alias;
        assert(*alias);
        for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
            assert(preset_compile(&expected, rate, &reference));
            assert(eq_select_binary(&volume, alias, rate, &result) == EQ_OK);
            assert(result.count == reference.count && result.preamp == reference.preamp);
            assert(!memcmp(result.bands, reference.bands, sizeof result.bands));
            uint32_t size;
            assert(eq_read_binary_label(&volume, saved.label, &size) == EQ_OK);
            assert(eqb_decode(volume.sector, size, rate, &result));
            assert(result.count == reference.count && result.preamp == reference.preamp);
            assert(!memcmp(result.bands, reference.bands, sizeof result.bands));
        }
        uint32_t size;
        saved.label[0] = 'k';
        assert(eq_read_binary_label(&volume, saved.label, &size) == EQ_MISSING);
        assert(eq_select_binary(&volume, alias, 96000, &result) == EQ_INVALID);
        assert(eq_select_binary(&volume, "GOOD.TXT", 48000, &result) == EQ_MISSING);
        disk.fail_on = disk.reads + 3;
        assert(eq_select_binary(&volume, alias, 48000, &result) == EQ_IO);
        assert(result.count == reference.count && result.preamp == reference.preamp);
        assert(!memcmp(result.bands, reference.bands, sizeof result.bands));
    }
    fclose(disk.stream);
    puts("FAT32 /EQ discovery, short alias, Q28 selection and failure isolation passed.");
}

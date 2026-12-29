/* Streamed TXT loading over FAT32 and exFAT clusters, checked against the
 * whole-buffer parser and the EQB encoder. Optional arguments name TXT files. */
#include "binary.h"
#include "fat32.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CLUSTERS = 64, FAT = 1, DATA = 3 };
static unsigned char disk[(DATA + CLUSTERS * 4) * 512];
static unsigned reads, fail_on;

static int read_sector(void *context, uint32_t lba, uint8_t *sector)
{
    (void)context;
    assert(lba < sizeof disk / 512);
    if (++reads == fail_on)
        return -1;
    memcpy(sector, disk + lba * 512, 512);
    return 0;
}

static void link_cluster(unsigned cluster, uint32_t next)
{
    memcpy(disk + FAT * 512 + cluster * 4, &next, 4);
}

static struct eq_volume volume_for(unsigned per, int exfat)
{
    return (struct eq_volume){.read = read_sector, .fat = FAT, .data = DATA,
        .cluster_count = CLUSTERS, .cluster_sectors = per, .exfat = exfat};
}

/* Place clusters backwards when fragmented, so contiguous reads would fail. */
static struct eq_file place(const char *text, unsigned size, unsigned per, int contiguous)
{
    memset(disk, 0xee, sizeof disk);
    unsigned bytes = per * 512, count = (size + bytes - 1) / bytes;
    for (unsigned i = 0; i < count; ++i) {
        unsigned cluster = contiguous ? 10 + i : 40 - 3 * i;
        unsigned length = size - i * bytes < bytes ? size - i * bytes : bytes;
        memcpy(disk + (DATA + (cluster - 2) * per) * 512, text + i * bytes, length);
        if (!contiguous)
            link_cluster(cluster, i + 1 == count ? 0xffffffff : cluster - 3);
    }
    return (struct eq_file){.size = size, .cluster = contiguous ? 10 : 40, .kind = EQ_KIND_TXT,
                            .contiguous = contiguous};
}

static size_t load(struct eq_volume *v, struct eq_file *file, unsigned char *record)
{
    struct preset_coefficients bank;
    reads = 0;
    return eq_parse_text(v, file, EQB_MAX_BANDS) == EQ_OK
        ? eqb_encode(&v->scratch.parser.preset, record, &bank) : 0;
}

/* Every cluster layout must agree with the whole-buffer parser. */
static size_t check(const char *text, unsigned size, unsigned char *out)
{
    struct apo_preset preset;
    struct preset_coefficients bank;
    unsigned char expected[EQB_MAX_BYTES], record[EQB_MAX_BYTES];
    size_t want = apo_parse(text, size, EQB_MAX_BANDS, &preset) ? 0 : eqb_encode(&preset, expected, &bank);
    for (unsigned per = 1; per <= 4; per *= 2)
        for (int layout = 0; layout < 3; ++layout) {
            struct eq_file file = place(text, size, per, layout == 2);
            struct eq_volume v = volume_for(per, layout != 0);
            assert(load(&v, &file, record) == want);
            assert(!want || !memcmp(record, expected, want));
        }
    for (unsigned rate = 44100; want && rate <= 48000; rate += 3900)
        assert(eqb_decode(expected, want, rate, &bank));
    if (out)
        memcpy(out, expected, want);
    return want;
}

int main(int argc, char **argv)
{
    static const char good[] = "Preamp: -6 dB\r\nFilter 1: ON PK Fc 1000 Hz Gain 3 dB Q 1.41\r\n";
    char text[APO_MAX_BYTES + 1];
    unsigned char record[EQB_MAX_BYTES];
    assert(check(good, sizeof good - 1, 0) == 52);

    /* Sizes around every sector edge, with a filter split across the edge. */
    for (unsigned sector = 1; sector <= 8; ++sector)
        for (int delta = -40; delta <= 0; ++delta) {
            unsigned at = sector * 512 + delta, size = at + sizeof good - 1;
            if (size > APO_MAX_BYTES)
                continue;
            memset(text, '#', at);
            text[at - 1] = '\n';
            memcpy(text + at, good, sizeof good - 1);
            assert(check(text, size, 0) == 52);
        }

    memset(text, '\n', sizeof text);
    memcpy(text, good, sizeof good - 1);
    assert(check(text, APO_MAX_BYTES, 0) == 52);
    struct eq_file file = place(text, APO_MAX_BYTES, 1, 0);
    struct eq_volume v = volume_for(1, 0);
    assert(load(&v, &file, record) && reads == 15);
    for (fail_on = 1; fail_on <= 15; ++fail_on) {
        reads = 0;
        assert(eq_parse_text(&v, &file, 10) == EQ_IO && reads == fail_on);
    }
    fail_on = 0;

    file.size = APO_MAX_BYTES + 1;
    assert(!load(&v, &file, record) && !reads);
    file.size = 0;
    assert(!load(&v, &file, record) && !reads);
    file.size = APO_MAX_BYTES;
    static const uint32_t broken[] = {0, 1, 40, 37, CLUSTERS + 2, 0x0ffffff7, 0x0fffffff, 0xffffffff};
    for (unsigned i = 0; i < sizeof broken / sizeof *broken; ++i)
        for (int exfat = 0; exfat < 2; ++exfat) {
            v = volume_for(1, exfat);
            link_cluster(37, broken[i]);
            assert(!load(&v, &file, record) && reads <= 4);
        }
    /* FAT32 ignores the reserved high nibble. exFAT does not have one. */
    link_cluster(37, 0xf0000000u | 34);
    v = volume_for(1, 0);
    assert(load(&v, &file, record) == 52);
    v = volume_for(1, 1);
    assert(!load(&v, &file, record));
    file = place(text, APO_MAX_BYTES, 1, 1);
    file.cluster = CLUSTERS;    /* runs off the volume after two clusters */
    v = volume_for(1, 1);
    assert(!load(&v, &file, record) && reads <= 2);

    static const char *const bad[] = {
        "", "\n\n", "# only a comment\n", "Preamp: -6\n", "Preamp: -25 dB\n", "Preamp: 13 dB\n",
        "Preamp: 0 dB\nPreamp: 0 dB\n", "Preamp: nan dB\n", "Preamp: 1e1 dB\n", "Gain: 1 dB\n",
        "Filter 1: ON PK Fc 19 Hz Gain 1 dB Q 1\n", "Filter 1: ON PK Fc 20001 Hz Gain 1 dB Q 1\n",
        "Filter 1: ON PK Fc 100 Hz Gain 12.1 dB Q 1\n", "Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 0.29\n",
        "Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 10.1\n", "Filter 1: ON PK Fc 100 Hz Gain 1 dB\n",
        "Filter 1: ON XX Fc 100 Hz Gain 1 dB Q 1\n", "Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1 junk\n",
        "Filter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\nFilter 1: ON PK Fc 100 Hz Gain 1 dB Q 1\n",
        "\xef\xbbPreamp: 0 dB\n", "\xff\xfeP", "Preamp: 0 dB\n\x01",
        "Filter 1: ON PK Fc 99999999999999999999 Hz Gain 1 dB Q 1\n",
    };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i)
        assert(!check(bad[i], strlen(bad[i]), 0) || !*bad[i]);

    /* Ten bands fit. An eleventh active band is refused, not dropped. */
    unsigned n = 0;
    for (unsigned i = 1; i <= 11; ++i) {
        if (i == 11)
            assert(check(text, n, 0) == EQB_MAX_BYTES);
        n += snprintf(text + n, 80, "Filter %u: ON PK Fc %u Hz Gain -2 dB Q 1\n", i, i * 100);
    }
    assert(!check(text, n, 0));

    static const char *const types[] = {"PK Fc 90 Hz Gain -3 dB Q 0.3", "LSC Fc 105 Hz Gain 12 dB Q 0.7",
        "HSC Fc 9000 Hz Gain -12 dB Q 0.7", "LS Fc 60 Hz Gain 4 dB", "HS Fc 6000 Hz Gain 4 dB",
        "LP Fc 20000 Hz", "LPQ Fc 9000 Hz Q 0.5", "HP Fc 20 Hz", "HPQ Fc 30 Hz Q 10",
        "BP Fc 500 Hz Q 2", "NO Fc 60 Hz Q 10", "AP Fc 700 Hz Q 1"};
    for (unsigned i = 0; i < sizeof types / sizeof *types; ++i)
        assert(check(text, snprintf(text, 256, "Preamp: -12 dB\nFilter 1: ON %s\n", types[i]), 0) == 52);

    /* Random edits must be accepted or refused exactly as the parser decides. */
    srand(1);
    unsigned accepted = 0;
    for (unsigned round = 0; round < 40000; ++round) {
        n = snprintf(text, 256, "Preamp: -%d.%d dB\nFilter 1: ON PK Fc %d Hz Gain %d dB Q 1.%d\n"
                    "Filter 2: ON LSC Fc 105 Hz Gain -4.2 dB Q 0.70\n",
                    rand() % 24, rand() % 100, 20 + rand() % 19980, rand() % 12, rand() % 1000);
        for (int edits = rand() % 3; edits--;)
            text[rand() % n] = rand();
        accepted += check(text, n, 0) != 0;
    }
    assert(accepted > 10000 && accepted < 39000);

    for (int i = 1; i < argc; ++i) {
        FILE *input = fopen(argv[i], "rb");
        assert(input);
        n = fread(text, 1, sizeof text, input);
        fclose(input);
        size_t size = check(text, n, record);
        const char *name = strrchr(argv[i], '/');
        printf("%-40s %s, %u bands\n", name ? name + 1 : argv[i], size ? "accepted" : "refused",
               size ? record[4] : 0);
    }
    puts("PASS streamed TXT loading: sector edges, chains, limits, malformed input, 40000 edits");
}

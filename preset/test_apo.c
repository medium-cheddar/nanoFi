#include "compile.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PARSE(text, capacity, out) apo_parse(text, sizeof(text) - 1, capacity, out)

int main(int argc, char **argv)
{
    const char all_types[] =
        "\xef\xbb\xbf# Equalizer APO preset\r\n"
        "Preamp: -5.125 dB\r\n"
        "Filter 1: ON PK Fc 1000.375 Hz Gain 2.125 dB Q 1.23456789\n"
        "Filter 2: ON LSC Fc 80 Hz Gain -2 dB\r"
        "Filter 3: ON HSC Fc 8000 Hz Gain -3 dB\n"
        "Filter 4: ON LPQ Fc 8000 Hz Q .707\n"
        "Filter 5: ON HP Fc 30 Hz\n"
        "Filter 6: ON BP Fc 440 Hz\n"
        "Filter 7: ON NO Fc 120 Hz\n"
        "Filter 8: ON AP Fc 400 Hz Q 2\n"
        "Filter 9: OFF PK Fc 30 Hz Gain 3 dB Q 2\n"
        "Filter 10: ON PK Fc 30 Hz Gain 0 dB Q 2 # unity";
    struct apo_preset preset;
    assert(PARSE(all_types, 10, &preset) == 0 && preset.count == 8);
    assert(preset.preamp == -5.125);
    assert(preset.bands[0].frequency == 1000.375);
    assert(fabs(preset.bands[0].q - 1.23456789) < 1e-14);
    for (unsigned i = 0; i < preset.count; ++i)
        assert(preset.bands[i].kind == i);

    for (size_t split = 0; split < sizeof all_types; ++split) {
        struct apo_parser stream = {0};
        assert(apo_feed(&stream, all_types, split, 10));
        assert(apo_feed(&stream, all_types + split, sizeof all_types - 1 - split, 10));
        assert(apo_finish(&stream, 10));
        for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
            struct preset_coefficients expected_bank, streamed_bank;
            assert(preset_compile(&preset, rate, &expected_bank));
            assert(preset_compile(&stream.preset, rate, &streamed_bank));
            assert(streamed_bank.count == expected_bank.count);
            assert(streamed_bank.preamp == expected_bank.preamp);
            assert(!memcmp(streamed_bank.bands, expected_bank.bands, sizeof streamed_bank.bands));
        }
    }

    struct apo_parser overlong = {0};
    char long_line[sizeof overlong.line + 1];
    memset(long_line, 'x', sizeof long_line);
    assert(!apo_feed(&overlong, long_line, sizeof long_line, 10));

    /* Golden output from tools/peq_profile.py at 48 kHz. */
    static const struct peq_band expected[] = {
        {271761442, -508480654, 241110187, 508480654, -244436173},
        {268206588, -532663389, 264482833, 532660019, -264257335},
        {214092532, -113087597, 47385931, 190348879, -70304289},
        {41618805, 83237611, 41618805, 166475222, -64514988},
        {267691098, -535382196, 267691098, 535380132, -266948804},
        {10499022, 0, -10499022, 515017455, -247437411},
        {265486761, -530908017, 265486761, 530908017, -262538066},
        {261501763, -529210959, 268435456, 529210959, -261501763},
    };
    struct preset_coefficients bank;
    assert(preset_compile(&preset, 48000, &bank));
    assert(bank.count == 8 && bank.preamp == 148795528);
    assert(memcmp(bank.bands, expected, sizeof expected) == 0);
    assert(!preset_compile(&preset, 96000, &bank));
    assert(bank.count == 8 && memcmp(bank.bands, expected, sizeof expected) == 0);

    const char *invalid[] = {
        "Include: other.txt", "Preamp: nan dB", "Preamp: 12.01 dB",
        "Preamp: 2 dB\nPreamp: 1 dB",
        "Filter 1: ON HP Fc 30 Hz\nFilter 1: ON HP Fc 31 Hz",
        "Filter: ON LP Fc 20001 Hz", "Filter: ON HP Fc 40Hz",
        "Filter: ONPK Fc 40 Hz Gain 2 dB Q 1", "Filter2: ON HP Fc 40 Hz",
        "Filter: ON PK Fc 40 Hz Q 1", "Filter: OFF HP Fc 40 Hz Gain 2 dB",
        "Filter: ON LPQ Fc 30 Hz", "Filter: ON AP Fc 30 Hz Q .29",
        "Filter: ON NO Fc 30 Hz Q 10.01", "Filter: ON AP Fc 90 Hz Q 1 dB",
        "# blank preset",
    };
    unsigned char original[sizeof preset];
    memcpy(original, &preset, sizeof preset);
    for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        assert(apo_parse(invalid[i], strlen(invalid[i]), 12, &preset) != 0);
        assert(memcmp(&preset, original, sizeof preset) == 0);
    }

    const char precise[] =
        "Preamp: -2.12345 dB\r\n"
        "Filter: ON PK Fc 1123.12345 Hz Gain -1.12345 dB Q 9.12345\r"
        "Filter: OFF PK Fc 8000 Hz Gain 2 dB Q 10";
    assert(PARSE(precise, 1, &preset) == 0 && preset.count == 1);
    assert(fabs(preset.preamp + 2.12345) < 1e-14);
    assert(fabs(preset.bands[0].frequency - 1123.12345) < 1e-11);
    assert(fabs(preset.bands[0].gain + 1.12345) < 1e-14);
    assert(fabs(preset.bands[0].q - 9.12345) < 1e-14);
    memcpy(&preset, original, sizeof preset);

    const char two_filters[] = "Filter: ON HP Fc 40 Hz\nFilter: ON LP Fc 15000 Hz";
    assert(PARSE(two_filters, 1, &preset) == 2);
    assert(memcmp(&preset, original, sizeof preset) == 0);
    assert(apo_parse(two_filters, APO_MAX_BYTES + 1, 12, &preset) == -1);
    assert(PARSE("Preamp: 0 dB", 0, &preset) == 0);
    assert(!preset.count && !preset.preamp);

    for (int i = 1; i < argc; ++i) {
        char text[APO_MAX_BYTES + 1];
        FILE *file = fopen(argv[i], "rb");
        assert(file);
        size_t length = fread(text, 1, sizeof text, file);
        assert(!ferror(file));
        fclose(file);
        int error = apo_parse(text, length, 10, &preset);
        if (error) {
            fprintf(stderr, "%s: preset parse error %d\n", argv[i], error);
            return 1;
        }
        struct apo_parser stream = {0};
        assert(apo_feed(&stream, text, length, 10));
        assert(apo_finish(&stream, 10));
        for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
            struct preset_coefficients streamed;
            assert(preset_compile(&preset, rate, &bank));
            assert(preset_compile(&stream.preset, rate, &streamed));
            assert(streamed.count == bank.count && streamed.preamp == bank.preamp);
            assert(!memcmp(streamed.bands, bank.bands, sizeof bank.bands));
        }
        printf("%s: %u active bands at 44.1 and 48 kHz\n", argv[i], bank.count);
    }
}

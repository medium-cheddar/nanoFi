#include "binary.h"
#include <stdint.h>

static uint32_t word(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8
        | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Fletcher checksum for accidental corruption of the versioned record. */
unsigned eqb_checksum(const unsigned char *data, size_t size)
{
    unsigned a = 0, b = 0;
    while (size--) {
        a = (a + *data++) % 255;
        b = (b + a) % 255;
    }
    return a | b << 8;
}

int eqb_decode(const unsigned char *data, size_t size, unsigned rate,
               struct preset_coefficients *out)
{
    if (!data || !out || size < 12 || (rate != 44100 && rate != 48000)
        || word(data) != 0x31425145u)
        return 0;
    unsigned count = data[4];
    if (count > EQB_MAX_BANDS || data[5] || size != 12 + 40 * count
        || eqb_checksum(data, size - 2) != (unsigned)(data[size - 2] | data[size - 1] << 8))
        return 0;
    uint32_t preamp = word(data + 6);
    if (!preamp || preamp > 1068660799u)
        return 0;

    const unsigned char *bank = data + 10 + (rate == 48000 ? 20 * count : 0);
    const int q28 = 1 << 28;
    for (unsigned i = 0; i < 2 * count; ++i) {
        const unsigned char *p = data + 10 + 20 * i;
        int32_t a1 = (int32_t)word(p + 12), a2 = (int32_t)word(p + 16);
        if (a2 <= -q28 || a2 >= q28 || a1 <= a2 - q28 || a1 >= q28 - a2)
            return 0;
    }
    *out = (struct preset_coefficients){.count = count, .preamp = (int)preamp};
    for (unsigned i = 0; i < count; ++i, bank += 20) {
        out->bands[i] = (struct peq_band){
            (int32_t)word(bank), (int32_t)word(bank + 4), (int32_t)word(bank + 8),
            (int32_t)word(bank + 12), (int32_t)word(bank + 16),
        };
    }
    return 1;
}

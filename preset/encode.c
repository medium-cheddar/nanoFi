/* Build the EQB1 record for both supported rates. */
#include "binary.h"
#include <stdint.h>

static unsigned char *put_word(unsigned char *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i, value >>= 8)
        *p++ = value;
    return p;
}

size_t eqb_encode(const struct apo_preset *preset, unsigned char *data,
                  struct preset_coefficients *bank)
{
    if (preset->count > EQB_MAX_BANDS)
        return 0;
    unsigned char *p = put_word(data, 0x31425145u);
    *p++ = preset->count;
    *p++ = 0;
    p += 4;
    for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
        if (!preset_compile(preset, rate, bank))
            return 0;
        put_word(data + 6, bank->preamp);
        for (unsigned i = 0; i < bank->count; ++i) {
            const struct peq_band *band = &bank->bands[i];
            p = put_word(p, band->b0);
            p = put_word(p, band->b1);
            p = put_word(p, band->b2);
            p = put_word(p, band->a1);
            p = put_word(p, band->a2);
        }
    }
    unsigned checksum = eqb_checksum(data, p - data);
    *p++ = checksum;
    *p++ = checksum >> 8;
    return p - data;
}

#include "binary.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    char text[APO_MAX_BYTES + 1];
    size_t length = fread(text, 1, sizeof text, file);
    assert(!ferror(file));
    fclose(file);
    struct apo_preset preset;
    assert(!apo_parse(text, length, EQB_MAX_BANDS, &preset));

    file = fopen(argv[2], "rb");
    assert(file);
    unsigned char packed[EQB_MAX_BYTES + 1];
    length = fread(packed, 1, sizeof packed, file);
    assert(!ferror(file));
    fclose(file);

    struct preset_coefficients expected, decoded;
    for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
        assert(preset_compile(&preset, rate, &expected));
        assert(eqb_decode(packed, length, rate, &decoded));
        assert(decoded.count == expected.count && decoded.preamp == expected.preamp);
        assert(!memcmp(decoded.bands, expected.bands, sizeof decoded.bands));
    }
    assert(!eqb_decode(packed, length, 96000, &decoded));
    assert(!eqb_decode(packed, length - 1, 48000, &decoded));
    for (size_t i = 0; i < length; ++i) {
        packed[i] ^= 1;
        assert(!eqb_decode(packed, length, 48000, &decoded));
        packed[i] ^= 1;
    }
    assert(decoded.count == expected.count && decoded.preamp == expected.preamp);
    assert(!memcmp(decoded.bands, expected.bands, sizeof decoded.bands));
}

#include "md_peak.h"
#include <assert.h>
#include <math.h>
#include <string.h>

static void encode(uint8_t *p, int sample, unsigned width)
{
    for (unsigned byte = 0; byte < width; ++byte)
        p[byte] = (uint32_t)sample >> (byte * 8);
}

int main(void)
{
    struct md_peak meter = {0};
    uint8_t pcm[6] = {0};
    assert(sizeof meter == 16);
    assert(md_peak_update(&meter, pcm, 1, 3, 50, 1));
    assert(!meter.bars[0] && !meter.bars[1] && meter.marker[0] == MD_PEAK_NO_MARKER);
    for (unsigned width = 2; width <= 3; ++width) {
        int rail = 1 << (width * 8 - 1);
        for (unsigned bin = 0; bin < MD_PEAK_SEGMENTS; ++bin) {
            int limit = (int)ceil(rail * pow(10, (-40 + 40.0 * bin / 27) / 20));
            encode(pcm, -limit, width);
            encode(pcm + width, limit - 1, width);
            assert(md_peak_update(&meter, pcm, 1, width, 50, 1));
            assert(meter.bars[0] == bin + 1 && meter.bars[1] == bin);
        }
    }
    assert(meter.held[0] == 0x800000);
    assert(md_peak_update(&meter, NULL, 0, 3, 25, 1));
    assert(!meter.bars[0] && meter.held[0] == 0x800000);
    assert(md_peak_update(&meter, NULL, 0, 3, 25, 1));
    assert(fabs(20 * log10(meter.held[0] / 8388608.0) + 1.2) < 0.001);
    assert(md_peak_update(&meter, NULL, 0, 3, 1700, 1));
    assert(meter.marker[0] == MD_PEAK_NO_MARKER && !meter.held[0]);

    struct md_peak before = meter;
    assert(!md_peak_update(&meter, pcm, MD_PEAK_MAX_FRAMES + 1, 3, 0, 1));
    assert(memcmp(&before, &meter, sizeof meter) == 0);
    assert(!md_peak_update(&meter, NULL, MD_PEAK_MAX_FRAMES, 3, 0, 0));
    assert(meter.marker[1] == MD_PEAK_NO_MARKER && !meter.held[1]);
}

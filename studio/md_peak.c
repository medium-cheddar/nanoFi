#include "md_peak.h"

/* Q23 magnitudes at evenly spaced thresholds from -40 through 0 dBFS. */
static const uint32_t threshold[MD_PEAK_SEGMENTS] = {
    83887, 99487, 117989, 139931, 165954, 196816, 233419,
    276827, 328309, 389365, 461776, 547653, 649500, 770288,
    913539, 1083431, 1284918, 1523875, 1807271, 2143371, 2541976,
    3014710, 3575358, 4240271, 5028839, 5964057, 7073199, 8388608,
};

static uint32_t magnitude(const uint8_t *p, unsigned width)
{
    uint32_t raw = p[0] | (uint32_t)p[1] << 8;
    if (width == 3)
        raw |= (uint32_t)p[2] << 16;
    else
        raw <<= 8;
    return raw < 0x800000 ? raw : 0x1000000 - raw;
}

static unsigned segments(uint32_t peak)
{
    unsigned low = 0, high = MD_PEAK_SEGMENTS;
    while (low < high) {
        unsigned mid = (low + high) / 2;
        if (peak >= threshold[mid])
            low = mid + 1;
        else
            high = mid;
    }
    return low;
}

int md_peak_update(struct md_peak *meter, const uint8_t *pcm, unsigned frames,
                   unsigned width, unsigned elapsed_ms, int visible)
{
    if (!visible) {
        *meter = (struct md_peak){.marker = {MD_PEAK_NO_MARKER, MD_PEAK_NO_MARKER}};
        return 0;
    }
    if ((width != 2 && width != 3) || frames > MD_PEAK_MAX_FRAMES || (!pcm && frames))
        return 0;

    uint32_t peak[2] = {0, 0};
    for (unsigned i = 0; i < frames; ++i, pcm += width * 2) {
        uint32_t left = magnitude(pcm, width);
        uint32_t right = magnitude(pcm + width, width);
        if (left > peak[0])
            peak[0] = left;
        if (right > peak[1])
            peak[1] = right;
    }
    /* Match the reference's 1.2 dB decay per 50 ms at either display rate. */
    unsigned decay = elapsed_ms >= 1700 ? 1700 : elapsed_ms + meter->decay_ms;
    meter->decay_ms = decay % 50;
    for (unsigned channel = 0; channel < 2; ++channel) {
        uint32_t held = meter->held[channel];
        for (unsigned time = 50; time <= decay && held >= threshold[0]; time += 50)
            held = (uint32_t)((uint64_t)held * 57079 >> 16);
        if (held < threshold[0])
            held = 0;
        if (held < peak[channel])
            held = peak[channel];
        meter->held[channel] = held;
        meter->bars[channel] = segments(peak[channel]);
        /* A half-segment gain gives the reference's nearest-bin marker. */
        unsigned mark = segments((uint32_t)((uint64_t)held * 71370 >> 16));
        meter->marker[channel] = mark ? mark - 1 : MD_PEAK_NO_MARKER;
    }
    return 1;
}

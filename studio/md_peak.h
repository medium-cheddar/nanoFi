#ifndef NANOFI_MD_PEAK_H
#define NANOFI_MD_PEAK_H

#include <stdint.h>

#define MD_PEAK_MAX_FRAMES 3200
#define MD_PEAK_SEGMENTS 28
#define MD_PEAK_NO_MARKER 255

struct md_peak {
    uint32_t held[2];
    uint16_t decay_ms;
    uint8_t bars[2];
    uint8_t marker[2];
};

/* Worker context only. The caller owns a stable interleaved PCM window for
 * the duration of the call. Width is 2 or 3 bytes per little-endian sample.
 * A hidden view clears the state without reading PCM. */
int md_peak_update(struct md_peak *meter, const uint8_t *pcm, unsigned frames,
                   unsigned width, unsigned elapsed_ms, int visible);

#endif

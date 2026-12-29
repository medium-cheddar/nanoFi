#include "fw.h"

#define FRAME ((volatile u8 *)0x03007790)
#define PEAKS ((volatile u16 *)0x0300b7c4)
#define CLOCK (*(volatile u32 *)0x0300c170)
#define SCREEN_OFF (*(volatile u8 *)0x0300c800)
#define PLAY_STATE (*(volatile u16 *)0x0300c03a)
#define FLUSH FW(0x030653f8, void, u32, u32, u32, u32)

/* This view's former sample slots and redraw timestamp. */
#define HOLD ((volatile u32 *)0x03004194)
#define LAST (*(volatile u32 *)0x0300419c)

static const u16 thresholds[] = {
    328, 389, 461, 547, 649, 769, 912, 1082, 1283,
    1521, 1804, 2140, 2538, 3009, 3569, 4233, 5020, 5953,
    7060, 8373, 9930, 11777, 13967, 16564, 19644, 23298, 27630,
    32767,
};

struct mark { u16 offset; u8 bits; };
static const struct mark axis[] = {
    {30, 4}, {35, 4}, {40, 4}, {50, 7}, {55, 4}, {60, 95}, {70, 31},
    {75, 17}, {80, 31}, {300, 4}, {305, 4}, {310, 4}, {320, 25}, {325, 21}, {330, 82},
    {340, 31}, {345, 17}, {350, 31}, {410, 4}, {415, 4}, {420, 4}, {430, 18}, {435, 31},
    {440, 80}, {450, 25}, {455, 21}, {460, 18}, {500, 4}, {505, 4}, {510, 4}, {520, 94},
    {525, 21}, {530, 29}, {590, 31}, {595, 17}, {600, 95},
};

/* Original numeric scale, with narrower geometric channel initials. */
static const u8 initials[2][5] = {
    {127, 64, 64, 64, 64},
    {127, 9, 25, 41, 70},
};

static unsigned segments(unsigned peak)
{
    unsigned count = 0;
    while (count < 28 && peak >= thresholds[count])
        ++count;
    return count;
}

__attribute__((section(".text.entry")))
void md_render(void)
{
    if (SCREEN_OFF)
        return;
    u32 now = CLOCK;
    u32 elapsed = now - LAST;
    if (elapsed < 5)
        return;
    LAST = now;
    for (unsigned x = 0; x < 128; ++x)
        for (unsigned page = 0; page < 4; ++page)
            FRAME[x * 5 + page] = 0;
    for (unsigned i = 0; i < sizeof axis / sizeof *axis; ++i)
        FRAME[axis[i].offset] = axis[i].bits;

    for (unsigned channel = 0; channel < 2; ++channel) {
        unsigned peak = 0;
        if (PLAY_STATE == 0)
            for (unsigned i = 0; i < 6; ++i) {
                unsigned value = PEAKS[channel * 6 + i];
                if (value > peak)
                    peak = value;
            }
        unsigned count = segments(peak);
        u32 saved = HOLD[channel];
        unsigned marker = saved & 31;
        u16 deadline = saved >> 16;
        if (count >= marker || elapsed > 170 || PLAY_STATE) {
            marker = count;
            deadline = now + 75;
        } else if ((short)(now - deadline) >= 0) {
            --marker;
            deadline += 5;
        }
        HOLD[channel] = ((u32)deadline << 16) | marker;

        unsigned page = channel * 2 + 1;
        for (unsigned k = 0; k < 5; ++k)
            FRAME[(k + 1) * 5 + page] = initials[channel][k];
        for (unsigned j = 0; j < 28; ++j) {
            unsigned x = 8 + 4 * j + j / 4;
            u8 segment = j < count || j + 1 == marker ? 255 : 128;
            for (unsigned column = 0; column < 3; ++column)
                FRAME[(x + column) * 5 + page] = segment;
        }
    }
    FLUSH(0, 0, 128, 31);
}

#if MD_CONTROLS || MD_VISUALIZERS
#define VIEW (*(volatile u8 *)0x0300e6cb)
#define NEXT_DOUBLE 0x60000004u

__attribute__((section(".text.control")))
u32 md_next_key(void)
{
    u32 event = FW(0x03063322, u32)();
    if (event != NEXT_DOUBLE || SCREEN_OFF)
        return event;
#if MD_VISUALIZERS
    /* Follow the native Normal, Lyrics and Level order before adding two views. */
    static const u8 next_view[] = {1, 5, 3, 4, 0, 2};
    unsigned view = VIEW;
    VIEW = view < sizeof next_view ? next_view[view] : 0;
#else
    /* Keep MD on the first double Next, then enter the native Lyrics view. */
    VIEW = VIEW == 0 ? 2 : VIEW == 2 ? 1 : 0;
#endif
    FW(0x0306b9a0, void, u32)(0x2f);
    return 0;
}
#endif

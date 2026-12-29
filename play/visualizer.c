/* Core A only: copy post-EQ I2S slots before DMA, analyse the copy in the UI. */
#include "gl.h"

#if NANOFI_VISUALIZERS
#include "../branding/oled/nanofi_needle_vu_r7.h"
#include "visualizer_faces.h"
#define VIEW (*(volatile u8 *)0x0300e6cb)
#define WINDOW (*(volatile u8 *)0x03004a84)
#define SCREEN_OFF (*(volatile u8 *)0x0300c800)
#define FRAME ((volatile u8 *)0x03007790)
#define FLUSH FW(0x030653f8, void, u32, u32, u32, u32)

enum { NEEDLE = 3, SPECTRUM = 4, INFO = 5, READING = 6, POINTS = 128, BANDS = 12 };

struct complex_sample { short real, imag; };
static struct complex_sample pcm[POINTS];
static volatile u8 ready, unhandled;
static u8 shown;
static u32 last_draw;
static struct {
    u16 peak_deadline[BANDS];
    u16 bar_clock;
    u8 bars[BANDS], peaks[BANDS];
    u8 lit;
} spectrum_motion;
static u8 needle_target[2];
static u16 needle_angle[2];

static unsigned visible(void)
{
    unsigned view = VIEW;
    return WINDOW == 3 && !SCREEN_OFF && (view >= NEEDLE && view <= INFO) ? view : 0;
}

/* Samples to skip per analysed frame, or 0 when the PCM layout is not handled. */
static unsigned viz_step(void)
{
    u32 rate = CINFO[4];
    if (CINFO[5] != 2 || (CINFO[3] != 16 && CINFO[3] != 24))
        return 0;
    for (unsigned step = 1; step <= 4; step *= 2, rate >>= 1)
        if (rate == 44100 || rate == 48000)
            return step;
    return 0;
}

void gl_viz_reset(void)
{
    ready = 0;
    unhandled = 0;
    shown = 0;
    needle_target[0] = needle_target[1] = 0;
    needle_angle[0] = needle_angle[1] = 0;
    __builtin_memset(&spectrum_motion, 0, sizeof spectrum_motion);
}

void gl_viz_idle(void)
{
    if (ready || shown) {
        unsigned view = visible();
        if (ready != READING && ((ready && (ready != view || PLAY_STATE)) ||
                                 (shown && (shown & 7) != view)))
            gl_viz_reset();
    }
}

void gl_viz_capture(const int *slots, unsigned words)
{
    unsigned view = visible();
    if (view == INFO || !view || PLAY_STATE || DEC_STATE) {
        if (ready != READING)
            ready = 0;
        return;
    }
    unsigned step = viz_step();
    /* PCM is flowing in a layout the meters cannot read: leave for Normal. */
    if (!step)
        unhandled = 1;
    if (ready != 0 || !step || words < 2 * POINTS * step)
        return;
    if ((u32)slots != 0x0302309c && (u32)slots != 0x0302c09c)
        return;
    /* Native 2x and 4x rates keep the 44.1/48 kHz analysis span by decimation. */
    for (unsigned i = 0; i < POINTS; ++i, slots += 2 * step) {
        pcm[i].real = slots[0] >> 16;
        pcm[i].imag = slots[1] >> 16;
    }
    __asm volatile("dmb" ::: "memory");
    ready = view;
}

/* Q15 quarter sine. Preserve real and imaginary lanes for a two-real FFT. */
static const u16 sine[] = {
    0, 1608, 3212, 4808, 6393, 7962, 9512, 11039, 12540, 14010, 15447,
    16846, 18205, 19520, 20788, 22006, 23170, 24279, 25330, 26320,
    27246, 28106, 28899, 29622, 30274, 30853, 31357, 31786, 32138,
    32413, 32610, 32729, 32767,
};

static int sin128(unsigned k)
{
    unsigned quadrant = k >> 5;
    unsigned index = k & 31;
    int value = sine[quadrant & 1 ? 32 - index : index];
    return quadrant & 2 ? -value : value;
}

static void fft(void)
{
    int mean_left = 0, mean_right = 0;
    for (unsigned i = 0; i < POINTS; ++i) {
        mean_left += pcm[i].real;
        mean_right += pcm[i].imag;
    }
    mean_left >>= 7;
    mean_right >>= 7;
    /* Remove DC, then window at native rate with complex-lane headroom. */
    for (unsigned i = 0; i < POINTS; ++i) {
        unsigned weight = i < POINTS / 2 ? i : POINTS - 1 - i;
        pcm[i].real = ((pcm[i].real - mean_left) * (int)weight) >> 8;
        pcm[i].imag = ((pcm[i].imag - mean_right) * (int)weight) >> 8;
    }
    for (unsigned i = 1, reversed = 0; i < POINTS; ++i) {
        unsigned bit = POINTS / 2;
        while (reversed & bit) {
            reversed ^= bit;
            bit >>= 1;
        }
        reversed ^= bit;
        if (i < reversed) {
            struct complex_sample sample = pcm[i];
            pcm[i] = pcm[reversed];
            pcm[reversed] = sample;
        }
    }
    for (unsigned half = 1, step = POINTS / 2; half < POINTS; half *= 2, step /= 2)
        for (unsigned j = 0; j < half; ++j) {
            int im = -sin128(j * step), re = sin128(j * step + 32);
            for (unsigned i = j; i < POINTS; i += 2 * half) {
                struct complex_sample a = pcm[i], b = pcm[i + half];
                int real = (re * b.real - im * b.imag) >> 15;
                int imag = (re * b.imag + im * b.real) >> 15;
                pcm[i] = (struct complex_sample){(a.real + real) >> 1, (a.imag + imag) >> 1};
                pcm[i + half] = (struct complex_sample){(a.real - real) >> 1, (a.imag - imag) >> 1};
            }
        }
}

/* Two steps per factor-of-two in power, with one interpolated bit. */
static unsigned scale(u32 power, unsigned floor, unsigned max)
{
    if (!power)
        return 0;
    unsigned lead = 31 - __builtin_clz(power);
    unsigned level = lead * 2 + ((power >> (lead ? lead - 1 : 0)) & 1);
    if (level <= floor)
        return 0;
    return level - floor > max ? max : level - floor;
}

static void pixel(unsigned x, unsigned y)
{
    FRAME[x * 5 + y / 8] |= 1u << (y & 7);
}

static unsigned meter_position(u32 power)
{
    unsigned lo = 0, hi = sizeof meter_powers / sizeof *meter_powers - 1;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (power < meter_powers[mid + 1])
            hi = mid;
        else
            lo = mid + 1;
    }
    return lo;
}

static void needle(unsigned channel)
{
    unsigned index = (needle_angle[channel] + 8) >> 4;
    const int8_t *line = nanofi_vu_needle[channel][index];
    int x = line[0], y = line[1], tx = line[2], ty = line[3];
    int center = nanofi_vu_pivots[channel][0];
    int dx = tx >= x ? tx - x : x - tx, sx = tx >= x ? 1 : -1;
    int dy = ty - y, error = dx + dy;
    for (;;) {
        /* Keep the R7 channel-letter box on top of the moving needle. */
        if (x < center - 3 || x > center + 3 || y < 17 || y > 25)
            pixel(x, y);
        if (x == tx && y == ty)
            break;
        int next = 2 * error;
        if (next >= dy) {
            error += dy;
            x += sx;
        }
        if (next <= dx) {
            error += dx;
            --y;
        }
    }
}

static unsigned energy(struct complex_sample p)
{
    return (u32)(p.real * p.real) + (u32)(p.imag * p.imag);
}

static void spectrum(unsigned valid, u16 now)
{
    static const u8 edge[] = {1, 2, 3, 4, 5, 7, 9, 12, 16, 22, 31, 44, 65};
    unsigned fade = (u16)(now - spectrum_motion.bar_clock) / 5;
    spectrum_motion.bar_clock += fade * 5;
    if (valid)
        fft();
    unsigned x = 0, lit = 0;
    for (unsigned band = 0; band < BANDS; ++band) {
        unsigned bar = spectrum_motion.bars[band], peak = spectrum_motion.peaks[band];
        u32 strongest = 0;
        if (valid)
            for (unsigned k = edge[band]; k < edge[band + 1]; ++k) {
                u32 power = energy(pcm[k]) + energy(pcm[POINTS - k]);
                if (power > strongest)
                    strongest = power;
            }
        unsigned input = (scale(strongest, 15, 30) + 2) / 3;
        bar = fade < bar ? bar - fade : 0;
        if (input > bar)
            bar = input;
        spectrum_motion.bars[band] = bar;
        if (input > peak) {
            peak = input;
            spectrum_motion.peak_deadline[band] = now + 50;
        } else if (peak && (short)(now - spectrum_motion.peak_deadline[band]) >= 0) {
            unsigned fall = (u16)(now - spectrum_motion.peak_deadline[band]) / 8 + 1;
            peak = fall < peak ? peak - fall : 0;
            spectrum_motion.peak_deadline[band] += 8 * fall;
        }
        if (peak < bar)
            peak = bar;
        spectrum_motion.peaks[band] = peak;
        lit |= peak;

        u32 column = 0;
        for (unsigned segment = 0; segment < bar; ++segment)
            column |= 3u << (30 - 3 * segment);
        /* Paused: the peak markers rest on the lowest step, so a redraw
         * after sleep is never an empty screen. */
        unsigned mark = peak ? peak : PLAY_STATE != 0;
        if (mark)
            column |= 1u << (28 - 3 * (mark - 1));
        unsigned width = band < 8 ? 11 : 10;
        for (unsigned end = x + width; x + 1 < end; ++x)
            for (unsigned page = 0; page < 4; ++page)
                FRAME[x * 5 + page] = column >> (8 * page);
        ++x;
    }
    spectrum_motion.lit = lit != 0;
}

/* Decode only on Track Info rendering. No permanent bitmap scratch. */
static __attribute__((optimize("Oz","no-tree-loop-distribute-patterns"))) void info_badge(unsigned kind)
{
    static const u8 stream[] = {
#include "info_badges.inc"
    };
    u8 pixels[624];
    const u8 *src = stream;
    for (unsigned i = 0; i < sizeof pixels;) {
        unsigned tag = *src++;
        if (tag < 128) {
            for (unsigned n = tag + 1; n; --n)
                pixels[i++] = *src++;
        } else {
            unsigned delta = *src++ + 1;
            for (unsigned n = tag - 125; n; --n, ++i)
                pixels[i] = pixels[i - delta];
        }
    }
    const u8 *badge = pixels + kind * 208;
    for (unsigned page = 0; page < 4; ++page)
        for (unsigned x = 0; x < 52; ++x)
            FRAME[x * 5 + page] = *badge++;
}

/* Native 5x7 metadata glyphs. Columns use bit 0 for the top pixel. */
static __attribute__((optimize("Oz"))) const u8 *info_shape(char ch)
{
    static const char characters[] = "0123456789ABCFHILTVW.kz";
    static const u8 glyphs[][5] = {
        {62,65,65,65,62}, {0,66,127,64,0}, {98,81,73,73,70},
        {34,65,73,73,54}, {24,20,18,127,16}, {39,69,69,69,57},
        {62,73,73,73,50}, {1,1,113,9,7}, {54,73,73,73,54},
        {38,73,73,73,62}, {126,9,9,9,126}, {127,73,73,73,54},
        {62,65,65,65,34}, {127,9,9,9,1}, {127,8,8,8,127},
        {65,65,127,65,65}, {127,64,64,64,64},
        {1,1,127,1,1}, {31,32,64,32,31}, {63,64,56,64,63},
        {0,0,64,0,0}, {127,16,40,68,0}, {68,100,84,76,68},
    };
    for (unsigned i = 0; characters[i]; ++i)
        if (characters[i] == ch)
            return glyphs[i];
    return 0;
}

static __attribute__((optimize("Oz"))) void info_metadata(const char *text, unsigned x, unsigned y)
{
    for (; *text; ++text, x += 6) {
        const u8 *shape = info_shape(*text);
        if (!shape) continue;
        for (unsigned c = 0; c < 5; ++c) {
            unsigned column = shape[c] << (y & 7);
            FRAME[(x + c) * 5 + y / 8] |= column;
            FRAME[(x + c) * 5 + y / 8 + 1] |= column >> 8;
        }
    }
}

static __attribute__((optimize("Oz"))) void info_rate(const char *text)
{
    for (unsigned x = 57; *text; ++text, x += 11) {
        const u8 *shape = info_shape(*text);
        for (unsigned c = 0; c < 5; ++c) {
            unsigned v = shape[c];
            v = (v | v << 4) & 0x0f0f;
            v = (v | v << 2) & 0x3333;
            v = (v | v << 1) & 0x5555;
            v |= v << 1;
            for (unsigned dx = 0; dx < 2; ++dx) {
                FRAME[(x + 2*c + dx) * 5 + 2] = v;
                FRAME[(x + 2*c + dx) * 5 + 3] = v >> 8;
            }
        }
    }
}

static void info_render(void)
{
    unsigned codec = CODEC_TYPE, bits = CINFO[3], rate = CINFO[4];
    if ((codec != 3 && codec != 6) || (bits != 16 && bits != 24)
        || !rate || rate > 192000)
        return;
    unsigned kind = bits == 16 && rate == 44100 ? 0 : bits == 24 && rate >= 88200 ? 1 : 2;
    info_badge(2 - kind);
    /* Source format on the first row, sample rate on the second. */
    char line[] = "FLAC 16 BIT";
    if (codec == 3) {
        line[0] = ' '; line[1] = 'W'; line[2] = 'A'; line[3] = 'V';
    }
    if (bits == 24) {
        line[5] = '2'; line[6] = '4';
    }
    info_metadata(line + (codec == 3), 57, 4);
    unsigned tenths = rate / 100;
    if (rate % 100)
        return;
    char khz[] = "000.0";
    khz[0] = tenths >= 1000 ? '0' + tenths / 1000 : ' ';
    khz[1] = '0' + tenths / 100 % 10;
    khz[2] = '0' + tenths / 10 % 10;
    khz[4] = '0' + tenths % 10;
    if (tenths < 1000)
        info_rate(khz + 1);
    else
        info_metadata(khz, 57, 21);
    info_metadata("kHz", 108, 22);
}

void gl_viz_render(void)
{
    unsigned view = visible();
    u32 now = TICKS;
    if (!view || now - last_draw < (5u))
        return;
    if (unhandled) {
        unhandled = 0;
        if (view != INFO && !viz_step()) {
            VIEW = 0;
            fw_msg_post(0x2f);
            return;
        }
    }
    unsigned playing = !PLAY_STATE;
    unsigned valid = ready == view && playing;
    unsigned presentation = view | (playing ? 0 : 8);
    if (shown != presentation && view == NEEDLE) {
        needle_target[0] = needle_target[1] = 0;
        needle_angle[0] = needle_angle[1] = 0;
    }
    if (shown != presentation && view == SPECTRUM) {
        __builtin_memset(&spectrum_motion, 0, sizeof spectrum_motion);
        spectrum_motion.bar_clock = now;
    } else if (!valid && !(playing && (view == NEEDLE || spectrum_motion.lit))
               && shown == presentation) {
        return;
    }
    shown = presentation;
    last_draw = now;
    if (valid)
        ready = READING;
    __asm volatile("dmb" ::: "memory");
    for (unsigned x = 0; x < 128; ++x)
        for (unsigned page = 0; page < 4; ++page)
            FRAME[x * 5 + page] = view == NEEDLE ? dial_face[x * 4 + page] : 0;
    if (view == NEEDLE) {
        if (valid) {
            u32 left = 0, right = 0;
            for (unsigned i = 0; i < POINTS; ++i) {
                int l = pcm[i].real >> 3, r = pcm[i].imag >> 3;
                left += l * l;
                right += r * r;
            }
            needle_target[0] = meter_position(left);
            needle_target[1] = meter_position(right);
        }
        for (unsigned ch = 0; ch < 2; ++ch) {
            int error = (int)needle_target[ch] * 16 - needle_angle[ch];
            needle_angle[ch] += error / 4 ? error / 4 : error;
            needle(ch);
        }
    } else if (view == INFO) {
        info_render();
    } else {
        spectrum(valid, now);
    }
    /* Once ready is released, the audio IRQ may replace the sample window. */
    __asm volatile("dmb" ::: "memory");
    if (valid)
        ready = 0;
    FLUSH(0, 0, 128, 31);
}
#endif

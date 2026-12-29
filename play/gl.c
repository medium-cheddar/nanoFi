/*
 * Resident playback module (firmware module 35): gapless playback.
 *
 * Alive whenever the music service (mod33) is loaded; see play/link.ld and
 * docs/GAPLESS_PLAN.md. Hooks: play/hooks.txt, shims: play/start.S.
 *
 * Contexts: gl_ev1/gl_ev2 run in the codec / file mailbox IRQs, gl_getpcm in
 * the decode handler (PendSV, lowest priority) or in thread code (AudioStart,
 * resume, seek), gl_service_pre/gl_cmd/probes in thread context.
 */
#include "fw.h"
#include "gl.h"

#if NANOPEQ_MODE == 2
#include "peq.h"
static struct peq_state peq_channels[2];
#elif NANOPEQ_MODE == 3 || NANOPEQ_MODE == 4
#include "peq_bank.h"
#include "peq_profile.h"
#if NANOFI_PRESET_OVERLAY
#include "eq-overlay.h"
#endif
#if PEQ_ACTIVE
static struct {
    int input[2];
    struct peq_bank_state states[PEQ_ACTIVE];
} peq_stereo[2];
#endif
#if NANOPEQ_MODE == 4
#if !PEQ_ACTIVE
#error Runtime PEQ needs a nonempty capacity profile
#endif
#if NANOFI_PEQ_PREVIEW
u8 gl_peq_preview_active;
#if NANOFI_PRESET_OVERLAY
static u8 preset_pending;
#if NANOFI_PEQ_TRACE
volatile struct peq_trace peq_trace;
#endif
#endif
#endif
static u32 peq_count = PEQ_ACTIVE;
static u32 peq_rate = PEQ_RATE;
static int peq_preamp = PEQ_PREAMP;
void *memset(void *, int, unsigned);
void *memcpy(void *, const void *, unsigned);

static void peq_reset(void)
{
    memset(peq_stereo, 0, sizeof peq_stereo);
}

/* Runtime bank handoff. Call only with playback stopped and no PCM callback
 * in flight. Rows are compact and already quantized by the profile compiler. */
int gl_peq_configure(const struct peq_band *bands, u32 count, int preamp, u32 rate)
{
    if ((rate != 44100 && rate != 48000) || count > PEQ_ACTIVE || preamp < 0 || preamp > (1 << 30) || (count && !bands))
        return 0;
    for (u32 i = 0; i < count; ++i) {
        int a1 = bands[i].a1, a2 = bands[i].a2;
        if (a2 <= -(1 << 28) || a2 >= (1 << 28))
            return 0;
        int limit = (1 << 28) - a2;
        if (a1 <= -limit || a1 >= limit)
            return 0;
    }
    if (count)
        memcpy(peq_bands, bands, count * sizeof *bands);
    peq_count = count;
    peq_preamp = preamp;
    peq_rate = rate;
    peq_reset();
    return 1;
}
#endif

/* The runtime preset build runs each band over a block of one channel, so the
 * coefficients and histories stay in registers. Same arithmetic as the
 * per-sample path below; tools/test_peq_block.py compares the two. */
#define PEQ_BLOCK (NANOPEQ_MODE == 4 && NANOFI_PRESET_OVERLAY)
#if PEQ_BLOCK
#define PEQ_BLOCK_FRAMES 32
/* Not reentrant, like peq_stereo: gl_getpcm is the only caller. */
static int peq_block[PEQ_BLOCK_FRAMES];
void peq_block_run(const struct peq_band *band, int hist[5], int *buf, u32 count);

static inline int peq_load(const u8 *pcm, u32 i, u32 bits)
{
    if (bits == 24) {
        const u8 *sample = pcm + i * 3;
        return ((sample[0] | (sample[1] << 8)) + (signed char)sample[2] * 65536)
             * (1 << (PEQ_SIGNAL_SHIFT - 8));
    }
    return (int)((const short *)pcm)[i] * (1 << PEQ_SIGNAL_SHIFT);
}

static inline void peq_store(u8 *pcm, u32 i, u32 bits, int x)
{
    if (bits == 24) {
        const int shift = PEQ_SIGNAL_SHIFT - 8;
        int y = (x + (1 << (shift - 1))) >> shift;
        if (y > 8388607)
            y = 8388607;
        if (y < -8388608)
            y = -8388608;
        u8 *sample = pcm + i * 3;
        sample[0] = y;
        sample[1] = y >> 8;
        sample[2] = y >> 16;
    } else {
        ((short *)pcm)[i] = peq_bank_output(x);
    }
}
#endif

#if PEQ_ACTIVE || PEQ_PREAMP != (1 << 28)
__attribute__((noinline))
#if NANOFI_PRESET_OVERLAY
void gl_peq_bank(void *pcm, u32 count, u32 bits)
#else
void gl_peq_bank(void *pcm, u32 count)
#endif
{
#if !NANOFI_PRESET_OVERLAY
    const u32 bits = PEQ_BITS;
#endif
#if NANOPEQ_MODE == 4
    const u32 active = peq_count;
    const int preamp = peq_preamp;
    if (!active && preamp == (1 << 28))
        return;
#else
    const u32 active = PEQ_ACTIVE;
    const int preamp = PEQ_PREAMP;
#endif
#if PEQ_BLOCK
    for (u32 base = 0; base < count; base += 2 * PEQ_BLOCK_FRAMES) {
        for (u32 ch = 0; ch < 2; ++ch) {
            u32 n = 0;
            for (u32 i = base + ch; i < count && n < PEQ_BLOCK_FRAMES; i += 2) {
                int x = peq_load(pcm, i, bits);
                if (preamp != (1 << 28))
                    x = (int)(((long long)preamp * x + (1 << 27)) >> 28);
                peq_block[n++] = x;
            }
            if (!n)
                continue;
            int *input = peq_stereo[ch].input;
            int hist[5], x1 = input[0], x2 = input[1];
            input[1] = n > 1 ? peq_block[n - 2] : x1;
            input[0] = peq_block[n - 1];
            for (u32 band = 0; band < active; ++band) {
                struct peq_bank_state *state = &peq_stereo[ch].states[band];
                hist[0] = x1;
                hist[1] = x2;
                hist[2] = x1 = state->y1;
                hist[3] = x2 = state->y2;
                hist[4] = state->residue;
                peq_block_run(&peq_bands[band], hist, peq_block, n);
                state->y1 = hist[2];
                state->y2 = hist[3];
                state->residue = hist[4];
            }
            n = 0;
            for (u32 i = base + ch; i < count && n < PEQ_BLOCK_FRAMES; i += 2)
                peq_store(pcm, i, bits, peq_block[n++]);
        }
    }
#else
    short *samples = pcm;
    for (u32 i = 0; i < count; ++i) {
#if PEQ_ACTIVE
        u32 ch = i & 1;
#endif
        u8 *sample = pcm;
        int x;
        if (bits == 24) {
            sample += i * 3;
            x = (sample[0] | (sample[1] << 8)) + (signed char)sample[2] * 65536;
            x *= 1 << (PEQ_SIGNAL_SHIFT - 8);
        } else {
            x = (int)samples[i] * (1 << PEQ_SIGNAL_SHIFT);
        }
        if (preamp != (1 << 28))
            x = (int)(((long long)preamp * x + (1 << 27)) >> 28);
#if PEQ_ACTIVE
        x = peq_bank_chain(peq_bands, peq_stereo[ch].states, active, peq_stereo[ch].input, x);
#else
        (void)active;
#endif
        if (bits == 24) {
            const int shift = PEQ_SIGNAL_SHIFT - 8;
            int y = (x + (1 << (shift - 1))) >> shift;
            if (y > 8388607)
                y = 8388607;
            if (y < -8388608)
                y = -8388608;
            u32 raw = (u32)y;
            sample[0] = raw;
            sample[1] = raw >> 8;
            sample[2] = raw >> 16;
        } else {
            samples[i] = peq_bank_output(x);
        }
    }
#endif
}
#endif
#endif
#ifndef PEQ_RATE
#define PEQ_RATE 44100
#define PEQ_BITS 16
#define PEQ_FLAC 0
#endif

u32 gl_magic;
u32 gl_flush_req;
#if NANOFI_VISUALIZERS && !GL_LOG_FILE
const u32 gl_log_file = 0;
#else
u32 gl_log_file = GL_LOG_FILE;
#endif

void gl_log_reset_if_bad(void);
void gl_canary_fill(void);
u32 gl_canary_check(u32 *first);
u32 gl_log_dirty(void);

/* chain.c / arm.c */
int gl_chain_ev1(u32 cmd, u32 data);
void gl_chain_ev2(u32 cmd, u32 data);
int gl_chain_eof(void);
int gl_stash_pending(void);
int gl_stash_take(u32 *ptr, u32 *len);
int gl_chain_getpcm(u32 *ptr, u32 *len);
void gl_chain_service(void);
void gl_chain_cmd(u32 cmd);
void gl_chain_track_start(void);
int gl_chain_busy(void);

/* ---- per-track statistics ------------------------------------------------------ */
static u32 chunks, starves, unders, d_n, d_sum, d_min, d_max;
static u32 t_req;               /* time the glue asked B for a frame (FLAC only) */
static u32 window;              /* log every pcm / mb1 event while nonzero */

static void stats_reset(void)
{
    chunks = starves = unders = d_n = d_sum = d_max = 0;
    d_min = ~0u;
    t_req = 0;
}

/* service pass period */
u32 gl_svc_n, gl_svc_min = ~0u, gl_svc_max, gl_svc_sum;
static u32 svc_last, pause_since, paused, f3_seen;

/* music service init (patches/gapless_10_mod33_init.S), before stock MusicInit */
__attribute__((section(".text.entry"))) void gl_init(void)
{
    gl_magic = GL_MAGIC;
    gl_log_reset_if_bad();
    u32 first, bad = gl_canary_check(&first);
    gl_canary_fill();
    stats_reset();
    /* a = 1: no earlier fill to compare against (first service start since boot / refresh) */
    gl_log(EV_INIT, bad == ~0u, bad > 0xffff ? 0xffff : bad, first);
}

static int near_end(void)
{
    u32 total = CINFO[1], cur = CINFO[0];
    return total && cur + 1500 >= total;
}

/* Named-PEQ visualization builds never arm gapless. Leave its dormant
 * machinery out of the link so its verified module reservation can be reused. */
#define BUILD_CHAIN (!NANOFI_VISUALIZERS)

/* ---- codec mailbox (B -> A channel 1), before the stock case; 1 = swallow ---- */
int gl_ev1(u32 cmd, u32 data)
{
    u32 now = gl_now_us();
    if (cmd == 5) {
        if (t_req) {
            u32 d = now - t_req;
            d_n++;
            d_sum += d;
            if (d < d_min) d_min = d;
            if (d > d_max) d_max = d;
            t_req = 0;
        }
        if (window || near_end())
            gl_log(EV_MB1, 0, cmd, data);
        return 0;
    }
    gl_log(EV_MB1, 0, cmd, data);
    if (BUILD_CHAIN && gl_chain_ev1(cmd, data))
        return 1;
    if (cmd == 6) {
        if (CODEC_TYPE == 6) {
            u32 idx = B_OUTIDX, frames = B_FRAMES;
            gl_log(EV_EOF, idx, frames, B_INFO[10]);
            gl_log(EV_EOF2, B_CTX[0x54 / 4] != 0, B_INFO[11], B_INFO[6]);
            /* Only the opt-in log needs to inspect the final PCM block. */
            if (gl_log_file) {
                u32 ptr = idx < 2 ? B_OUTTAB[idx] + B_OUTOFF : 0;
                u32 bytes = frames * CINFO[3] / 4, sum = 0, nz = 0;
                if (frames && frames <= 0x2000 && ptr >= B_OUT_LO && ptr + bytes <= B_OUT_HI)
                    for (const volatile u8 *p = (const u8 *)ptr; p < (const u8 *)ptr + bytes; p++) {
                        u8 sample = *p;
                        sum += sample;
                        nz |= sample;
                    }
                gl_log(EV_EOF3, nz != 0, FLAC_SLICE[2] - FLAC_SLICE[1], sum);
            }
            extern u32 gl_cur_total;
            gl_log(EV_EOF3, 2, B_INFO[10] - frames, gl_cur_total);   /* block start, STREAMINFO total */
        }
        u32 davg = d_n ? d_sum / d_n : 0;
        gl_log(EV_STAT, unders > 255 ? 255 : unders, starves > 0xffff ? 0xffff : starves,
               (d_max / 100) << 16 | (davg / 100 & 0xffff));
        gl_log(EV_STAT, 1, chunks > 0xffff ? 0xffff : chunks, (d_min == ~0u ? 0 : d_min / 100) << 16 | CINFO[4] / 10);
        window = 12;
        if (BUILD_CHAIN && gl_chain_eof())
            return 1;                   /* chain started: stock must not see the EOF */
    }
    return 0;
}

/* ---- file mailbox (B -> A channel 2): log everything but the read traffic ----- */
void gl_ev2(u32 cmd, u32 data)
{
    if (BUILD_CHAIN)
        gl_chain_ev2(cmd, data);
    if (cmd != 0x6b && cmd != 0x69 && cmd != 0x6f && cmd != 0x6d && cmd != 0x0f && cmd != 0x11)
        gl_log(EV_MB2, 0, cmd, data);
}

/* ---- get-PCM (replaces the mod33 stub 0x030841d8) -------------------------------- */
typedef int (*glue_fn)(u32 cmd, u32 a, u32 b, u32 c);

int gl_getpcm(u32 *ptr, u32 *len)
{
    u32 type = CODEC_TYPE;
    if (type == 0xff)
        return -1;
    if (BUILD_CHAIN && gl_stash_pending()) {           /* final block of the previous file first */
        chunks++;
        return gl_stash_take(ptr, len);
    }
    if (BUILD_CHAIN && type == 6 && gl_chain_getpcm(ptr, len)) {   /* EOF seen: start the chain */
        chunks++;
        return 1;
    }
    if (DEC_STATE == 0 && chunks > 2 && !DMA_BUSY && PLAY_STATE == 0) {
        unders++;
        gl_log(EV_UNDER, 0, chunks, 0);
    }
    /* FLAC glue sends B "decode next" iff the slice is used up and B is ready or idle */
    if (type == 6 && FLAC_SLICE[1] >= FLAC_SLICE[2] && !t_req &&
        ((CINFO[9] == 1 && CINFO[11] != 1) || (CINFO[9] != 1 && CINFO[10] == 0)))
        t_req = gl_now_us();
    int r = ((glue_fn)GLUE_TAB[type])(0xA, (u32)ptr, (u32)len, 0);
#if NANOPEQ_MODE == 1 || NANOPEQ_MODE == 2 || \
    ((NANOPEQ_MODE == 3 || NANOPEQ_MODE == 4) && (PEQ_ACTIVE || PEQ_PREAMP != (1 << 28)))
    /* Restrict mutation to ordinary glue returns in the two known A buffers. */
#if NANOFI_PEQ_PREVIEW
    /* Do not resume with stale state after a mode change. */
    if (gl_peq_preview_active && (!GL_SWITCH || STOCK_EQ_MODE))
        gl_peq_preview_active = 0;
#endif
#if NANOPEQ_MODE == 4
    const u32 rate = peq_rate;
#else
    const u32 rate = PEQ_RATE;
#endif
    const u32 bits = CINFO[3];
    if (
#if NANOFI_PEQ_PREVIEW
        gl_peq_preview_active &&
#endif
        r == 1 && CINFO[4] == rate && CINFO[5] == 2 &&
#if NANOFI_PRESET_OVERLAY
        (bits == 16 || bits == 24) &&
#else
        bits == PEQ_BITS &&
#endif
        ((type == 3 && *len == 4096)
#if PEQ_FLAC
         /* A gapless stash uses a separate return path and remains untouched. */
         || (type == 6 && !gl_enabled() && *len && *len <= 0x1200)
#endif
        ) &&
        (*ptr == 0x0302309c || *ptr == 0x0302c09c)) {
#if NANOFI_PRESET_OVERLAY
#if NANOFI_PEQ_TRACE
        /* Both allowed buffers are word aligned. Sample once per block. */
        u32 before = *(volatile u32 *)*ptr;
#endif
        gl_peq_bank((void *)*ptr, *len * 2, bits);
#if NANOFI_PEQ_TRACE
        if (before != *(volatile u32 *)*ptr)
            peq_trace.changed = 1;
        peq_trace.frames += *len;
#endif
#elif NANOPEQ_MODE == 3 || NANOPEQ_MODE == 4
        gl_peq_bank((void *)*ptr, *len * 2);
#else
        short *samples = (short *)*ptr;
        for (u32 i = 0; i < *len * 2; ++i)
#if NANOPEQ_MODE == 1
            samples[i] /= 2;
#else
            samples[i] = peq_sample(&peq_channels[i & 1], samples[i]);
#endif
#endif
    }
#endif
    if (r == 1)
        chunks++;
    else if (r == 2)
        starves++;
    if (window || (r != 1 && r != 2) || near_end()) {
        gl_log(EV_PCM, r & 0xff, r == 1 ? *len : 0, DMA_BUSY << 16 | DEC_STATE);
        if (window)
            window--;
    }
    return r;
}

/* ---- music service, start of every pass (wrap of bl 0x0308304e) ----------------- */
void gl_service_pre(void)
{
#if NANOFI_VISUALIZERS
    gl_viz_idle();
#endif
    u32 now = gl_now_us();
    if (svc_last) {
        u32 dt = now - svc_last;
        gl_svc_n++;
        gl_svc_sum += dt;
        if (dt < gl_svc_min) gl_svc_min = dt;
        if (dt > gl_svc_max) gl_svc_max = dt;
    }
    svc_last = now;
    if (BUILD_CHAIN)
        gl_chain_service();
    /* diagnostics: write the log after an arm / commit / track start, so a later
       freeze (watchdog reset clears RAM) still leaves the events before it */
    extern volatile u32 gl_chain_state;
    if (gl_log_file && gl_flush_req && gl_chain_state == 0 && !gl_stash_pending() && gl_log_dirty()) {
        gl_flush_req = 0;
        gl_log_flush_n(400);
        svc_last = 0;
    }
    if (fw_msg_test(0xf3)) {
        if (!f3_seen)
            gl_log(EV_F3, 0, 0, 0);
        f3_seen = 1;
    } else {
        f3_seen = 0;
    }
    /* paused for 2 s with B idle: write the log */
    if (PLAY_STATE == 3) {
        if (!paused) {
            paused = 1;
            pause_since = TICKS;
        } else if (gl_log_file && (int)(TICKS - pause_since) >= 200 && CINFO[10] == 0 && !gl_chain_busy() &&
                   gl_log_dirty()) {
            gl_log_flush();
            gl_svc_n = gl_svc_sum = gl_svc_max = 0;
            gl_svc_min = ~0u;
            svc_last = 0;
        }
    } else {
        paused = 0;
    }
}

/* ---- every music service command (thunk 0x0308178c -> 0x030830f0) --------------- */
void gl_cmd(u32 cmd, u32 param)
{
#if NANOFI_VISUALIZERS
    if (cmd != 0xff)
        gl_viz_reset();
#endif
    /* any command restarts the 2 s quiet time before a flush: seeking runs in
       PLAY_STATE 3 too, and a held seek key repeats every ~160 ms */
    paused = 0;
    if (cmd != 0xff)            /* volume steps */
        gl_log(EV_CMD, 0, cmd, param);
    if (BUILD_CHAIN)
        gl_chain_cmd(cmd);
}

/* ---- probes ----------------------------------------------------------------------- */
struct site { u32 ret, target; const char *tag; };
static const struct site sites[] = {
#define WRAP(ret, target, tag) { ret, target, tag },
#include "play_wraps.h"
#undef WRAP
    { 0, 0, 0 }
};

const char *gl_wrap_tag(u32 i)
{
    return i < sizeof sites / sizeof sites[0] - 1 ? sites[i].tag : "?";
}

/* bl site -> gl_wrap (start.S): log, return the original target */
u32 gl_wrap_enter(u32 lr)
{
    lr &= ~1u;
    for (u32 i = 0; sites[i].ret; i++)
        if (sites[i].ret == lr) {
            gl_log(EV_WRAP, 0, i, CODEC_TYPE);
            if (sites[i].target == 0x03082d30)      /* track end: about to tear down */
                window = 12;
#if NANOFI_PRESET_OVERLAY
            if (sites[i].ret == 0x03082100 && preset_pending) {
                /* Codec opened. Consume only the stage from this start. */
                preset_pending = 0;
                typedef int (*configure_fn)(const struct peq_band *, u32, int, u32);
                int result = FW(EQ_OVERLAY_APPLY, int, u32, configure_fn)(
                    PEQ_FLAC, gl_peq_configure);
                gl_peq_preview_active = result > 0;
#if NANOFI_PEQ_TRACE
                peq_trace.loaded = gl_peq_preview_active;
                peq_trace.reason = result < 0 ? -result : 0;
#endif
            }
#endif
            if (sites[i].ret == 0x0308201a) {       /* AudioStart entry: stock track start */
#if NANOFI_VISUALIZERS
                gl_viz_reset();
#endif
#if NANOPEQ_MODE == 2
                peq_channels[0] = (struct peq_state){0};
                peq_channels[1] = (struct peq_state){0};
#elif NANOPEQ_MODE == 4
#if NANOFI_PEQ_PREVIEW
#if NANOFI_PRESET_OVERLAY
                gl_peq_preview_active = 0;
#if NANOFI_PEQ_TRACE
                peq_trace = (struct peq_trace){0};
#endif
                preset_pending = 0;
                u32 slot = GL_SWITCH;
                u32 named = slot && slot <= 8 && !STOCK_EQ_MODE;
                /* Load flag 4 clears the module's memory and with it the PEQ
                 * menu names: keep an intact catalog. Without one, read the
                 * names before codec open (stage bit 8). Subsequent tracks
                 * reuse the catalog until native refresh invalidates it. */
                u32 intact = *(volatile u32 *)EQ_CACHE_TAG == EQ_CACHE_MAGIC;
                u32 prime = !intact;
                if (named || prime) {
                    fw_load_module(EQ_OVERLAY_MODULE, intact ? 1 : 5);
                    FW(EQ_OVERLAY_STAGE, void, u32)((named ? slot : 0) | prime << 8);
                    preset_pending = named && GL_SWITCH == slot;
                }
#else
                /* Commit the menu choice only at an ordinary track start. */
                gl_peq_preview_active = GL_SWITCH == 1 && !STOCK_EQ_MODE;
#endif
#endif
                peq_reset();
#elif NANOPEQ_MODE == 3 && PEQ_ACTIVE
                for (u32 ch = 0; ch < 2; ++ch) {
                    peq_stereo[ch].input[0] = peq_stereo[ch].input[1] = 0;
                    for (u32 band = 0; band < PEQ_ACTIVE; ++band)
                        peq_stereo[ch].states[band] = (struct peq_bank_state){0};
                }
#endif
                if (BUILD_CHAIN)
                    gl_chain_track_start();
            }
            return sites[i].target | 1;
        }
    for (;;)
        ;   /* unreachable: every wrap site is in the table */
}

/* AudioStart done ("MusicService start ok" printf, a tail call) */
void gl_started(void)
{
    extern u32 gl_cue_declined;
    gl_cue_declined = 0;
    stats_reset();
    window = 12;
    u32 *t = (u32 *)TRACK;
    gl_log(EV_STARTED, CODEC_TYPE, CINFO[3], t ? t[2] : 0);
    gl_flush_req = 1;
}

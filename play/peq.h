#ifndef NANOPEQ_PEQ_H
#define NANOPEQ_PEQ_H

struct peq_state {
    int x1, x2, y1, y2;
};

/* 1 kHz, +6 dB, Q=1 at 44.1 kHz. Q14 coefficients, Q8 state.
 * Direct form I with a 64-bit accumulator and saturated feedback.
 * Rounding uses arithmetic right shifts (Arm GCC), with ties toward +inf.
 */
static inline short peq_sample(struct peq_state *s, short sample)
{
    int x = (int)sample * 256;
    long long acc = 17164LL * x - 30884LL * s->x1 + 14035LL * s->x2
                  + 30884LL * s->y1 - 14816LL * s->y2;
    int y = (int)((acc + 8192) >> 14);
    if (y > 32767 * 256)
        y = 32767 * 256;
    if (y < -32768 * 256)
        y = -32768 * 256;
    s->x2 = s->x1;
    s->x1 = x;
    s->y2 = s->y1;
    s->y1 = y;
    return (short)((y + 128) >> 8);
}

#endif

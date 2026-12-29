#ifndef NANOPEQ_PEQ_BANK_H
#define NANOPEQ_PEQ_BANK_H

struct peq_band {
    int b0, b1, b2, a1, a2;
};

struct peq_bank_state {
    int y1, y2, residue;
};

/* Q12 signal with 18 dB of internal headroom. Saturation also bounds every
 * Q28 product and the accumulator for every accepted build-time profile. */
#define PEQ_SIGNAL_SHIFT 12
#define PEQ_HEADROOM (1 << 30)

static inline int peq_bank_stage(const struct peq_band *c, struct peq_bank_state *s,
                                 int x, int x1, int x2)
{
    long long acc = (long long)c->b0 * x + (long long)c->b1 * x1
                  + (long long)c->b2 * x2 + (long long)c->a1 * s->y1
                  + (long long)c->a2 * s->y2 + s->residue;
    long long y = (acc + (1 << 27)) >> 28;
    if (y >= PEQ_HEADROOM) {
        y = PEQ_HEADROOM - 1;
        s->residue = 0;
    } else if (y < -PEQ_HEADROOM) {
        y = -PEQ_HEADROOM;
        s->residue = 0;
    } else {
        /* Carry the rounding error forward to avoid low-frequency DC tails. */
        s->residue = (int)(acc - y * (1LL << 28));
    }
    s->y2 = s->y1;
    s->y1 = (int)y;
    return s->y1;
}

/* A stage's input history is the preceding stage's output history. */
static inline int peq_bank_chain(const struct peq_band *bands, struct peq_bank_state *states,
                                 unsigned count, int *input, int x)
{
    int x1 = input[0], x2 = input[1];
    input[0] = x;
    input[1] = x1;
    for (unsigned band = 0; band < count; ++band) {
        struct peq_bank_state *state = &states[band];
        int y1 = state->y1, y2 = state->y2;
        x = peq_bank_stage(&bands[band], state, x, x1, x2);
        x1 = y1;
        x2 = y2;
    }
    return x;
}

static inline short peq_bank_output(int x)
{
    int y = (x + (1 << (PEQ_SIGNAL_SHIFT - 1))) >> PEQ_SIGNAL_SHIFT;
    if (y > 32767)
        y = 32767;
    if (y < -32768)
        y = -32768;
    return (short)y;
}

#endif

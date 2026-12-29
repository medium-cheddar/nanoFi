#ifndef NANOPEQ_CROSSFEED_H
#define NANOPEQ_CROSSFEED_H

#include "peq_bank.h"

enum cf_mode { CF_OFF, CF_LIGHT, CF_MEDIUM, CF_STRONG };

struct cf_coefficients {
    int direct, cross_tap, cross_pole, shade_tap, shade_pole;
};

struct cf_state {
    int cross[2], shade[2];
};

static inline int cf_mul(int a, int b)
{
    return (int)(((long long)a * b + (1 << 27)) >> 28);
}

static inline int cf_pole(int sample, int state, int tap, int pole)
{
    long long acc = (long long)tap * sample + (long long)pole * state;
    return (int)((acc + (1 << 27)) >> 28);
}

/* The shelf is a direct signal minus a low-pass component. This folds the
 * DC normalization into the coefficients and needs no previous input. */
static inline void cf_frame(const struct cf_coefficients *c, struct cf_state *s, short *frame)
{
    int left = (int)frame[0] * (1 << PEQ_SIGNAL_SHIFT);
    int right = (int)frame[1] * (1 << PEQ_SIGNAL_SHIFT);
    s->cross[0] = cf_pole(left, s->cross[0], c->cross_tap, c->cross_pole);
    s->cross[1] = cf_pole(right, s->cross[1], c->cross_tap, c->cross_pole);
    s->shade[0] = cf_pole(left, s->shade[0], c->shade_tap, c->shade_pole);
    s->shade[1] = cf_pole(right, s->shade[1], c->shade_tap, c->shade_pole);
    frame[0] = peq_bank_output(cf_mul(c->direct, left) - s->shade[0] + s->cross[1]);
    frame[1] = peq_bank_output(cf_mul(c->direct, right) - s->shade[1] + s->cross[0]);
}

#endif

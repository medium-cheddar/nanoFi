#include "compile.h"
#include <limits.h>

#define Q28 (1 << 28)

/* All arguments here are bounded by preset validation. Restrict the series
 * to these domains so the firmware need not carry general-purpose libm. */
static double db_gain(double db, int divisor)
{
    double x = db * (2.302585092994045684 / divisor);
    double magnitude = x < 0 ? -x : x;
    double value = 1;
    for (int n = 26; n > 0; --n)
        value = 1 + value * magnitude / n;
    return x < 0 ? 1 / value : value;
}

static void sincos_band(double angle, double *sine, double *cosine)
{
    const double half_pi = 1.5707963267948966192;
    int quadrant = (int)(angle / half_pi + 0.5);
    double x = angle - quadrant * half_pi;
    double square = x * x;
    double s = 1, c = 1;
    for (int n = 8; n > 0; --n) {
        s = 1 - s * square / ((2 * n) * (2 * n + 1));
        c = 1 - c * square / ((2 * n) * (2 * n - 1));
    }
    s *= x;
    *sine = quadrant == 1 ? c : quadrant == 0 ? s : -s;
    *cosine = quadrant == 1 ? -s : quadrant == 0 ? c : -c;
}

static double shelf_sqrt(double value)
{
    /* Shelf gain is between 10^(-12/40) and 10^(12/40). */
    double root = 1;
    for (int n = 0; n < 6; ++n)
        root = (root + value / root) * 0.5;
    return root;
}

static int quantize(double value, int *out)
{
    if (!(value > (double)INT_MIN - 1 && value < (double)INT_MAX + 1))
        return 0;
    int whole = (int)value;
    double fraction = value - whole;
    if (fraction > 0.5 || (fraction == 0.5 && whole % 2 != 0)) {
        if (whole == INT_MAX)
            return 0;
        ++whole;
    } else if (fraction < -0.5 || (fraction == -0.5 && whole % 2 != 0)) {
        if (whole == INT_MIN)
            return 0;
        --whole;
    }
    *out = whole;
    return 1;
}

static int compile_band(const struct apo_band *band, unsigned rate, struct peq_band *out)
{
    if (!(band->frequency >= 20 && band->frequency <= 20000
          && band->gain >= -12 && band->gain <= 12 && band->q >= 0.3 && band->q <= APO_MAX_Q)
        || (band->kind > APO_HS && band->gain != 0))
        return 0;

    double angle = 6.2831853071795864769 * band->frequency / rate;
    double sine, c;
    sincos_band(angle, &sine, &c);
    double alpha = sine / (2 * band->q);
    double a0 = 1 + alpha;
    double b0, b1, b2, a1 = 2 * c, a2 = alpha - 1;

    switch (band->kind) {
    case APO_PK: {
        double a = db_gain(band->gain, 40);
        a0 = 1 + alpha / a;
        b0 = 1 + alpha * a;
        b1 = -2 * c;
        b2 = 1 - alpha * a;
        a2 = alpha / a - 1;
        break;
    }
    case APO_LS:
    case APO_HS: {
        double a = db_gain(band->gain, 40);
        double p = a + 1, m = a - 1, beta = 2 * shelf_sqrt(a) * alpha;
        int sign = band->kind == APO_LS ? 1 : -1;
        a0 = p + sign * m * c + beta;
        b0 = a * (p - sign * m * c + beta);
        b1 = sign * 2 * a * (m - sign * p * c);
        b2 = a * (p - sign * m * c - beta);
        a1 = sign * 2 * (m + sign * p * c);
        a2 = -(p + sign * m * c - beta);
        break;
    }
    case APO_LP:
        b0 = b2 = (1 - c) / 2;
        b1 = 1 - c;
        break;
    case APO_HP:
        b0 = b2 = (1 + c) / 2;
        b1 = -1 - c;
        break;
    case APO_BP:
        b0 = alpha;
        b1 = 0;
        b2 = -alpha;
        break;
    case APO_NO:
        b0 = b2 = 1;
        b1 = -2 * c;
        break;
    case APO_AP:
        b0 = 1 - alpha;
        b1 = -2 * c;
        b2 = 1 + alpha;
        break;
    default:
        return 0;
    }

    double terms[] = {b0, b1, b2, a1, a2};
    int q[5];
    for (unsigned i = 0; i < 5; ++i) {
        if (!quantize(Q28 * terms[i] / a0, &q[i]))
            return 0;
    }
    if (q[4] <= -Q28 || q[4] >= Q28 || q[3] <= q[4] - Q28 || q[3] >= Q28 - q[4])
        return 0;
    *out = (struct peq_band){q[0], q[1], q[2], q[3], q[4]};
    return 1;
}

int preset_compile(const struct apo_preset *preset, unsigned rate, struct preset_coefficients *out)
{
    if (!preset || !out || (rate != 44100 && rate != 48000) || preset->count > APO_MAX_BANDS
        || !(preset->preamp >= -24 && preset->preamp <= 12))
        return 0;
    struct preset_coefficients compiled = {.count = preset->count};
    if (!quantize(Q28 * db_gain(preset->preamp, 20), &compiled.preamp))
        return 0;
    for (unsigned i = 0; i < preset->count; ++i)
        if (!compile_band(&preset->bands[i], rate, &compiled.bands[i]))
            return 0;
    *out = compiled;
    return 1;
}

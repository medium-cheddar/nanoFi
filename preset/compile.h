#ifndef NANOFI_PRESET_COMPILE_H
#define NANOFI_PRESET_COMPILE_H

#include "apo.h"
#include "../play/peq_bank.h"

struct preset_coefficients {
    unsigned count;
    int preamp;
    struct peq_band bands[APO_MAX_BANDS];
};

/* Generate a complete Q28 bank in thread context. A failure leaves out intact. */
int preset_compile(const struct apo_preset *preset, unsigned rate, struct preset_coefficients *out);

#endif

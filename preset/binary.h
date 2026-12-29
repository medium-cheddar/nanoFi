#ifndef NANOFI_PRESET_BINARY_H
#define NANOFI_PRESET_BINARY_H

#include "compile.h"

#define EQB_MAX_BANDS 10
#define EQB_MAX_BYTES (12 + 40 * EQB_MAX_BANDS)

unsigned eqb_checksum(const unsigned char *data, size_t size);

/* Compile both rates into data[EQB_MAX_BYTES]. bank is scratch. Returns the
 * record size, or 0 when the preset cannot be represented. */
size_t eqb_encode(const struct apo_preset *preset, unsigned char *data,
                  struct preset_coefficients *bank);

/* Caller supplies a temporary bank. Failure leaves it untouched. */
int eqb_decode(const unsigned char *data, size_t size, unsigned rate,
               struct preset_coefficients *out);

#endif

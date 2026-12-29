#ifndef NANOFI_APO_H
#define NANOFI_APO_H

#include <stddef.h>

#define APO_MAX_BYTES 4096
#define APO_MAX_BANDS 12
#define APO_MAX_Q 10.0

enum apo_kind { APO_PK, APO_LS, APO_HS, APO_LP, APO_HP, APO_BP, APO_NO, APO_AP };

struct apo_band {
    double frequency;
    double gain;
    double q;
    enum apo_kind kind;
};

struct apo_preset {
    double preamp;
    unsigned count;
    struct apo_band bands[APO_MAX_BANDS];
};

/* Zero-initialize a new parser. Discard it on failure. Keep capacity fixed
 * across calls. Streaming accepts up to 192 bytes per non-comment directive. */
struct apo_parser {
    struct apo_preset preset;
    unsigned short ids[64];
    unsigned id_count, bytes, used;
    unsigned char have_preamp, have_directive, bom, comment;
    char line[192];
};

int apo_feed(struct apo_parser *parser, const char *chunk, size_t length, unsigned capacity);
int apo_finish(struct apo_parser *parser, unsigned capacity);

/* Returns 0 on success, the rejected line number, or -1 for invalid arguments.
 * Call in thread context. On failure *out is untouched. */
int apo_parse(const char *text, size_t length, unsigned capacity, struct apo_preset *out);

#endif

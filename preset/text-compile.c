/* Module 68: turn the parsed preset into an EQB1 record in volume.sector.
 * Returns the record size or 0. Loaded without clearing the bank, which
 * preset_compile writes in full before it is read. */
#include "shared.h"
#include "binary.h"

static struct preset_coefficients bank;

__attribute__((section(".text.entry")))
unsigned eq_worker_entry(void)
{
    return eqb_encode(&volume.scratch.parser.preset, volume.sector, &bank);
}

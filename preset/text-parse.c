/* Module 67: read and parse a selected TXT preset. Runs in place of module 65. */
#include "shared.h"
#include "binary.h"

__attribute__((section(".text.entry")))
int eq_worker_entry(const struct eq_file *file)
{
    volume.read = read_device;
    return eq_parse_text(&volume, file, EQB_MAX_BANDS) == EQ_OK;
}

/* Convert one APO export into an EQB1 sidecar using the firmware compiler. */
#include "binary.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 3) {
        fputs("Usage: apo-to-eqb INPUT.txt OUTPUT.eqb\n", stderr);
        return 2;
    }
    FILE *input = fopen(argv[1], "rb");
    if (!input) {
        perror(argv[1]);
        return 1;
    }
    char text[APO_MAX_BYTES + 1];
    size_t length = fread(text, 1, sizeof text, input);
    int read_failed = ferror(input);
    fclose(input);
    struct apo_preset preset;
    if (read_failed || apo_parse(text, length, EQB_MAX_BANDS, &preset)) {
        fputs("Invalid or unreadable APO preset\n", stderr);
        return 1;
    }

    unsigned char data[EQB_MAX_BYTES];
    struct preset_coefficients bank;
    size_t size = eqb_encode(&preset, data, &bank);
    if (!size) {
        fputs("Preset cannot be compiled at both supported rates\n", stderr);
        return 1;
    }
    FILE *output = fopen(argv[2], "wbx");
    if (!output) {
        perror(argv[2]);
        return 1;
    }
    int written = fwrite(data, 1, size, output) == size;
    if (fclose(output) || !written) {
        remove(argv[2]);
        fputs("Unable to write complete EQB sidecar\n", stderr);
        return 1;
    }
    return 0;
}

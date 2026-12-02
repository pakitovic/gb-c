/*
 * Writes a 32 KiB ROM of NOPs ($00), the smallest cartridge without a
 * mapper (Pan Docs, "The Cartridge Header", ROM size $00). gb-romtest's
 * self-tests run it on the empty core, which never reads it; a ROM file is
 * still needed because gb-romtest loads it like any other.
 *
 *   make_nop_rom <output file>
 */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    static const unsigned char rom[32768] = { 0 };
    FILE *f;

    if (argc != 2) {
        fprintf(stderr, "usage: make_nop_rom <output file>\n");
        return EXIT_FAILURE;
    }
    f = fopen(argv[1], "wb");
    if (f == NULL || fwrite(rom, 1, sizeof rom, f) != sizeof rom) {
        fprintf(stderr, "make_nop_rom: cannot write %s\n", argv[1]);
        if (f != NULL)
            fclose(f);
        return EXIT_FAILURE;
    }
    return fclose(f) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

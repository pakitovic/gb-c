/*
 * gbsc-make-rom - writes one of the Super Game Boy synthetic ROMs
 * (sgb_rom.h), or one of a link pair (link_rom.h), to a file, with no
 * SameBoy: sameboy-compare's make-rom needs SameBoy to build, and the
 * borrowed border's test (tests/cmake/borrowed_border.cmake;
 * docs/research/phase-13.md, D25) and the linked session's
 * (tests/cmake/linked_session.cmake; docs/research/phase-14.md, D9) run
 * on every CI target.
 *
 *   gbsc-make-rom NAME FILE
 *
 * Exit status: 0, or 2 for an unknown name or a file not written.
 */
#include "link_rom.h"
#include "rom.h"
#include "sgb_rom.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    static uint8_t rom[GBSC_ROM_SIZE];
    FILE *out;

    if (argc != 3
        || (gbsc_make_sgb_rom(rom, argv[1]) != 0
            && gbsc_make_link_rom(rom, argv[1]) != 0)) {
        fputs("usage: gbsc-make-rom NAME FILE (an SGB ROM of sgb_rom.h or a "
              "link ROM of link_rom.h)\n",
              stderr);
        return 2;
    }
    out = fopen(argv[2], "wb");
    if (out == NULL || fwrite(rom, 1, sizeof rom, out) != sizeof rom) {
        if (out != NULL)
            (void)fclose(out);
        fprintf(stderr, "gbsc-make-rom: cannot write %s\n", argv[2]);
        return 2;
    }
    return fclose(out) == 0 ? 0 : 2;
}

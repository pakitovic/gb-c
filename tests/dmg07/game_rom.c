/*
 * dmg07-game-rom: the synthetic ROMs that check dmg07-game itself
 * (tests/cmake/adapter_game.cmake; docs/research/phase-17.md, "Step 5 as
 * built").
 *
 *   dmg07-game-rom FILE BACK HANG
 *
 * Writes into FILE the ROM of adapter_rom.h, with a rate of $28 and a size
 * of 4. After five packets the console of port BACK asks for the ping; 0:
 * none does. The console of port HANG stops for good as the transmission
 * starts; 0: all four do; "-": none does.
 *
 * Exit status: 0; 2 for an error.
 */
#include "adapter_rom.h"
#include "rom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    static uint8_t rom[GBSC_ROM_SIZE];
    adapter_rom_settings settings = {0x28, 4, 6, 5, 3, 0};
    FILE *file;
    int ok;

    if (argc != 4) {
        fputs("usage: dmg07-game-rom FILE BACK HANG\n", stderr);
        return 2;
    }
    settings.back = (uint8_t)strtoul(argv[2], NULL, 10);
    adapter_rom_make(rom, &settings);
    if (strcmp(argv[3], "-") != 0)
        adapter_rom_hang(rom, (uint8_t)strtoul(argv[3], NULL, 10));
    file = fopen(argv[1], "wb");
    ok = file != NULL && fwrite(rom, 1, sizeof rom, file) == sizeof rom;
    if (file != NULL)
        ok = fclose(file) == 0 && ok;
    if (!ok)
        fprintf(stderr, "dmg07-game-rom: cannot write %s\n", argv[1]);
    return ok ? 0 : 2;
}

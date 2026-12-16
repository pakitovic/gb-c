/*
 * rom.c - synthetic test ROMs (docs/research/phase-1.md, "D5 refined for
 * gate criteria 4 and 5"). See rom.h. Header layout from Pan Docs, "The
 * Cartridge Header".
 */
#include "rom.h"

#include <string.h>

/* $0104-$0133, the bitmap every homebrew toolchain writes (as rgbfix
 * does). The DMG boot ROM compares it and locks up on a mismatch. */
static const uint8_t logo[48] = {
    0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B, 0x03, 0x73, 0x00, 0x83,
    0x00, 0x0C, 0x00, 0x0D, 0x00, 0x08, 0x11, 0x1F, 0x88, 0x89, 0x00, 0x0E,
    0xDC, 0xCC, 0x6E, 0xE6, 0xDD, 0xDD, 0xD9, 0x99, 0xBB, 0xBB, 0x67, 0x63,
    0x6E, 0x0E, 0xEC, 0xCC, 0xDD, 0xDC, 0x99, 0x9F, 0xBB, 0xB9, 0x33, 0x3E};

/* Title at $0134; 15 bytes, so $0143 (the CGB flag) stays $00 (DMG) but
 * for GBSC_ROM_CGB's. */
static const char title[] = "GB-C SYNTHETIC";

/* The title byte tuned to set the header checksum. */
#define TUNED_BYTE 0x0142u

/* $014D: x = 0; for each byte of $0134-$014C, x = x - byte - 1. The boot
 * ROM computes the same sum and locks up if it differs. */
static uint8_t header_checksum(const uint8_t *rom)
{
    unsigned x = 0, i;

    for (i = 0x0134u; i <= 0x014Cu; i++)
        x = (x - rom[i] - 1u) & 0xFFu;
    return (uint8_t)x;
}

/* $014E-$014F: sum of every other byte, big-endian. Not checked by the
 * boot ROM; written for completeness. */
static void write_global_checksum(uint8_t *rom)
{
    unsigned long sum = 0;
    size_t i;

    for (i = 0; i < GBSC_ROM_SIZE; i++)
        if (i != 0x014Eu && i != 0x014Fu)
            sum += rom[i];
    rom[0x014E] = (uint8_t)((sum >> 8) & 0xFFu);
    rom[0x014F] = (uint8_t)(sum & 0xFFu);
}

void gbsc_make_rom(uint8_t *rom, gbsc_rom_kind kind)
{
    uint8_t checksum;

    memset(rom, 0x00, GBSC_ROM_SIZE);

    /* Entry point: NOP; JP $0150. */
    rom[0x0100] = 0x00u;
    rom[0x0101] = 0xC3u;
    rom[0x0102] = 0x50u;
    rom[0x0103] = 0x01u;
    memcpy(rom + 0x0104, logo, sizeof logo);
    memcpy(rom + 0x0134, title, sizeof title - 1u);
    /* $0143 CGB flag, $0146 SGB flag, $0147 type (ROM only), $0148 ROM size
     * (32 KiB), $0149 RAM size, $014A destination, $014B old licensee and
     * $014C version all stay $00. */

    /* The checksum falls by one for each unit added to a header byte, so
     * the tuned byte can give any checksum. Zero: tuned to the checksum
     * computed with it at $00. Not zero: the title as written. */
    if (kind == GBSC_ROM_CGB)
        rom[0x0143] = 0x80u;
    rom[TUNED_BYTE] = 0x00u;
    checksum = header_checksum(rom);
    if (kind == GBSC_ROM_CHECKSUM_ZERO)
        rom[TUNED_BYTE] = checksum;
    else if (checksum == 0x00u)
        rom[TUNED_BYTE] = 0x01u;
    rom[0x014D] = header_checksum(rom);

    /* $0150: INC B; JR -3 (back to the INC B). */
    rom[0x0150] = 0x04u;
    rom[0x0151] = 0x18u;
    rom[0x0152] = 0xFDu;

    write_global_checksum(rom);
}

void gbsc_rom_finish(uint8_t *rom, const char *name)
{
    size_t n = strlen(name);

    memcpy(rom + 0x0104, logo, sizeof logo);
    memcpy(rom + 0x0134, name, n < 15u ? n : 15u);
    rom[0x014D] = header_checksum(rom);
    write_global_checksum(rom);
}

/* The DIV reads run up to here, then INC B; JR -3. */
#define LICENSEE_READS 1500u

int gbsc_make_licensee_rom(uint8_t *rom, const char *name)
{
    static const char prefix[] = "licensee-";
    static const struct {
        const char *code;
        uint8_t old_code;
        char new_code[2];
    } codes[] = {{"00", 0x00u, {'\0', '\0'}},
                 {"33zz", 0x33u, {'Z', 'Z'}},
                 {"3302", 0x33u, {'0', '2'}},
                 {"3310", 0x33u, {'1', '0'}}};
    size_t i, n, at = 0x0150u;

    if (strncmp(name, prefix, sizeof prefix - 1u) != 0)
        return -1;
    name += sizeof prefix - 1u;
    for (i = 0; i < sizeof codes / sizeof codes[0]; i++) {
        n = strlen(codes[i].code);
        if (strncmp(name, codes[i].code, n) == 0
            && (name[n] == '\0' || strcmp(name + n, "-cgb") == 0))
            break;
    }
    if (i == sizeof codes / sizeof codes[0])
        return -1;

    gbsc_make_rom(rom,
                  name[n] == '\0' ? GBSC_ROM_CHECKSUM_NONZERO : GBSC_ROM_CGB);
    rom[0x0144] = (uint8_t)codes[i].new_code[0];
    rom[0x0145] = (uint8_t)codes[i].new_code[1];
    rom[0x014B] = codes[i].old_code;
    for (n = 0; n < LICENSEE_READS; n++) {
        rom[at++] = 0xF0u; /* LDH A,($04) */
        rom[at++] = 0x04u;
    }
    rom[at++] = 0x04u; /* INC B */
    rom[at++] = 0x18u; /* JR -3 */
    rom[at] = 0xFDu;
    rom[0x014D] = header_checksum(rom);
    write_global_checksum(rom);
    return 0;
}

/*
 * Unit tests for the synthetic ROMs of tools/sameboy-compare
 * (tools/sameboy-compare/rom.c; docs/research/phase-1.md, "D5 refined for
 * gate criteria 4 and 5"). The DMG boot ROM locks up unless the logo and
 * the header checksum are right (Pan Docs, "The Cartridge Header", $0104
 * and $014D), and the post-boot flags depend on whether that checksum is
 * zero (Pan Docs, "Power Up Sequence"), so both ROMs are checked here
 * against the header rules, not against SameBoy.
 */
#include "dispatch_rom.h"
#include "dma_ppu_rom.h"
#include "dma_rom.h"
#include "gbt.h"
#include "icd_rom.h"
#include "joypad_rom.h"
#include "link_rom.h"
#include "oam_bug_rom.h"
#include "ppu_rom.h"
#include "rom.h"
#include "sgb_rom.h"
#include "stat_rom.h"
#include "stop_rom.h"

#include <stdio.h>
#include <string.h>

/* Pan Docs, "The Cartridge Header", $0104-$0133. */
static const uint8_t nintendo_logo[48] = {
    0xCE, 0xED, 0x66, 0x66, 0xCC, 0x0D, 0x00, 0x0B, 0x03, 0x73, 0x00, 0x83,
    0x00, 0x0C, 0x00, 0x0D, 0x00, 0x08, 0x11, 0x1F, 0x88, 0x89, 0x00, 0x0E,
    0xDC, 0xCC, 0x6E, 0xE6, 0xDD, 0xDD, 0xD9, 0x99, 0xBB, 0xBB, 0x67, 0x63,
    0x6E, 0x0E, 0xEC, 0xCC, 0xDD, 0xDC, 0x99, 0x9F, 0xBB, 0xB9, 0x33, 0x3E};

/* Pan Docs, $014D: x = 0; for i in $0134..$014C: x = x - rom[i] - 1. */
static uint8_t header_checksum(const uint8_t *rom)
{
    unsigned x = 0, i;
    for (i = 0x0134u; i <= 0x014Cu; i++)
        x = (x - rom[i] - 1u) & 0xFFu;
    return (uint8_t)x;
}

/* Pan Docs, $014E-$014F: big-endian sum of every byte but these two. */
static unsigned global_checksum(const uint8_t *rom)
{
    unsigned long sum = 0;
    size_t i;
    for (i = 0; i < GBSC_ROM_SIZE; i++)
        if (i != 0x014Eu && i != 0x014Fu)
            sum += rom[i];
    return (unsigned)(sum & 0xFFFFu);
}

static void check_common(gbt_ctx *t, const uint8_t *rom)
{
    /* Entry point: NOP; JP $0150. */
    GBT_CHECK(t, rom[0x0100] == 0x00u);
    GBT_CHECK(t, rom[0x0101] == 0xC3u);
    GBT_CHECK(t, rom[0x0102] == 0x50u && rom[0x0103] == 0x01u);
    GBT_CHECK(t,
              memcmp(rom + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
    /* DMG only, no SGB, ROM only, 32 KiB, no RAM. */
    GBT_CHECK(t, rom[0x0143] == 0x00u);
    GBT_CHECK(t, rom[0x0146] == 0x00u);
    GBT_CHECK(t, rom[0x0147] == 0x00u);
    GBT_CHECK(t, rom[0x0148] == 0x00u);
    GBT_CHECK(t, rom[0x0149] == 0x00u);
    GBT_CHECK(t, rom[0x014D] == header_checksum(rom));
    GBT_CHECK(t, ((unsigned)rom[0x014E] << 8 | rom[0x014F])
                     == global_checksum(rom));
    /* INC B; JR -3: every entry differs from the previous one. */
    GBT_CHECK(t, rom[0x0150] == 0x04u);
    GBT_CHECK(t, rom[0x0151] == 0x18u);
    GBT_CHECK(t, rom[0x0152] == 0xFDu);
}

static void test_checksum_zero(gbt_ctx *t)
{
    static uint8_t rom[GBSC_ROM_SIZE];

    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_ZERO);
    check_common(t, rom);
    GBT_CHECK(t, rom[0x014D] == 0x00u);
}

static void test_checksum_nonzero(gbt_ctx *t)
{
    static uint8_t rom[GBSC_ROM_SIZE];

    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_NONZERO);
    check_common(t, rom);
    GBT_CHECK(t, rom[0x014D] != 0x00u);
}

/* The CGB-mode ROM: the non-zero checksum's but for the CGB flag, $80
 * (Pan Docs, "CGB flag"), with the checksum that flag makes. */
static void test_cgb(gbt_ctx *t)
{
    static uint8_t rom[GBSC_ROM_SIZE], dmg[GBSC_ROM_SIZE];
    size_t i, differing = 0u;

    gbsc_make_rom(rom, GBSC_ROM_CGB);
    gbsc_make_rom(dmg, GBSC_ROM_CHECKSUM_NONZERO);
    GBT_CHECK(t, rom[0x0143] == 0x80u);
    GBT_CHECK(t, rom[0x014D] == header_checksum(rom));
    GBT_CHECK(t, ((unsigned)rom[0x014E] << 8 | rom[0x014F])
                     == global_checksum(rom));
    for (i = 0; i < GBSC_ROM_SIZE; i++)
        if (i != 0x0143u && i != 0x014Du && i != 0x014Eu && i != 0x014Fu)
            differing += rom[i] != dmg[i];
    GBT_CHECK(t, differing == 0u);
}

/* Deterministic: the same call gives the same bytes. */
static void test_deterministic(gbt_ctx *t)
{
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];

    memset(x, 0x55, sizeof x);
    memset(y, 0xAA, sizeof y);
    gbsc_make_rom(x, GBSC_ROM_CHECKSUM_ZERO);
    gbsc_make_rom(y, GBSC_ROM_CHECKSUM_ZERO);
    GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
    gbsc_make_rom(y, GBSC_ROM_CHECKSUM_NONZERO);
    GBT_CHECK(t, memcmp(x, y, sizeof x) != 0);
}

/* The window and object ROMs (ppu_rom.c): the same header rules, the
 * entry point's JP $0150, the STAT vector's JP to a handler or, for the
 * objects-lcdc1-e* and -p* ROMs, the handler itself (and the VBlank
 * vector's JP, for the object ROMs), the CGB flag on the "cgb-" ones
 * alone, every name distinct, the bytes the
 * same on every call whatever the buffer held, and an unknown name
 * refused. */
/* Whether the setup holds LD A,1; LDH (KEY1),A; STOP. */
static int has_speed_switch(const uint8_t *rom)
{
    static const uint8_t code[6] = {0x3Eu, 0x01u, 0xE0u, 0x4Du, 0x10u, 0x00u};
    unsigned k;

    for (k = 0x0150u; k < 0x0200u; k++)
        if (memcmp(rom + k, code, sizeof code) == 0)
            return 1;
    return 0;
}

static void test_ppu_roms(gbt_ctx *t)
{
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i, j;

    GBT_CHECK(t, gbsc_ppu_rom_name(GBSC_PPU_ROM_COUNT) == NULL);
    for (i = 0; i < GBSC_PPU_ROM_COUNT; i++) {
        const char *full = gbsc_ppu_rom_name(i);
        int ds = strncmp(full, "ds-", 3) == 0;
        const char *name = ds ? full + 3 : full;

        for (j = 0; j < i; j++)
            GBT_CHECK(t, strcmp(full, gbsc_ppu_rom_name(j)) != 0);
        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_ppu_rom(x, full) == 0);
        GBT_CHECK(t, gbsc_make_ppu_rom(y, full) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
        GBT_CHECK(t, x[0x0102] == 0x50u && x[0x0103] == 0x01u);
        GBT_CHECK(t,
                  memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
        /* The "cgb-" and "ds-" ones run in CGB mode: flag $80 (Pan
         * Docs), and only a "ds-" one holds KEY1 = 1 and STOP. */
        GBT_CHECK(
            t, x[0x0143] == (ds || strncmp(name, "cgb-", 4) == 0 ? 0x80u : 0u)
                   && x[0x0147] == 0x00u);
        GBT_CHECK(t, has_speed_switch(x) == ds);
        GBT_CHECK(t, x[0x0148] == 0x00u && x[0x0149] == 0x00u);
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        GBT_CHECK(t,
                  ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
        if (strncmp(name, "objects-lcdc1-e", 15) == 0
            || strncmp(name, "objects-lcdc1-p", 15) == 0) {
            /* The handler at the vector: NOPs, LD (HL),$91 ... RETI,
             * below the entry point. */
            unsigned k = 0x0048u;

            while (k < 0x0100u && x[k] == 0x00u)
                k++;
            GBT_CHECK(t, k > 0x0048u && x[k] == 0x36u && x[k + 1u] == 0x91u);
            while (k < 0x0100u && x[k] != 0xD9u)
                k++;
            GBT_CHECK(t, k < 0x0100u);
        } else {
            GBT_CHECK(t, x[0x0048] == 0xC3u); /* JP handler */
            GBT_CHECK(t, ((unsigned)x[0x004A] << 8 | x[0x0049]) >= 0x0150u);
        }
        if (strncmp(strncmp(name, "cgb-", 4) == 0 ? name + 4 : name, "objects-",
                    8)
            == 0) {
            GBT_CHECK(t, x[0x0040] == 0xC3u);
            GBT_CHECK(t, ((unsigned)x[0x0042] << 8 | x[0x0041]) >= 0x0150u);
        }
    }
    GBT_CHECK(t, gbsc_make_ppu_rom(x, "window-none") == -1);
    GBT_CHECK(t, gbsc_make_ppu_rom(x, "checksum-zero") == -1);
}

/* The dispatch ROMs (dispatch_rom.c): the same header rules and entry
 * point, every interrupt vector a handler that reads IF (LDH A,($0F)),
 * every name distinct, the bytes the same on every call, and an unknown
 * name refused. */
static void test_dispatch_roms(gbt_ctx *t)
{
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i, j, vec;

    GBT_CHECK(t, gbsc_dispatch_rom_name(GBSC_DISPATCH_ROM_COUNT) == NULL);
    for (i = 0; i < GBSC_DISPATCH_ROM_COUNT; i++) {
        const char *name = gbsc_dispatch_rom_name(i);

        for (j = 0; j < i; j++)
            GBT_CHECK(t, strcmp(name, gbsc_dispatch_rom_name(j)) != 0);
        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_dispatch_rom(x, name) == 0);
        GBT_CHECK(t, gbsc_make_dispatch_rom(y, name) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
        GBT_CHECK(t, x[0x0102] == 0x50u && x[0x0103] == 0x01u);
        GBT_CHECK(t,
                  memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        GBT_CHECK(t,
                  ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
        for (vec = 0x40u; vec <= 0x60u; vec += 8u) {
            GBT_CHECK(t, x[vec] == 0xF0u && x[vec + 1u] == 0x0Fu);
            GBT_CHECK(t, x[vec + 4u] == 0xC3u);
        }
    }
    GBT_CHECK(t, gbsc_make_dispatch_rom(x, "window-sweep-8") == -1);
    GBT_CHECK(t, gbsc_make_dispatch_rom(x, "checksum-zero") == -1);
}

/* The OAM DMA ROMs (dma_rom.c): the same header rules and entry point,
 * every name distinct, the bytes the same on every call, the ROM page the
 * DMA reads holding i ^ $C3, and an unknown name refused. */
static void test_dma_roms(gbt_ctx *t)
{
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i, j;

    GBT_CHECK(t, gbsc_dma_rom_name(GBSC_DMA_ROM_COUNT) == NULL);
    for (i = 0; i < GBSC_DMA_ROM_COUNT; i++) {
        const char *name = gbsc_dma_rom_name(i);

        for (j = 0; j < i; j++)
            GBT_CHECK(t, strcmp(name, gbsc_dma_rom_name(j)) != 0);
        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_dma_rom(x, name) == 0);
        GBT_CHECK(t, gbsc_make_dma_rom(y, name) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
        GBT_CHECK(t, x[0x0102] == 0x50u && x[0x0103] == 0x01u);
        GBT_CHECK(t,
                  memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        GBT_CHECK(t,
                  ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
        for (j = 0; j < 0x100u; j++)
            GBT_CHECK(t, x[0x4000u + j] == (uint8_t)(j ^ 0xC3u));
    }
    GBT_CHECK(t, gbsc_make_dma_rom(x, "dispatch-vector") == -1);
    GBT_CHECK(t, gbsc_make_dma_rom(x, "checksum-zero") == -1);
}

/* The OAM DMA against the PPU ROMs (dma_ppu_rom.c): the same header rules
 * and entry point, every name distinct, the bytes the same on every call,
 * the OAM image at $4000 (40 objects, Y 75-82, X 8 + 4k), and an unknown
 * name refused. */
static void test_dma_ppu_roms(gbt_ctx *t)
{
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i, j;

    GBT_CHECK(t, gbsc_dma_ppu_rom_name(GBSC_DMA_PPU_ROM_COUNT) == NULL);
    for (i = 0; i < GBSC_DMA_PPU_ROM_COUNT; i++) {
        const char *name = gbsc_dma_ppu_rom_name(i);

        for (j = 0; j < i; j++)
            GBT_CHECK(t, strcmp(name, gbsc_dma_ppu_rom_name(j)) != 0);
        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_dma_ppu_rom(x, name) == 0);
        GBT_CHECK(t, gbsc_make_dma_ppu_rom(y, name) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
        GBT_CHECK(t, x[0x0102] == 0x50u && x[0x0103] == 0x01u);
        GBT_CHECK(t,
                  memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        GBT_CHECK(t,
                  ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
        for (j = 0; j < 40u; j++) {
            GBT_CHECK(t, x[0x4000u + 4u * j] == 75u + (j & 7u));
            GBT_CHECK(t, x[0x4001u + 4u * j] == 8u + 4u * j);
        }
    }
    GBT_CHECK(t, gbsc_make_dma_ppu_rom(x, "dma-read") == -1);
    GBT_CHECK(t, gbsc_make_dma_ppu_rom(x, "checksum-zero") == -1);
}

/* The OAM corruption bug ROMs (oam_bug_rom.c): the same header rules and
 * entry point, every name distinct, the bytes the same on every call, the
 * DMA routine HRAM runs, 64 pattern pages that differ from each other,
 * the access loaded with an address in $FE00-$FEFF, and an unknown name
 * refused. */
static void test_oam_bug_roms(gbt_ctx *t)
{
    static const uint8_t routine[] = {0xE0u, 0x46u, 0x3Eu, 0x28u,
                                      0x3Du, 0x20u, 0xFDu, 0xC9u};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i, j;

    GBT_CHECK(t, gbsc_oam_bug_rom_name(GBSC_OAM_BUG_ROM_COUNT) == NULL);
    for (i = 0; i < GBSC_OAM_BUG_ROM_COUNT; i++) {
        const char *name = gbsc_oam_bug_rom_name(i);
        unsigned access = 0x1000u + 28u + 31u; /* after the sled */

        for (j = 0; j < i; j++)
            GBT_CHECK(t, strcmp(name, gbsc_oam_bug_rom_name(j)) != 0);
        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_oam_bug_rom(x, name) == 0);
        GBT_CHECK(t, gbsc_make_oam_bug_rom(y, name) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
        GBT_CHECK(t, x[0x0102] == 0x50u && x[0x0103] == 0x01u);
        GBT_CHECK(t,
                  memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        GBT_CHECK(t,
                  ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
        GBT_CHECK(t, memcmp(x + 0x0F00, routine, sizeof routine) == 0);
        for (j = 1; j < 64u; j++)
            GBT_CHECK(t, memcmp(x + 0x4000u + 0x100u * j,
                                x + 0x4000u + 0x100u * (j - 1u), 160u)
                             != 0);
        GBT_CHECK(t, x[access] == 0x21u || x[access] == 0x01u);
        GBT_CHECK(t, x[access + 2u] == 0xFEu);
    }
    GBT_CHECK(t, gbsc_make_oam_bug_rom(x, "dma-read") == -1);
    GBT_CHECK(t, gbsc_make_oam_bug_rom(x, "checksum-zero") == -1);
}

/* The joypad ROM (joypad_rom.c): the same header rules and entry point,
 * IE set to the joypad alone, LD B,B and LD C,C present for the script,
 * the joypad vector a handler that reads IF, the bytes the same on every
 * call, and an unknown name refused. */
static void test_joypad_roms(gbt_ctx *t)
{
    static const uint8_t ie[] = {0x3Eu, 0x10u, 0xE0u, 0xFFu};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    const char *name = gbsc_joypad_rom_name(0);

    GBT_CHECK(t, gbsc_joypad_rom_name(GBSC_JOYPAD_ROM_COUNT) == NULL);
    memset(x, 0x55, sizeof x);
    memset(y, 0xAA, sizeof y);
    GBT_CHECK(t, gbsc_make_joypad_rom(x, name) == 0);
    GBT_CHECK(t, gbsc_make_joypad_rom(y, name) == 0);
    GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
    GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
    GBT_CHECK(t, x[0x0102] == 0x50u && x[0x0103] == 0x01u);
    GBT_CHECK(t, memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
    GBT_CHECK(t, x[0x014D] == header_checksum(x));
    GBT_CHECK(t, ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
    GBT_CHECK(t, memcmp(x + 0x0156, ie, sizeof ie) == 0);
    GBT_CHECK(t, memchr(x + 0x0150, 0x40, 0x40) != NULL);
    GBT_CHECK(t, memchr(x + 0x0150, 0x49, 0x40) != NULL);
    GBT_CHECK(t, x[0x0060] == 0xF0u && x[0x0061] == 0x0Fu);
    /* joypad-dispatch-select is the first with XOR A; LDH (JOYP),A put
     * before it. */
    GBT_CHECK(t, gbsc_make_joypad_rom(y, gbsc_joypad_rom_name(2)) == 0);
    GBT_CHECK(t, y[0x0150] == 0xAFu && y[0x0151] == 0xE0u && y[0x0152] == 0u);
    GBT_CHECK(t, memcmp(y + 0x0153, x + 0x0150, 0x60) == 0);
    GBT_CHECK(t, y[0x014D] == header_checksum(y));
    GBT_CHECK(t, gbsc_make_joypad_rom(x, "dispatch-vector") == -1);
    GBT_CHECK(t, gbsc_make_joypad_rom(x, "checksum-zero") == -1);
}

/* The ICD ROMs (icd_rom.c): the header rules and entry point, the LCD
 * turned off, or on, after a slide of NOPs at $0300, the bytes the same
 * on every call, and an unknown name refused. */
static void test_icd_rom(gbt_ctx *t)
{
    static const uint8_t off[] = {0x3Eu, 0x11u, 0xE0u, 0x40u};
    static const uint8_t on[] = {0x3Eu, 0x91u, 0xE0u, 0x40u};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i, nops = 0u;

    memset(x, 0x55, sizeof x);
    memset(y, 0xAA, sizeof y);
    GBT_CHECK(t, gbsc_make_icd_rom(x, "icd-lcd-off") == 0);
    GBT_CHECK(t, gbsc_make_icd_rom(y, "icd-lcd-off") == 0);
    GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
    GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
    GBT_CHECK(t, x[0x014D] == header_checksum(x));
    for (i = 0; i < 0x80u; i++)
        nops += x[0x0300u + i] == 0x00u;
    GBT_CHECK(t, nops == 0x80u);
    GBT_CHECK(t, memcmp(x + 0x0380, off, sizeof off) == 0);
    GBT_CHECK(t, gbsc_make_icd_rom(y, "icd-lcd-wait") == 0);
    GBT_CHECK(t, memcmp(x, y, sizeof x) != 0);
    GBT_CHECK(t, gbsc_make_icd_rom(x, "icd-lcd-wait") == 0);
    GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
    GBT_CHECK(t, x[0x014D] == header_checksum(x));
    GBT_CHECK(t, memcmp(x + 0x0380, on, sizeof on) == 0);
    GBT_CHECK(t, x[0x0387] == 0xF0u); /* three NOPs, then LDH A,($80) */
    GBT_CHECK(t, gbsc_make_icd_rom(y, "icd-lcd-wait-4") == 0);
    GBT_CHECK(t, y[0x0387] == 0x00u && y[0x0388] == 0xF0u);
    GBT_CHECK(t, y[0x014D] == header_checksum(y));
    GBT_CHECK(t, gbsc_make_icd_rom(x, "stop-wake") == -1);
}

/* The SGB command ROMs (sgb_rom.c): the header a Super Game Boy asks for,
 * the entry point, a table that ends before the data blocks, the bytes
 * the same on every call, and an unknown name refused untouched. */
static void test_sgb_rom(gbt_ctx *t)
{
    static const char *const names[] = {
        "sgb-palettes",    "sgb-attributes",  "sgb-mask",
        "sgb-transfers",   "sgb-border",      "sgb-border-dual",
        "sgb-title-zelda", "sgb-title-kirby", "sgb-title-none"};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    size_t n, at;

    for (n = 0; n < sizeof names / sizeof names[0]; n++) {
        unsigned packets = 0u;

        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_sgb_rom(x, names[n]) == 0);
        GBT_CHECK(t, gbsc_make_sgb_rom(y, names[n]) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0100] == 0x00u && x[0x0101] == 0xC3u);
        /* SGB functions, but for the ROMs with a title of their own. */
        GBT_CHECK(t, n >= 6u ? x[0x0146] == 0x00u
                             : x[0x0146] == 0x03u && x[0x014B] == 0x33u);
        GBT_CHECK(t, n >= 6u || x[0x0143] == (n == 5u ? 0x80u : 0x00u));
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        /* The stripes shown, then 100 frames. */
        GBT_CHECK(t, x[0x0400] == 4u && x[0x0402] == 0x70u);
        GBT_CHECK(t, x[0x0403] == 3u && x[0x0404] == 100u);
        GBT_CHECK(t, x[0x7000] == 0x33u && x[0x7FFF] == 0x0Fu);
        for (at = 0x0400u; at < 0x1000u && x[at] != 0u;) {
            GBT_CHECK(t, x[at] <= 4u);
            packets += x[at] == 1u;
            at += x[at] == 1u ? 17u : x[at] == 4u ? 3u : 2u;
        }
        GBT_CHECK(t, at < 0x1000u && packets >= 2u);
    }
    GBT_CHECK(t, gbsc_make_sgb_rom(x, "icd-lcd-off") == -1);
    GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
}

/* The STOP ROMs (stop_rom.c): the same header rules and entry point, a
 * STOP at $0150 or past it, the bytes the same on every call, and an
 * unknown name refused. */
static void test_stop_roms(gbt_ctx *t)
{
    static const char *const names[] = {"stop-wake", "stop-halt-dma",
                                        "stop-frames"};
    static const uint8_t stop[] = {0x10u, 0x00u};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    unsigned i;
    size_t at;
    int found;

    for (i = 0; i < 3u; i++) {
        memset(x, 0x55, sizeof x);
        memset(y, 0xAA, sizeof y);
        GBT_CHECK(t, gbsc_make_stop_rom(x, names[i]) == 0);
        GBT_CHECK(t, gbsc_make_stop_rom(y, names[i]) == 0);
        GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
        GBT_CHECK(t, x[0x0101] == 0xC3u && x[0x0102] == 0x50u);
        GBT_CHECK(t,
                  memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
        GBT_CHECK(t, x[0x014D] == header_checksum(x));
        GBT_CHECK(t,
                  ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
        found = 0;
        for (at = 0x0150u; at + 1u < 0x0200u; at++)
            found = found || memcmp(x + at, stop, sizeof stop) == 0;
        GBT_CHECK(t, found);
    }
    GBT_CHECK(t, gbsc_make_stop_rom(x, "joypad-select") == -1);
    GBT_CHECK(t, gbsc_make_stop_rom(x, "checksum-zero") == -1);
}

/* The link pairs (link_rom.c): the same header rules and entry point,
 * two ROMs a pair that differ, each with a write to SB and one to SC, the
 * bytes the same on every call, and an unknown name refused. */
static void test_link_roms(gbt_ctx *t)
{
    static const char *const names[] = {
        "link-basic",       "link-dropped",    "link-late",
        "link-sb-master",   "link-sb-slave",   "link-sc-master",
        "link-sc-slave",    "link-masters",    "link-slaves",
        "link-stop-master", "link-stop-slave", "link-halt"};
    static const uint8_t stop[] = {0x10u, 0x00u};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE], other[GBSC_ROM_SIZE];
    char name[32];
    unsigned i, console;
    size_t at;

    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        for (console = 1; console <= 2u; console++) {
            int sb = 0, sc = 0, stops = 0;

            snprintf(name, sizeof name, "%s-%u", names[i], console);
            memset(x, 0x55, sizeof x);
            memset(y, 0xAA, sizeof y);
            GBT_CHECK(t, gbsc_make_link_rom(x, name) == 0);
            GBT_CHECK(t, gbsc_make_link_rom(y, name) == 0);
            GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
            GBT_CHECK(t, x[0x0101] == 0xC3u && x[0x0102] == 0x50u);
            GBT_CHECK(t, memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo)
                             == 0);
            GBT_CHECK(t, x[0x014D] == header_checksum(x));
            GBT_CHECK(t, ((unsigned)x[0x014E] << 8 | x[0x014F])
                             == global_checksum(x));
            for (at = 0x0180u; at + 1u < 0x0400u; at++) {
                sb = sb || (x[at] == 0xE0u && x[at + 1u] == 0x01u);
                sc = sc || (x[at] == 0xE0u && x[at + 1u] == 0x02u);
                stops = stops || memcmp(x + at, stop, sizeof stop) == 0;
            }
            GBT_CHECK(t, sb && sc);
            /* STOP only in the console its pair's name gives it to. */
            GBT_CHECK(t, stops
                             == ((i == 9u && console == 1u)
                                 || (i == 10u && console == 2u)));
            if (console == 1u)
                memcpy(other, x, sizeof other);
            else
                GBT_CHECK(t, memcmp(other, x, sizeof x) != 0);
        }
    }
    GBT_CHECK(t, gbsc_make_link_rom(x, "link-basic") == -1);
    GBT_CHECK(t, gbsc_make_link_rom(x, "link-basic-3") == -1);
    GBT_CHECK(t, gbsc_make_link_rom(x, "link-nothing-1") == -1);
    GBT_CHECK(t, gbsc_make_link_rom(x, "stop-wake") == -1);
}

/* The STAT write ROM (stat_rom.c): the same header rules and entry point,
 * an LDH (STAT),A after the sled, the bytes the same on every call, and an
 * unknown name refused. */
static void test_stat_rom(gbt_ctx *t)
{
    static const uint8_t stat_40[] = {0x3Eu, 0x40u, 0xE0u, 0x41u};
    static uint8_t x[GBSC_ROM_SIZE], y[GBSC_ROM_SIZE];
    size_t at;
    int found = 0;

    memset(x, 0x55, sizeof x);
    memset(y, 0xAA, sizeof y);
    GBT_CHECK(t, gbsc_make_stat_rom(x, "stat-write-edge") == 0);
    GBT_CHECK(t, gbsc_make_stat_rom(y, "stat-write-edge") == 0);
    GBT_CHECK(t, memcmp(x, y, sizeof x) == 0);
    GBT_CHECK(t, x[0x0101] == 0xC3u && x[0x0102] == 0x50u);
    GBT_CHECK(t, memcmp(x + 0x0104, nintendo_logo, sizeof nintendo_logo) == 0);
    GBT_CHECK(t, x[0x014D] == header_checksum(x));
    GBT_CHECK(t, ((unsigned)x[0x014E] << 8 | x[0x014F]) == global_checksum(x));
    for (at = 0x0200u; at + sizeof stat_40 < 0x0300u; at++)
        found = found || memcmp(x + at, stat_40, sizeof stat_40) == 0;
    GBT_CHECK(t, found);
    GBT_CHECK(t, gbsc_make_stat_rom(x, "stop-wake") == -1);
    GBT_CHECK(t, gbsc_make_stat_rom(x, "checksum-zero") == -1);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"checksum_zero", test_checksum_zero},
        {"checksum_nonzero", test_checksum_nonzero},
        {"cgb", test_cgb},
        {"deterministic", test_deterministic},
        {"ppu_roms", test_ppu_roms},
        {"dispatch_roms", test_dispatch_roms},
        {"dma_roms", test_dma_roms},
        {"dma_ppu_roms", test_dma_ppu_roms},
        {"oam_bug_roms", test_oam_bug_roms},
        {"joypad_roms", test_joypad_roms},
        {"stop_roms", test_stop_roms},
        {"link_roms", test_link_roms},
        {"icd_rom", test_icd_rom},
        {"sgb_rom", test_sgb_rom},
        {"stat_rom", test_stat_rom},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}

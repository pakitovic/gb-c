/*
 * The CGB's model, memory and small registers (docs/research/phase-15.md,
 * step 3: M1, M3, M4, D5, D7, D8, D9; ROADMAP, phase 15 gate, "Unit tests
 * for each register and predicate, each citing its source").
 *
 * Each case starts a core from the boot ROM's handoff at $0100 (or from
 * a made-up boot ROM where the case needs it mapped) and reads and writes
 * through the bus, at line 144 or 148, in VBlank, where nothing locks
 * VRAM or OAM. Each expected value cites SameBoy (Core/memory.c at commit
 * ea667ad7) or Pan Docs ("CGB Registers", "Undocumented registers"); the
 * values after the handoff were read off SameBoy's GB_MODEL_CGB_E after
 * cgbE_boot.bin (tests/sameboy-compare/post-boot-cgbe-*.txt).
 */
#include "core.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

typedef struct bench {
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    uint8_t boot[GB_CGB_BOOT_ROM_SIZE];
} bench;

/* A core of `model` on a cartridge whose CGB flag ($0143) is `flag`,
 * looping at $0100, from the handoff, or from a made-up boot ROM of
 * `boot_size` bytes when that is not 0. */
static bench *bench_boot(gb_model model, uint8_t flag, size_t boot_size)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());
    size_t i;

    if (b == NULL || memory == NULL)
        abort();
    b->rom[0x0100u] = 0x18u; /* JR -2 */
    b->rom[0x0101u] = 0xFEu;
    b->rom[0x0143u] = flag;
    for (i = 0; i < sizeof b->boot; i++)
        b->boot[i] = (uint8_t)(i * 7u + 3u);
    if (gb_init(memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK
        || (boot_size != 0u
            && gb_load_boot_rom(b->gb, b->boot, boot_size) != GB_OK))
        abort();
    gb_reset(b->gb);
    return b;
}

static bench *bench_new(gb_model model, uint8_t flag)
{
    return bench_boot(model, flag, 0u);
}

static void bench_free(bench *b)
{
    free(b->gb);
    free(b);
}

static uint8_t rd(const bench *b, uint16_t addr)
{
    return gb_bus_read(b->gb, addr);
}

static void wr(bench *b, uint16_t addr, uint8_t value)
{
    gb_bus_write(b->gb, addr, value);
}

/* M1, D5: the model is a CGB on the six CGB models alone, of the early
 * family on the CGB-C and older (SameBoy's `model <= GB_MODEL_CGB_C`);
 * CGB mode is the header's flag's bit 7 after the handoff (Pan Docs, "CGB
 * flag"), and 0 on every other model. */
static void test_predicates(gbt_ctx *t)
{
    static const gb_model dmgs[] = {GB_MODEL_DMG_0, GB_MODEL_DMG_B,
                                    GB_MODEL_DMG_C, GB_MODEL_MGB,
                                    GB_MODEL_SGB,   GB_MODEL_SGB2};
    static const gb_model early[] = {GB_MODEL_CGB_C, GB_MODEL_CGB_B,
                                     GB_MODEL_CGB_A, GB_MODEL_CGB_0};
    static const gb_model late[] = {GB_MODEL_CGB_D, GB_MODEL_CGB_E,
                                    GB_MODEL_DMG_B};
    size_t i;
    bench *b;

    for (i = 0; i < GBT_COUNT(dmgs); i++) {
        b = bench_new(dmgs[i], 0x80u);
        GBT_CHECK(t, !gb_is_cgb(b->gb));
        GBT_CHECK(t, !gb_cgb_mode(b->gb));
        bench_free(b);
    }
    b = bench_new(GB_MODEL_CGB_E, 0x80u);
    GBT_CHECK(t, gb_is_cgb(b->gb) && gb_cgb_mode(b->gb));
    GBT_CHECK(t, gb_is_cgb_e(b->gb));
    bench_free(b);
    b = bench_new(GB_MODEL_CGB_D, 0x80u); /* a CGB, not the E */
    GBT_CHECK(t, gb_is_cgb(b->gb) && gb_cgb_mode(b->gb));
    GBT_CHECK(t, !gb_is_cgb_e(b->gb));
    bench_free(b);
    b = bench_new(GB_MODEL_DMG_B, 0x80u);
    GBT_CHECK(t, !gb_is_cgb_e(b->gb));
    bench_free(b);
    for (i = 0; i < GBT_COUNT(early); i++) { /* the CGB-C and older */
        b = bench_new(early[i], 0x80u);
        GBT_CHECK(t, gb_is_cgb(b->gb) && gb_cgb_mode(b->gb));
        GBT_CHECK(t, gb_is_cgb_early(b->gb) && !gb_is_cgb_e(b->gb));
        bench_free(b);
    }
    for (i = 0; i < GBT_COUNT(late); i++) {
        b = bench_new(late[i], 0x80u);
        GBT_CHECK(t, !gb_is_cgb_early(b->gb));
        bench_free(b);
    }
    b = bench_new(GB_MODEL_CGB_E, 0xC0u); /* CGB only */
    GBT_CHECK(t, gb_is_cgb(b->gb) && gb_cgb_mode(b->gb));
    bench_free(b);
    b = bench_new(GB_MODEL_CGB_E, 0x00u);
    GBT_CHECK(t, gb_is_cgb(b->gb) && !gb_cgb_mode(b->gb));
    bench_free(b);
    b = bench_new(GB_MODEL_CGB_E, 0x84u); /* bit 7 with bit 2: KEY0 */
    GBT_CHECK(t, !gb_cgb_mode(b->gb));    /* (memory.c:1633-1638) */
    bench_free(b);
}

/* The registers after the handoff, in CGB mode and in compatibility
 * mode, as SameBoy's CGB-E reads them at $0100 (read_high_memory(),
 * memory.c:625-745): KEY1 $7E, VBK $FE, SVBK $F8, OPRI $FE, RP $2E,
 * $FF74 $00 in CGB mode; KEY1, SVBK, RP and $FF74 $FF and OPRI $FF in
 * compatibility mode; $FF72, $FF73 $00 and $FF75 $8F in both; BGPI and
 * OBPI with bit 6 set; KEY0 never read back. */
static void test_after_the_handoff(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    GBT_CHECK(t, rd(b, 0xFF4Cu) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF4Du) == 0x7Eu);
    GBT_CHECK(t, rd(b, 0xFF4Fu) == 0xFEu);
    GBT_CHECK(t, rd(b, 0xFF56u) == 0x2Eu);
    GBT_CHECK(t, rd(b, 0xFF68u) == 0xC0u);
    GBT_CHECK(t, rd(b, 0xFF6Au) == 0xC1u);
    GBT_CHECK(t, rd(b, 0xFF6Cu) == 0xFEu);
    GBT_CHECK(t, rd(b, 0xFF70u) == 0xF8u);
    GBT_CHECK(t, rd(b, 0xFF72u) == 0x00u);
    GBT_CHECK(t, rd(b, 0xFF73u) == 0x00u);
    GBT_CHECK(t, rd(b, 0xFF74u) == 0x00u);
    GBT_CHECK(t, rd(b, 0xFF75u) == 0x8Fu);
    GBT_CHECK(t, b->gb->cgb.wram_bank == 1u);
    GBT_CHECK(t, !b->gb->cgb.priority_by_x);
    bench_free(b);

    b = bench_new(GB_MODEL_CGB_E, 0x00u);
    GBT_CHECK(t, rd(b, 0xFF4Du) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF4Fu) == 0xFEu);
    GBT_CHECK(t, rd(b, 0xFF56u) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF68u) == 0xC8u);
    GBT_CHECK(t, rd(b, 0xFF6Au) == 0xD0u);
    GBT_CHECK(t, rd(b, 0xFF6Cu) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF70u) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF72u) == 0x00u);
    GBT_CHECK(t, rd(b, 0xFF74u) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF75u) == 0x8Fu);
    GBT_CHECK(t, b->gb->cgb.priority_by_x);
    bench_free(b);
}

/* A model with no CGB registers reads $FF at each and ignores a write
 * (Pan Docs, "Undocumented registers": CGB only; memory.c:625-745). */
static void test_dmg_has_none(gbt_ctx *t)
{
    static const uint8_t regs[] = {0x4Cu, 0x4Du, 0x4Fu, 0x56u, 0x68u,
                                   0x6Au, 0x6Cu, 0x70u, 0x72u, 0x73u,
                                   0x74u, 0x75u, 0x76u, 0x77u};
    bench *b = bench_new(GB_MODEL_DMG_B, 0x80u);
    size_t i;

    for (i = 0; i < GBT_COUNT(regs); i++) {
        uint16_t addr = (uint16_t)(0xFF00u | regs[i]);

        wr(b, addr, 0x00u);
        GBT_CHECK(t, rd(b, addr) == 0xFFu);
    }
    wr(b, 0xFF70u, 0x03u);
    wr(b, 0xD000u, 0x12u);
    wr(b, 0xFF70u, 0x01u);
    GBT_CHECK(t, rd(b, 0xD000u) == 0x12u);
    GBT_CHECK(t, b->gb->cgb.wram_bank == 1u && b->gb->cgb.vram_bank == 0u);
    bench_free(b);
}

/* VBK (M3; memory.c:1661-1664, read :687): bit 0 picks the VRAM bank the
 * CPU sees at $8000-$9FFF, in CGB mode only; it reads $FE | bank on any
 * CGB. */
static void test_vram_banks(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    wr(b, 0x8000u, 0x11u);
    wr(b, 0x9FFFu, 0x33u);
    wr(b, 0xFF4Fu, 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF4Fu) == 0xFFu);
    GBT_CHECK(t, rd(b, 0x8000u) == 0x00u);
    wr(b, 0x8000u, 0x22u);
    GBT_CHECK(t, b->gb->vram[0x2000u] == 0x22u);
    wr(b, 0xFF4Fu, 0xFEu);
    GBT_CHECK(t, rd(b, 0xFF4Fu) == 0xFEu);
    GBT_CHECK(t, rd(b, 0x8000u) == 0x11u);
    GBT_CHECK(t, rd(b, 0x9FFFu) == 0x33u);
    bench_free(b);

    b = bench_new(GB_MODEL_CGB_E, 0x00u); /* ignored in compatibility */
    wr(b, 0xFF4Fu, 0x01u);
    GBT_CHECK(t, rd(b, 0xFF4Fu) == 0xFEu);
    GBT_CHECK(t, b->gb->cgb.vram_bank == 0u);
    bench_free(b);
}

/* SVBK (M3; memory.c:1690-1699, read :679-684): bits 2-0 pick the WRAM
 * bank at $D000-$DFFF, 0 picking 1, and the register reads the value
 * with bits 7-3 set; $C000-$CFFF is bank 0 always, and the echo at
 * $E000-$FDFF follows both. */
static void test_wram_banks(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    unsigned bank;

    wr(b, 0xC000u, 0xC0u);
    for (bank = 1u; bank < 8u; bank++) {
        wr(b, 0xFF70u, (uint8_t)bank);
        wr(b, 0xD000u, (uint8_t)(0xD0u + bank));
    }
    for (bank = 1u; bank < 8u; bank++) {
        wr(b, 0xFF70u, (uint8_t)bank);
        GBT_CHECK(t, rd(b, 0xFF70u) == (0xF8u | bank));
        GBT_CHECK(t, rd(b, 0xD000u) == 0xD0u + bank);
        GBT_CHECK(t, rd(b, 0xF000u) == 0xD0u + bank);
        GBT_CHECK(t, rd(b, 0xC000u) == 0xC0u);
        GBT_CHECK(t, rd(b, 0xE000u) == 0xC0u);
        GBT_CHECK(t, b->gb->wram[bank * 0x1000u] == 0xD0u + bank);
    }
    wr(b, 0xFF70u, 0x00u); /* 0 picks 1 */
    GBT_CHECK(t, rd(b, 0xFF70u) == 0xF8u);
    GBT_CHECK(t, rd(b, 0xD000u) == 0xD1u);
    wr(b, 0xFF70u, 0xFDu); /* bits 7-3 are not a bank */
    GBT_CHECK(t, rd(b, 0xD000u) == 0xD5u);
    bench_free(b);

    b = bench_new(GB_MODEL_CGB_E, 0x00u); /* ignored in compatibility */
    wr(b, 0xFF70u, 0x05u);
    GBT_CHECK(t, b->gb->cgb.wram_bank == 1u);
    bench_free(b);

    /* but live while the boot ROM is mapped (memory.c:1649-1657) */
    b = bench_boot(GB_MODEL_CGB_E, 0x00u, GB_CGB_BOOT_ROM_SIZE);
    wr(b, 0xFF4Cu, 0x04u);
    wr(b, 0xFF70u, 0x05u);
    GBT_CHECK(t, !gb_cgb_mode(b->gb) && b->gb->cgb.wram_bank == 5u);
    bench_free(b);
}

/* The boot ROM (D9; SameBoy read_rom(), memory.c:270-285; Pan Docs,
 * "Boot ROM"): the CGB's is 2,304 bytes, at $0000-$00FF and $0200-$08FF,
 * the cartridge's header showing through at $0100-$01FF; a DMG's is 256.
 * A boot ROM of the other size is refused. Writing $FF50 unmaps it. */
static void test_boot_rom(gbt_ctx *t)
{
    static uint8_t image[GB_CGB_BOOT_ROM_SIZE];
    bench *b = bench_boot(GB_MODEL_CGB_E, 0x80u, GB_CGB_BOOT_ROM_SIZE);

    GBT_CHECK(t, gb_load_boot_rom(b->gb, image, GB_DMG_BOOT_ROM_SIZE)
                     == GB_ERR_BAD_ROM);
    GBT_CHECK(t, rd(b, 0x0000u) == b->boot[0]);
    GBT_CHECK(t, rd(b, 0x00FFu) == b->boot[0xFF]);
    GBT_CHECK(t, rd(b, 0x0143u) == 0x80u);
    GBT_CHECK(t, rd(b, 0x0200u) == b->boot[0x200]);
    GBT_CHECK(t, rd(b, 0x08FFu) == b->boot[0x8FF]);
    GBT_CHECK(t, rd(b, 0x0900u) == b->rom[0x900]);
    wr(b, 0xFF50u, 0x01u);
    GBT_CHECK(t, rd(b, 0x0000u) == b->rom[0]);
    GBT_CHECK(t, rd(b, 0x0200u) == b->rom[0x200]);
    bench_free(b);

    b = bench_new(GB_MODEL_DMG_B, 0x00u);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, image, GB_CGB_BOOT_ROM_SIZE)
                     == GB_ERR_BAD_ROM);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, image, GB_DMG_BOOT_ROM_SIZE) == GB_OK);
    bench_free(b);
}

/* KEY0 (D7; memory.c:1629-1639): the boot ROM runs in CGB mode and picks
 * the mode by writing KEY0 while it is mapped, cgb_mode = !(KEY0 & $0C);
 * once $FF50 unmaps it, KEY0 is locked. */
static void test_key0(gbt_ctx *t)
{
    bench *b = bench_boot(GB_MODEL_CGB_E, 0x00u, GB_CGB_BOOT_ROM_SIZE);

    GBT_CHECK(t, gb_cgb_mode(b->gb)); /* power-on: CGB mode */
    wr(b, 0xFF4Cu, 0x04u);
    GBT_CHECK(t, !gb_cgb_mode(b->gb));
    GBT_CHECK(t, rd(b, 0xFF4Du) == 0xFFu);
    wr(b, 0xFF4Cu, 0x08u);
    GBT_CHECK(t, !gb_cgb_mode(b->gb));
    wr(b, 0xFF4Cu, 0x80u);
    GBT_CHECK(t, gb_cgb_mode(b->gb));
    GBT_CHECK(t, rd(b, 0xFF4Cu) == 0xFFu);
    wr(b, 0xFF50u, 0x01u);
    wr(b, 0xFF4Cu, 0x04u);
    GBT_CHECK(t, gb_cgb_mode(b->gb));
    bench_free(b);
}

/* KEY1 (M8; memory.c:1700-1702, read :655): in CGB mode bit 0 arms the
 * switch and bits 6-1 read 1; bit 7, the speed, and the switch itself
 * come with step 12. */
static void test_key1(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    wr(b, 0xFF4Du, 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF4Du) == 0x7Fu);
    wr(b, 0xFF4Du, 0xFEu);
    GBT_CHECK(t, rd(b, 0xFF4Du) == 0x7Eu);
    bench_free(b);
}

/* OPRI (M4; memory.c:1440-1456): while the boot ROM is mapped, or with
 * KEY0 bit 3 set, a write sets the objects' priority at once (bit 0: by
 * X); afterwards, in CGB mode, it is a latch the PPU never reads. */
static void test_opri(gbt_ctx *t)
{
    bench *b = bench_boot(GB_MODEL_CGB_E, 0x80u, GB_CGB_BOOT_ROM_SIZE);

    GBT_CHECK(t, !b->gb->cgb.priority_by_x); /* power-on: by OAM index */
    wr(b, 0xFF6Cu, 0x01u);
    GBT_CHECK(t, b->gb->cgb.priority_by_x && rd(b, 0xFF6Cu) == 0xFFu);
    wr(b, 0xFF6Cu, 0x00u);
    wr(b, 0xFF50u, 0x01u);
    wr(b, 0xFF6Cu, 0x01u);
    GBT_CHECK(t, rd(b, 0xFF6Cu) == 0xFFu);
    GBT_CHECK(t, !b->gb->cgb.priority_by_x);
    bench_free(b);

    b = bench_boot(GB_MODEL_CGB_E, 0x00u, GB_CGB_BOOT_ROM_SIZE);
    wr(b, 0xFF4Cu, 0x08u); /* bit 3 keeps it live */
    wr(b, 0xFF50u, 0x01u);
    wr(b, 0xFF6Cu, 0x01u);
    GBT_CHECK(t, b->gb->cgb.priority_by_x);
    wr(b, 0xFF6Cu, 0x00u);
    GBT_CHECK(t, !b->gb->cgb.priority_by_x);
    bench_free(b);

    b = bench_new(GB_MODEL_CGB_E, 0x00u); /* KEY0 $04: a dead latch */
    wr(b, 0xFF6Cu, 0x00u);
    GBT_CHECK(t, b->gb->cgb.priority_by_x && rd(b, 0xFF6Cu) == 0xFFu);
    bench_free(b);
}

/* RP (memory.c:1765-1775, read :718-732): bits 7-6 and 0 as written,
 * bits 5 and 3-1 read 1 (no light reaches the receiver; phase 20), bit 4
 * reads 0 on the CGB-E and 1 on every other model (:725-727); CGB mode
 * only. The AGB has no infrared port, and reads as the CGB-D with no light
 * (docs/research/phase-16.md, M4; the GBA SP's dump of AntonioND's
 * misc_rw_registers_gbc_mode). */
static void test_rp(gbt_ctx *t)
{
    static const gb_model bit4[] = {GB_MODEL_CGB_D, GB_MODEL_AGB_A};
    size_t m;
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    wr(b, 0xFF56u, 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF56u) == 0xEFu);
    wr(b, 0xFF56u, 0x00u);
    GBT_CHECK(t, rd(b, 0xFF56u) == 0x2Eu);
    bench_free(b);
    for (m = 0; m < GBT_COUNT(bit4); m++) {
        b = bench_new(bit4[m], 0x80u);
        wr(b, 0xFF56u, 0xFFu);
        GBT_CHECK(t, rd(b, 0xFF56u) == 0xFFu);
        wr(b, 0xFF56u, 0x00u);
        GBT_CHECK(t, rd(b, 0xFF56u) == 0x3Eu);
        bench_free(b);
        b = bench_new(bit4[m], 0x00u); /* compatibility mode */
        GBT_CHECK(t, rd(b, 0xFF56u) == 0xFFu);
        bench_free(b);
    }
}

/* $FF72-$FF75 (M4; Pan Docs, "Undocumented registers"; memory.c:696-
 * 710): $FF72 and $FF73 read as written, $FF74 too in CGB mode, $FF75
 * only bits 6-4 with the others reading 1. */
static void test_undocumented(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    wr(b, 0xFF72u, 0x5Au);
    wr(b, 0xFF73u, 0xA5u);
    wr(b, 0xFF74u, 0x3Cu);
    wr(b, 0xFF75u, 0x00u);
    GBT_CHECK(t, rd(b, 0xFF72u) == 0x5Au);
    GBT_CHECK(t, rd(b, 0xFF73u) == 0xA5u);
    GBT_CHECK(t, rd(b, 0xFF74u) == 0x3Cu);
    GBT_CHECK(t, rd(b, 0xFF75u) == 0x8Fu);
    wr(b, 0xFF75u, 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF75u) == 0xFFu);
    { /* only bits 6-4 are kept: a state holds nothing else (state_cgb.c) */
        size_t size = gb_state_size(b->gb);
        uint8_t *s = malloc(size);

        if (s == NULL)
            abort();
        GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
        GBT_CHECK(t, gb_load_state(b->gb, s, size) == GB_OK);
        GBT_CHECK(t, b->gb->cgb.ff75 == 0x70u);
        free(s);
    }
    bench_free(b);

    b = bench_new(GB_MODEL_CGB_E, 0x00u);
    wr(b, 0xFF72u, 0x5Au);
    wr(b, 0xFF74u, 0x3Cu);
    GBT_CHECK(t, rd(b, 0xFF72u) == 0x5Au);
    GBT_CHECK(t, rd(b, 0xFF74u) == 0xFFu);
    bench_free(b);
}

/* BGPI and OBPI (M5, whose palettes are step 4's): bits 7 and 5-0 as
 * written, bit 6 reading 1, on any CGB (memory.c:714-722). */
static void test_palette_indexes(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x00u);

    wr(b, 0xFF68u, 0x3Fu);
    wr(b, 0xFF6Au, 0x80u);
    GBT_CHECK(t, rd(b, 0xFF68u) == 0x7Fu);
    GBT_CHECK(t, rd(b, 0xFF6Au) == 0xC0u);
    bench_free(b);
}

/* PCM12 and PCM34 (memory.c:637-646): each channel's current digital
 * output, 0 while it is off, on any CGB; $FF on any other model. */
static void test_pcm(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    GBT_CHECK(t, rd(b, 0xFF76u) == 0x00u);
    GBT_CHECK(t, rd(b, 0xFF77u) == 0x00u);
    b->gb->apu.active[1] = 1u;
    b->gb->apu.samples[1] = 0x0Fu;
    GBT_CHECK(t, rd(b, 0xFF76u) == 0xF0u);
    GBT_CHECK(t, rd(b, 0xFF77u) == 0x00u);
    b->gb->apu.active[0] = 0u; /* off: reads 0 whatever it holds */
    b->gb->apu.samples[0] = 0x05u;
    b->gb->apu.active[2] = 1u;
    b->gb->apu.samples[2] = 0x03u;
    b->gb->apu.active[3] = 1u;
    b->gb->apu.samples[3] = 0x0Au;
    GBT_CHECK(t, rd(b, 0xFF76u) == 0xF0u);
    GBT_CHECK(t, rd(b, 0xFF77u) == 0xA3u); /* CH3 low, CH4 high */
    b->gb->apu.active[3] = 0u;
    GBT_CHECK(t, rd(b, 0xFF77u) == 0x03u);
    bench_free(b);
}

/* OAM DMA reads its source through the banks VBK and SVBK pick
 * (SameBoy GB_dma_run(), memory.c:1879-1910, reads with GB_read_memory):
 * from $8000 with VBK 1, from $D000 with SVBK 3. The DMA runs alone, the
 * CPU stopped: the CGB's own bus for WRAM, which spares a CPU fetch from
 * ROM the DMA's conflict (bus_for_addr(), memory.c:15-27), comes with
 * step 9 (M10). */
static void test_oam_dma_banks(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    size_t i;
    unsigned wrong = 0u;

    for (i = 0; i < 0xA0u; i++) {
        b->gb->vram[i] = 0x11u;
        b->gb->vram[0x2000u + i] = (uint8_t)(i ^ 0x5Au);
        b->gb->wram[0x1000u + i] = 0x22u;
        b->gb->wram[0x3000u + i] = (uint8_t)(i ^ 0xA5u);
    }
    wr(b, 0xFF4Fu, 0x01u);
    wr(b, 0xFF46u, 0x80u);
    gb_dma_advance(b->gb, 4u * 162u);
    GBT_CHECK(t, !gb_dma_active(b->gb));
    for (i = 0; i < 0xA0u; i++)
        wrong += b->gb->oam[i] != (uint8_t)(i ^ 0x5Au);
    GBT_CHECK(t, wrong == 0u);
    wrong = 0u;
    wr(b, 0xFF70u, 0x03u);
    wr(b, 0xFF46u, 0xD0u);
    gb_dma_advance(b->gb, 4u * 162u);
    for (i = 0; i < 0xA0u; i++)
        wrong += b->gb->oam[i] != (uint8_t)(i ^ 0xA5u);
    GBT_CHECK(t, wrong == 0u);
    bench_free(b);
}

/* A state's mode is KEY0's, never its own (memory.c:1633-1638): one
 * whose mode byte disagrees with KEY0 is refused (review of PR #263,
 * N2). */
static void test_state_mode(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    size_t size = gb_state_size(b->gb);
    uint8_t *s = malloc(size);

    if (s == NULL)
        abort();
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(b->gb, s, size) == GB_OK);
    b->gb->cgb.mode = 0u;
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(b->gb, s, size) != GB_OK);
    b->gb->cgb.mode = 1u;
    b->gb->cgb.key0 = 0x84u;
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(b->gb, s, size) != GB_OK);
    b->gb->cgb.mode = 0u;
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(b->gb, s, size) == GB_OK);
    free(s);
    bench_free(b);
}

/* A header flag with bit 7 and bit 2 or 3 set ($84, $88) takes the boot
 * ROM's CGB path, then leaves CGB mode as it writes KEY0 (memory.c:1633-
 * 1638): the handoff's registers, time and place are the CGB path's (DE
 * $FF56, HL $000D, DIV $1E, LY 144, JOYP $CF, BGPI $C0, OBPI $C1, OPRI
 * $FE), and only the registers CGB mode gates read $FF (KEY1, RP, SVBK,
 * $FF74). Read off SameBoy's GB_MODEL_CGB_E
 * after cgbE_boot.bin at the $0100 fetch on such a header, licensee $00
 * (review of PR #263, S1). */
static void test_flag_84(gbt_ctx *t)
{
    static const uint8_t flags[] = {0x84u, 0x88u};
    /* $FF00-$FF0F, $FF40-$FF4F, $FF60-$FF6F, $FF70-$FF7F */
    static const uint8_t io[4][16] = {
        {0xCF, 0x00, 0x7E, 0xFF, 0x1E, 0x00, 0x00, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF,
         0xFF, 0xFF, 0xFF, 0xE1},
        {0x91, 0x81, 0x00, 0x00, 0x90, 0x00, 0x00, 0xFC, 0x00, 0x00, 0x00, 0x00,
         0xFF, 0xFF, 0xFF, 0xFE},
        {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xC0, 0xFF, 0xC1, 0xFF,
         0xFE, 0xFF, 0xFF, 0xFF},
        {0xFF, 0xFF, 0x00, 0x00, 0xFF, 0x8F, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
         0xFF, 0xFF, 0xFF, 0xFF}};
    static const uint16_t rows[4] = {0xFF00u, 0xFF40u, 0xFF60u, 0xFF70u};
    size_t f, r, i;

    for (f = 0; f < GBT_COUNT(flags); f++) {
        bench *b = bench_new(GB_MODEL_CGB_E, flags[f]);
        const gb_cpu *c = &b->gb->cpu;

        GBT_CHECK(t, !gb_cgb_mode(b->gb));
        GBT_CHECK(t, c->a == 0x11u && c->f == 0x80u && c->b == 0x00u
                         && c->c == 0x00u && c->d == 0xFFu && c->e == 0x56u
                         && c->h == 0x00u && c->l == 0x0Du);
        for (r = 0; r < 4u; r++)
            for (i = 0; i < 16u; i++)
                GBT_CHECK(t, rd(b, (uint16_t)(rows[r] + i)) == io[r][i]);
        GBT_CHECK(t, !b->gb->cgb.priority_by_x);
        /* the APU's counters too: the CGB path's (post-boot-cgbe-cgb.txt) */
        GBT_CHECK(t, b->gb->apu.div_divider == 0x38u
                         && b->gb->apu.square[0].countdown == 0x49u
                         && b->gb->apu.noise.alignment == 0x16u);
        bench_free(b);
    }
}

/* $FEA0-$FEFF on the CGB-E (M3; GB_read_oam(), memory.c:520-528) and the
 * AGB (phase-16.md, M4; the GBA's and the SP's dumps of AntonioND's
 * oam_echo_ram_*): reads the address's high nibble in both halves; the
 * other revisions' RAM there comes with steps 16 to 18. */
static void check_oam_tail(gbt_ctx *t, gb_model model)
{
    bench *b = bench_new(model, 0x80u);

    GBT_CHECK(t, rd(b, 0xFEA0u) == 0xAAu);
    GBT_CHECK(t, rd(b, 0xFEA5u) == 0xAAu);
    GBT_CHECK(t, rd(b, 0xFEB3u) == 0xBBu);
    GBT_CHECK(t, rd(b, 0xFEFFu) == 0xFFu);
    { /* a write is stored below $FEA0 and dropped from it on */
        uint8_t before[sizeof b->gb->oam];

        wr(b, 0xFE10u, 0x5Au);
        GBT_CHECK(t, b->gb->oam[0x10] == 0x5Au);
        memcpy(before, b->gb->oam, sizeof before);
        wr(b, 0xFEA0u, 0x77u);
        wr(b, 0xFEC5u, 0x77u);
        GBT_CHECK(t, memcmp(before, b->gb->oam, sizeof before) == 0);
        GBT_CHECK(t, rd(b, 0xFEA0u) == 0xAAu);
    }
    bench_free(b);

    { /* the same through the CPU, whose OAM writes take the edge-row path
       * (gb_oam_bug_edge_write): LD A,$5A; LD ($FE10),A; LD ($FEA0),A;
       * JR -2, in VBlank */
        static const uint8_t code[] = {0x3E, 0x5A, 0xEA, 0x10, 0xFE,
                                       0xEA, 0xA0, 0xFE, 0x18, 0xFE};
        uint8_t before[sizeof b->gb->oam];
        size_t i;
        unsigned changed = 0u;

        b = bench_new(model, 0x80u);
        memcpy(b->rom + 0x0100u, code, sizeof code);
        for (i = 0; i < sizeof before; i++)
            b->gb->oam[i] = before[i] = (uint8_t)(i * 37u + 11u);
        (void)gb_run_frame(b->gb);
        for (i = 0; i < sizeof before; i++)
            changed += i != 0x10u && b->gb->oam[i] != before[i];
        GBT_CHECK(t, b->gb->oam[0x10] == 0x5Au && changed == 0u);
        bench_free(b);
    }
}

static void test_oam_tail(gbt_ctx *t)
{
    check_oam_tail(t, GB_MODEL_CGB_E);
    check_oam_tail(t, GB_MODEL_AGB_A);
}

/* $FEA0-$FEFF on the CGB-D (GB_read_oam(), write_oam(), memory.c:513-517,
 * :1340-1345): 96 bytes of RAM where $FEA0-$FEBF are 32 bytes of their
 * own and each address from $FEC0 on reaches the byte at $FEF0 plus its
 * low nibble; nothing past $FEA0 reaches OAM, and the PPU's OAM locks
 * block it as they block OAM (read_high_memory, :547-561). */
static void test_oam_tail_d(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_D, 0x80u);
    uint8_t before[sizeof b->gb->oam];
    unsigned i;

    memcpy(before, b->gb->oam, sizeof before);
    for (i = 0xA0u; i < 0xC0u; i++)
        wr(b, (uint16_t)(0xFE00u + i), (uint8_t)i);
    for (i = 0xA0u; i < 0xC0u; i++)
        GBT_CHECK(t, rd(b, (uint16_t)(0xFE00u + i)) == i);
    wr(b, 0xFEC5u, 0x5Cu);
    GBT_CHECK(t, rd(b, 0xFED5u) == 0x5Cu && rd(b, 0xFEF5u) == 0x5Cu);
    wr(b, 0xFEE7u, 0x7Eu);
    GBT_CHECK(t, rd(b, 0xFEC7u) == 0x7Eu && rd(b, 0xFEA7u) == 0xA7u);
    GBT_CHECK(t, memcmp(before, b->gb->oam, sizeof before) == 0);
    /* An OAM DMA drops the CPU's writes here and reads give $FF, as at
     * $FE00-$FE9F (write_high_memory, memory.c:1380-1383; review of PR
     * #294, B1). */
    wr(b, 0xFF46u, 0xC0u);
    gb_dma_advance(b->gb, 8u);
    GBT_CHECK(t, gb_dma_active(b->gb));
    wr(b, 0xFEA0u, 0x33u);
    wr(b, 0xFEC5u, 0x44u);
    GBT_CHECK(t, rd(b, 0xFEA0u) == 0xFFu);
    gb_dma_advance(b->gb, 4u * 162u);
    GBT_CHECK(t, !gb_dma_active(b->gb));
    GBT_CHECK(t, rd(b, 0xFEA0u) == 0xA0u && rd(b, 0xFEC5u) == 0x5Cu);
    while (gb_ppu_locks(b->gb) != (GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE))
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK); /* mode 2 or 3 */
    wr(b, 0xFEA0u, 0x11u);
    GBT_CHECK(t, rd(b, 0xFEA0u) == 0xFFu);
    while (gb_ppu_locks(b->gb) != 0u)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK); /* mode 0 */
    GBT_CHECK(t, rd(b, 0xFEA0u) == 0xA0u);
    bench_free(b);
}

/* $FEA0-$FEFF on the CGB-C's family: the same RAM, with address bits 3
 * and 4 ignored, so the 96 bytes hold 24 (GB_read_oam, write_oam,
 * memory.c:520-524, :1343-1348; docs/research/phase-15.md, step 17). */
static void test_oam_tail_c(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_C, 0x80u);
    uint8_t before[sizeof b->gb->oam];
    unsigned i;

    memcpy(before, b->gb->oam, sizeof before);
    for (i = 0xA0u; i < 0x100u; i++)
        wr(b, (uint16_t)(0xFE00u + i), (uint8_t)i);
    for (i = 0xA0u; i < 0x100u; i++) {
        uint8_t last = (uint8_t)((i & ~0x18u) | 0x18u); /* written last */

        GBT_CHECK(t, rd(b, (uint16_t)(0xFE00u + i)) == last);
    }
    wr(b, 0xFEA1u, 0x5Cu);
    GBT_CHECK(t, rd(b, 0xFEB9u) == 0x5Cu && rd(b, 0xFEA9u) == 0x5Cu);
    GBT_CHECK(t, rd(b, 0xFEC1u) == 0xD9u);
    GBT_CHECK(t, memcmp(before, b->gb->oam, sizeof before) == 0);
    bench_free(b);
}

/* The same RAM written by the CPU, which takes OAM's write path
 * (SameBoy write_high_memory(), memory.c:1374-1388, write_oam()): the
 * D and older keep a byte a program stores, the E and the AGB do not. */
static void test_oam_tail_cpu_write(gbt_ctx *t)
{
    /* LD A,$5A; LD ($FEA0),A; LD ($FEC1),A; LD A,$A5; LD ($FEB9),A;
     * JR -2 */
    static const uint8_t code[] = {0x3E, 0x5A, 0xEA, 0xA0, 0xFE,
                                   0xEA, 0xC1, 0xFE, 0x3E, 0xA5,
                                   0xEA, 0xB9, 0xFE, 0x18, 0xFE};
    static const gb_model models[] = {
        GB_MODEL_CGB_D, GB_MODEL_CGB_C, GB_MODEL_CGB_B, GB_MODEL_CGB_A,
        GB_MODEL_CGB_0, GB_MODEL_CGB_E, GB_MODEL_AGB_A};
    size_t m, i;

    for (m = 0; m < GBT_COUNT(models); m++) {
        bench *b = bench_new(models[m], 0x80u);
        const uint8_t *ram = b->gb->cgb.fea0;
        int e = models[m] == GB_MODEL_CGB_E || models[m] == GB_MODEL_AGB_A;
        int d = models[m] == GB_MODEL_CGB_D;

        wr(b, 0xFF40u, 0x00u); /* LCD off: no lock */
        memset(b->gb->cgb.fea0, 0x11, sizeof b->gb->cgb.fea0);
        memcpy(b->rom + 0x0100u, code, sizeof code);
        for (i = 0; i < 8u; i++)
            (void)gb_step(b->gb);
        GBT_CHECK(t, ram[0x00] == (e ? 0x11u : 0x5Au));
        GBT_CHECK(t, ram[d ? 0x51 : 0x21] == (e ? 0x11u : 0x5Au));
        GBT_CHECK(t, ram[d ? 0x19 : 0x01] == (e ? 0x11u : 0xA5u));
        bench_free(b);
    }
}

/* No OAM corruption bug on a CGB (M1; SameBoy GB_trigger_oam_bug() and
 * GB_trigger_oam_bug_read() return on GB_is_cgb(), memory.c:95, :198):
 * a frame of INC HL and DEC HL with HL at $FE00, and of reads and writes
 * there, corrupts the DMG-B's OAM in every mode 2 and leaves the CGB-E's
 * as written, but for the bytes the writes store. */
static void test_no_oam_bug(gbt_ctx *t)
{
    /* LD HL,$FE00; loop: INC HL; DEC HL; LD A,(HL); LD (HL),A; JR loop */
    static const uint8_t code[] = {0x21, 0x00, 0xFE, 0x23, 0x2B,
                                   0x7E, 0x77, 0x18, 0xFA};
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_CGB_E};
    size_t m, i;

    for (m = 0; m < GBT_COUNT(models); m++) {
        bench *b = bench_new(models[m], 0x80u);
        unsigned changed = 0u;

        memcpy(b->rom + 0x0100u, code, sizeof code);
        for (i = 0; i < sizeof b->gb->oam; i++)
            b->gb->oam[i] = (uint8_t)(i * 37u + 11u);
        (void)gb_run_frame(b->gb);
        (void)gb_run_frame(b->gb);
        for (i = 1; i < sizeof b->gb->oam; i++) /* $FE00 is rewritten */
            changed += b->gb->oam[i] != (uint8_t)(i * 37u + 11u);
        GBT_CHECK(t, (changed != 0u) == (models[m] == GB_MODEL_DMG_B));
        bench_free(b);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"predicates", test_predicates},
        {"after_the_handoff", test_after_the_handoff},
        {"dmg_has_none", test_dmg_has_none},
        {"vram_banks", test_vram_banks},
        {"wram_banks", test_wram_banks},
        {"boot_rom", test_boot_rom},
        {"key0", test_key0},
        {"key1", test_key1},
        {"opri", test_opri},
        {"rp", test_rp},
        {"undocumented", test_undocumented},
        {"palette_indexes", test_palette_indexes},
        {"pcm", test_pcm},
        {"oam_dma_banks", test_oam_dma_banks},
        {"flag_84", test_flag_84},
        {"state_mode", test_state_mode},
        {"oam_tail", test_oam_tail},
        {"oam_tail_c", test_oam_tail_c},
        {"oam_tail_d", test_oam_tail_d},
        {"oam_tail_cpu_write", test_oam_tail_cpu_write},
        {"no_oam_bug", test_no_oam_bug},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

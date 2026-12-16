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

/* M1, D5: the model is a CGB on the five CGB models alone; CGB mode is
 * the header's flag's bit 7 after the handoff (Pan Docs, "CGB flag"), and
 * 0 on every other model. */
static void test_predicates(gbt_ctx *t)
{
    static const gb_model dmgs[] = {GB_MODEL_DMG_0, GB_MODEL_DMG_B,
                                    GB_MODEL_DMG_C, GB_MODEL_MGB,
                                    GB_MODEL_SGB,   GB_MODEL_SGB2};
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
    bench_free(b);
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
}

/* RP (memory.c:1765-1775, read :665-672): bits 7-6 and 0 as written,
 * bits 5 and 3-1 read 1 (no light reaches the receiver; phase 20), bit 4
 * reads 0 on the CGB-E; CGB mode only. */
static void test_rp(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    wr(b, 0xFF56u, 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF56u) == 0xEFu);
    wr(b, 0xFF56u, 0x00u);
    GBT_CHECK(t, rd(b, 0xFF56u) == 0x2Eu);
    bench_free(b);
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
    bench_free(b);
}

/* $FEA0-$FEFF on the CGB-E (M3; GB_read_oam(), memory.c:520-528): reads
 * the address's high nibble in both halves; the other revisions' RAM
 * there comes with steps 16 to 18. */
static void test_oam_tail(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    GBT_CHECK(t, rd(b, 0xFEA0u) == 0xAAu);
    GBT_CHECK(t, rd(b, 0xFEA5u) == 0xAAu);
    GBT_CHECK(t, rd(b, 0xFEB3u) == 0xBBu);
    GBT_CHECK(t, rd(b, 0xFEFFu) == 0xFFu);
    bench_free(b);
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
        {"oam_tail", test_oam_tail},
        {"no_oam_bug", test_no_oam_bug},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

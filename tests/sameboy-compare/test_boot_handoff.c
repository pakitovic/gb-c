/*
 * gb-c with the official DMG boot ROM against gb-c without it, at the
 * $0100 handoff (docs/research/phase-4.md, M11, D9).
 *
 * Without a boot ROM, gb_reset() sets each unit to the state the boot ROM
 * hands over, the PPU's position in the frame included (D9). With one, the
 * core powers on at $0000 and runs it. Both must reach the opcode fetch at
 * $0100 in the same state: every CPU register, IME, IF, IE, the timer, the
 * serial port and every PPU field the hardware has, so LY, STAT and the
 * STAT line stay coherent after the handoff, not only at it. That the
 * boot ROM path itself matches SameBoy instruction by instruction is the
 * sameboy_compare_dmg_boot_rom_* gate tests'.
 *
 * Not compared: the clock count (it counts from gb_reset()), the frame
 * bookkeeping for gb_run_frame(), and the RAM the boot ROM writes (VRAM,
 * the stack below $FFFE), which the core does not reproduce (D9).
 *
 * Run once per model that has a boot ROM of its own, with that boot ROM
 * (docs/research/phase-12.md, D20): for the DMG-0, whose post-boot state
 * is gb-c's own, this is the test that ties gb_reset() to the boot ROM.
 *
 * The SGB's and the SGB2's boot ROM hands over at one of eight times, by
 * the header it sends first, and leaves its packets in WRAM (gb.c,
 * sgb_boot_packets(); docs/research/phase-13.md, D5): on those models a
 * third case runs a header for each of the eight, and WRAM is compared.
 *
 * Needs the boot ROM: exits 77 (skipped) without it.
 */
#include "core.h"
#include "gbt.h"
#include "model.h"
#include "post_boot_fields.h"
#include "rom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXIT_SKIPPED 77

static const char *boot_path;
static gb_model model;
static uint8_t boot_rom[GB_DMG_BOOT_ROM_SIZE];

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[GBSC_ROM_SIZE];
    int at_handoff;
} bench;

static void on_instruction(void *user, uint16_t pc, uint8_t opcode)
{
    bench *b = user;

    (void)opcode;
    if (pc == 0x0100u)
        b->at_handoff = 1;
}

/* A core on a synthetic ROM, with or without the boot ROM, at the $0100
 * handoff: right after gb_reset() without it; with it, after the gb_step()
 * whose instruction callback reports $0100, so the opcode there (NOP in
 * the synthetic ROMs, rom.h) has run. */
/* In place of a licensee byte: every byte the SGB's boot ROM sends set to
 * $FF, but for the cartridge's type and sizes, which the loader reads. */
#define HEADER_FULL 0x100u

static bench *bench_at_handoff(gbsc_rom_kind kind, unsigned licensee,
                               int with_boot_rom)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    gbsc_make_rom(b->rom, kind);
    /* The licensee code's first byte, which no DMG boot ROM reads (it
     * is outside the checksum) and the SGB's sends. */
    b->rom[0x0144] = (uint8_t)licensee;
    if (licensee == HEADER_FULL) {
        memset(&b->rom[0x0104], 0xFF, 0x0147u - 0x0104u);
        memset(&b->rom[0x014A], 0xFF, 0x0150u - 0x014Au);
    }
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK
        || (with_boot_rom
            && gb_load_boot_rom(b->gb, boot_rom, sizeof boot_rom) != GB_OK))
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.instruction = on_instruction;
    gb_set_callbacks(b->gb, &cb);
    gb_reset(b->gb);
    while (with_boot_rom && !b->at_handoff)
        gb_step(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

#define SAME(t, field)                                                         \
    do {                                                                       \
        if (!GBT_CHECK(t, booted->field == reset->field))                      \
            fprintf(stderr, "  %s: boot ROM %ld, reset %ld\n", #field,         \
                    (long)booted->field, (long)reset->field);                  \
    } while (0)

static int is_sgb(void)
{
    return model == GB_MODEL_SGB_NTSC || model == GB_MODEL_SGB_PAL
           || model == GB_MODEL_SGB2;
}

/* Returns the boot ROM path's clock count at the handoff. */
static uint64_t check_handoff_header(gbt_ctx *t, gbsc_rom_kind kind,
                                     unsigned licensee)
{
    bench *with = bench_at_handoff(kind, licensee, 1);
    bench *without = bench_at_handoff(kind, licensee, 0);
    const gb_core_t *booted = with->gb;
    const gb_core_t *reset = without->gb;
    uint64_t clocks = gb_clock_count(booted);

    /* The boot ROM path has run the NOP at $0100; the reset path runs it
     * too, so both stand at $0101 with every clock handed out. The boot
     * ROM path's clock count is SameBoy's CY at $0100, the end of that
     * fetch (tests/sameboy-compare/post-boot-dmg-*.txt), and for the
     * DMG-0 gb-c's own (post-boot-dmg0.txt). The SGB's is one of eight,
     * 4 clocks apart, from SameBoy's earliest (post-boot-sgb-*.txt). */
    gb_step(without->gb);
    if (is_sgb())
        GBT_CHECK(t, clocks >= 1955904u && clocks <= 1955932u
                         && clocks % 4u == 0u);
    else
        GBT_CHECK(t,
                  clocks == (model == GB_MODEL_DMG_0 ? 24844332u : 23440328u));
    GBT_CHECK(t, gb_clock_count(reset) == 4u);
    /* The packets the SGB's boot ROM built at $C000, and the rest of
     * WRAM, which no boot ROM of an SGB writes. */
    if (is_sgb())
        GBT_CHECK(t,
                  memcmp(booted->wram, reset->wram, sizeof booted->wram) == 0);

    SAME(t, cpu.a);
    SAME(t, cpu.f);
    SAME(t, cpu.b);
    SAME(t, cpu.c);
    SAME(t, cpu.d);
    SAME(t, cpu.e);
    SAME(t, cpu.h);
    SAME(t, cpu.l);
    SAME(t, cpu.sp);
    SAME(t, cpu.pc);
    SAME(t, cpu.ime);
    SAME(t, ie);
    SAME(t, iflag);
    SAME(t, boot_rom_mapped);
    SAME(t, timer.counter);
    SAME(t, timer.tima);
    SAME(t, timer.tma);
    SAME(t, timer.tac);
    SAME(t, timer.input);
    SAME(t, timer.reload);
    SAME(t, serial.sb);
    SAME(t, serial.sc);
    SAME(t, serial.clock);
    SAME(t, serial.count);
    SAME(t, ppu.lcdc);
    SAME(t, ppu.stat);
    SAME(t, ppu.scy);
    SAME(t, ppu.scx);
    SAME(t, ppu.ly);
    SAME(t, ppu.lyc);
    SAME(t, ppu.bgp);
    SAME(t, ppu.obp0);
    SAME(t, ppu.obp1);
    SAME(t, ppu.wy);
    SAME(t, ppu.wx);
    SAME(t, ppu.line);
    SAME(t, ppu.dot);
    SAME(t, ppu.mode);
    SAME(t, ppu.first_line);
    SAME(t, ppu.ly_cmp);
    SAME(t, ppu.ly_cmp_valid);
    SAME(t, ppu.lyc_flag);
    SAME(t, ppu.lyc_line);
    SAME(t, ppu.irq_mode);
    SAME(t, ppu.stat_line);
    SAME(t, ppu.wy_triggered);
    SAME(t, ppu.frame_hidden);
    SAME(t, ppu.lcd_line); /* an SGB's count of lines (phase-13.md, D30) */
    SAME(t, ppu.window_y);
    /* The units the MGB's step changes (its JOYP selection delay, its
     * wave RAM), pinned before it (review of PR #174, S1), and the
     * external bus and the OAM DMA's register beside them. */
    SAME(t, ext_bus);
    SAME(t, joypad.select);
    SAME(t, joypad.wired);
    SAME(t, joypad.delay);
    SAME(t, joypad.lines);
    SAME(t, joypad.filter);
    SAME(t, dma.reg);
    SAME(t, dma.phase);
    GBT_CHECK(t,
              memcmp(booted->apu.regs, reset->apu.regs, sizeof booted->apu.regs)
                  == 0);
    {
        unsigned have[APU_FIELDS], want[APU_FIELDS];
        unsigned i;

        apu_fields(booted, want);
        apu_fields(reset, have);
        for (i = 0; i < APU_FIELDS; i++)
            if (!GBT_CHECK(t, have[i] == want[i]))
                fprintf(stderr, "  APU %s: boot ROM %X, reset %X\n",
                        apu_names[i], want[i], have[i]);
    }
    bench_free(with);
    bench_free(without);
    return clocks;
}

static void check_handoff(gbt_ctx *t, gbsc_rom_kind kind)
{
    (void)check_handoff_header(t, kind, 0u);
}

static void test_checksum_zero(gbt_ctx *t)
{
    check_handoff(t, GBSC_ROM_CHECKSUM_ZERO);
}

static void test_checksum_nonzero(gbt_ctx *t)
{
    check_handoff(t, GBSC_ROM_CHECKSUM_NONZERO);
}

/* Eight headers, each with another count modulo 8 of 1 bits in the six
 * packets the SGB's boot ROM builds of it, and so another of its eight
 * handoffs: every one is reached once, and gb_reset() stands in each
 * (gb.c, sgb_boot_packets()). The byte moved is counted twice, in its
 * packet and in that packet's sum, so the values are not one bit apart:
 * they are the lowest that reach each handoff, 0 to 28 clocks late in
 * this order. */
static void test_sgb_header_bits(gbt_ctx *t)
{
    static const uint8_t licensees[] = {0x01u, 0x04u, 0x00u, 0x1Bu,
                                        0x0Bu, 0x07u, 0x03u, 0x05u};
    unsigned i;

    for (i = 0; i < sizeof licensees; i++) {
        uint64_t clocks =
            check_handoff_header(t, GBSC_ROM_CHECKSUM_ZERO, licensees[i]);

        GBT_CHECK(t, clocks == 1955904u + 4u * i);
    }
    /* A header far from the empty one, with most of its bits set: the
     * packets' 1 bits gain thousands of clocks, and the wait for line 144
     * still takes back all but their count modulo 8. */
    {
        uint64_t clocks =
            check_handoff_header(t, GBSC_ROM_CHECKSUM_ZERO, HEADER_FULL);

        GBT_CHECK(t, clocks == 1955932u);
    }
}

int main(int argc, char **argv)
{
    static const gbt_case cases[] = {
        {"handoff, checksum $00", test_checksum_zero},
        {"handoff, checksum not $00", test_checksum_nonzero},
        {"handoff, each of the SGB's eight", test_sgb_header_bits},
    };
    FILE *f;
    size_t n;

    if (argc != 3 || rt_model_parse(argv[1]) == RT_MODEL_NONE) {
        fputs("usage: test_boot_handoff MODEL BOOT_ROM\n", stderr);
        return 2;
    }
    model = (gb_model)rt_model_core(rt_model_parse(argv[1]));
    boot_path = argv[2];
    f = fopen(boot_path, "rb");
    if (f == NULL) {
        printf("skipped: %s is missing\n", boot_path);
        return EXIT_SKIPPED;
    }
    n = fread(boot_rom, 1, sizeof boot_rom, f);
    fclose(f);
    if (n != sizeof boot_rom) {
        fprintf(stderr, "test_boot_handoff: %s is not %u bytes\n", boot_path,
                GB_DMG_BOOT_ROM_SIZE);
        return 2;
    }
    return gbt_run(cases, GBT_COUNT(cases) - (is_sgb() ? 0u : 1u));
}

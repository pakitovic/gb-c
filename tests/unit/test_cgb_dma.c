/*
 * OAM DMA against the CPU on the CGB-E (docs/research/phase-15.md, M10,
 * step 9): a CGB's WRAM, $C000 and up, has a bus of its own, so the
 * transfer meets the CPU's accesses by other rules than test_dma's DMG
 * ones (SameBoy bus_for_addr, is_addr_in_dma_use, GB_read_memory and
 * GB_write_memory, Core/memory.c:15-27, 253-269, 785-801, 1838-1870, and
 * GB_dma_run, :1879-1917, at ea667ad7).
 *
 * The bench is test_dma's on the CGB-E: the LCD off, so the PPU locks
 * nothing, $4000-$40FF of the ROM holding i ^ $C3, VRAM $8000-$80FF
 * i ^ $5A, WRAM $C000-$C0FF i ^ $A5 and $DE00-$DEFF i ^ $3C. M-cycle W
 * is the one whose write to DMA starts the transfer; the first byte is
 * copied 2 clocks into W+1.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define DMA      0xFF46u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

static void bench_reset(bench *b)
{
    unsigned i;

    gb_reset(b->gb);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, 0x00u); /* LCD off */
    gb_bus_sync(b->gb);
    for (i = 0; i < 0x100u; i++) {
        gb_bus_write(b->gb, (uint16_t)(0x8000u + i), (uint8_t)(i ^ 0x5Au));
        gb_bus_write(b->gb, (uint16_t)(0xC000u + i), (uint8_t)(i ^ 0xA5u));
        gb_bus_write(b->gb, (uint16_t)(0xDE00u + i), (uint8_t)(i ^ 0x3Cu));
    }
    memset(b->gb->oam, 0, sizeof b->gb->oam);
}

static bench *bench_new_model(gb_model model)
{
    bench *b = calloc(1, sizeof *b);
    unsigned i;

    if (b == NULL)
        abort();
    for (i = 0; i < 0x100u; i++)
        b->rom[0x4000u + i] = (uint8_t)(i ^ 0xC3u);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    bench_reset(b);
    return b;
}

static bench *bench_new(void)
{
    return bench_new_model(GB_MODEL_CGB_E);
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static void start(bench *b, uint8_t page)
{
    gb_cpu_cycle_write(&b->gb->cpu, DMA, page);
}

static uint8_t rd(bench *b, uint16_t addr)
{
    return gb_cpu_cycle_read(&b->gb->cpu, addr);
}

static void wr(bench *b, uint16_t addr, uint8_t value)
{
    gb_cpu_cycle_write(&b->gb->cpu, addr, value);
}

static void idle(bench *b, unsigned m_cycles)
{
    while (m_cycles-- > 0u)
        gb_cpu_cycle_no_access(&b->gb->cpu);
}

/* A CGB's transfer from $E000 and up copies $FF, where a DMG's reads WRAM
 * with bit 13 cleared (GB_dma_run, memory.c:1901-1907); the others copy
 * their source, VRAM's from the CPU's bank. */
static void test_sources(gbt_ctx *t)
{
    static const struct {
        uint8_t page;
        int ff;
        uint8_t xor;
    } cases[] = {{0x40u, 0, 0xC3u}, {0x80u, 0, 0x5Au}, {0xC0u, 0, 0xA5u},
                 {0xDEu, 0, 0x3Cu}, {0xE0u, 1, 0x00u}, {0xFEu, 1, 0x00u}};
    unsigned c, i;

    for (c = 0; c < GBT_COUNT(cases); c++) {
        bench *b = bench_new();
        int ok = 1;

        start(b, cases[c].page);
        idle(b, 161u);
        gb_bus_sync(b->gb);
        for (i = 0; i < 0xA0u; i++)
            ok &= b->gb->oam[i]
                  == (cases[c].ff ? 0xFFu : (uint8_t)(i ^ cases[c].xor));
        GBT_CHECK(t, ok);
        bench_free(b);
    }
}

/* The bench's cartridge as an MBC5 with 8 KiB of RAM, the byte at each
 * address its low half ^ its high half ^ $96, left enabled or not. */
static bench *bench_new_ram(gb_model model, int enabled)
{
    bench *b = bench_new_model(model);
    unsigned a;

    b->rom[0x0147u] = 0x1Bu;
    b->rom[0x0149u] = 0x02u;
    if (gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    bench_reset(b);
    gb_bus_write(b->gb, 0x0000u, 0x0Au);
    for (a = 0xA000u; a < 0xC000u; a++)
        gb_bus_write(b->gb, (uint16_t)a, (uint8_t)(a ^ (a >> 8) ^ 0x96u));
    if (!enabled)
        gb_bus_write(b->gb, 0x0000u, 0x00u);
    return b;
}

/* A transfer from $E000 and up holds the external bus, where it selects
 * the cartridge's RAM at its address without bit 14, $FE00 being $BE00:
 * with the RAM enabled a CPU's read of ROM or of cartridge RAM returns the
 * byte at src - 1 there, on the GBC, the GBA and the GBA SP (gbc-hw-tests,
 * dma_valid_sources_*), where SameBoy reads $FF. OAM still gets $FF
 * (Gambatte's oamdma_srcE000_readFE00, on a cgb04c with that RAM enabled),
 * and a CPU's write is lost and leaves it so on every model. Disabled,
 * nothing answers, and a read is $FF. */
static void test_cartridge_ram_conflicts(gbt_ctx *t)
{
    static const gb_model models[] = {
        GB_MODEL_AGB_A, GB_MODEL_CGB_E, GB_MODEL_CGB_D, GB_MODEL_CGB_C,
        GB_MODEL_CGB_B, GB_MODEL_CGB_A, GB_MODEL_CGB_0};
    static const uint8_t pages[] = {0xE0u, 0xEFu, 0xF0u, 0xFEu, 0xFFu};
    size_t m, p;
    unsigned i;

    for (m = 0; m < GBT_COUNT(models); m++) {
        for (p = 0; p < GBT_COUNT(pages); p++) {
            bench *b = bench_new_ram(models[m], 1);
            unsigned key = (pages[p] - 0x40u) ^ 0x96u, wrong = 0u;

            start(b, pages[p]);
            idle(b, 1u);
            GBT_CHECK(t, rd(b, 0x4050u) == (0x00u ^ key)); /* W+2 */
            GBT_CHECK(t, rd(b, 0xA050u) == (0x01u ^ key)); /* W+3 */
            GBT_CHECK(t, rd(b, 0x8050u) == (0x50u ^ 0x5Au));
            wr(b, 0xA000u, 0x0Fu); /* lost, and so is the next */
            wr(b, 0x0000u, 0x00u);
            GBT_CHECK(t, rd(b, 0x4050u) == (0x05u ^ key)); /* W+7 */
            idle(b, 161u);
            gb_bus_sync(b->gb);
            for (i = 0; i < 0xA0u; i++)
                wrong += b->gb->oam[i] != 0xFFu;
            GBT_CHECK(t, wrong == 0u);
            GBT_CHECK(t, rd(b, 0xA000u) == (0xA0u ^ 0x96u));
            bench_free(b);

            b = bench_new_ram(models[m], 0);
            start(b, pages[p]);
            idle(b, 3u);
            GBT_CHECK(t, rd(b, 0x4050u) == 0xFFu);
            GBT_CHECK(t, rd(b, 0xA050u) == 0xFFu);
            bench_free(b);
        }
    }
}

/* Reads while a byte is copied (is_addr_in_dma_use, :253-269, and
 * GB_read_memory, :785-801):
 *   - from WRAM: ROM is on another bus and free; WRAM reads src - 1;
 *   - from ROM: ROM reads src - 1, and WRAM, crossed, reads its own
 *     offset in the 4 KiB bank of src - 1, here $4001's, so $C000-$CFFF;
 *   - from $E000 and up: ROM, on the external bus, reads $FF, and WRAM
 *     its offset in the bank of src - 1, $FE01's, so $D000-$DFFF;
 *   - from VRAM: WRAM is free.
 * VRAM and HRAM stay free while the DMA reads another bus. */
static void test_cpu_read_conflicts(gbt_ctx *t)
{
    bench *b = bench_new();

    start(b, 0xC0u);
    idle(b, 1u);
    GBT_CHECK(t, rd(b, 0x4050u) == (0x50u ^ 0xC3u)); /* W+2: ROM free */
    GBT_CHECK(t, rd(b, 0xDE10u) == (0x01u ^ 0xA5u)); /* W+3: $C001 */
    GBT_CHECK(t, rd(b, 0x8050u) == (0x50u ^ 0x5Au)); /* VRAM free */
    bench_free(b);

    b = bench_new();
    start(b, 0x40u);
    idle(b, 1u);
    GBT_CHECK(t, rd(b, 0x4080u) == (0x00u ^ 0xC3u)); /* W+2: $4000 */
    GBT_CHECK(t, rd(b, 0xD023u) == (0x23u ^ 0xA5u)); /* W+3: $C023 */
    GBT_CHECK(t, rd(b, 0x8050u) == (0x50u ^ 0x5Au)); /* VRAM free */
    GBT_CHECK(t, rd(b, 0xFF80u) == b->gb->hram[0]);  /* HRAM free */
    bench_free(b);

    b = bench_new();
    start(b, 0xFEu); /* reads $FE00 on, copies $FF */
    idle(b, 2u);
    GBT_CHECK(t, rd(b, 0x4050u) == 0xFFu);           /* W+3: nothing */
    GBT_CHECK(t, rd(b, 0xCE10u) == (0x10u ^ 0x3Cu)); /* W+4: $DE10 */
    GBT_CHECK(t, rd(b, 0x8050u) == (0x50u ^ 0x5Au)); /* VRAM free */
    bench_free(b);

    b = bench_new();
    start(b, 0x80u);
    idle(b, 1u);
    GBT_CHECK(t, rd(b, 0xC050u) == (0x50u ^ 0xA5u)); /* WRAM free */
    GBT_CHECK(t, rd(b, 0x9800u) == (0x01u ^ 0x5Au)); /* VRAM: $8001 */
    bench_free(b);
}

/* Writes the DMA takes (GB_write_memory, :1838-1870, the CGB-E's branch):
 *   - below $A000 (here VRAM, from VRAM): the byte the DMA has just copied
 *     to OAM is cleared, and the write lands at src - 1;
 *   - at $A000 or above (WRAM, from WRAM): lost, OAM untouched;
 *   - to WRAM while the DMA reads ROM: lands at its offset in the bank of
 *     src - 1, OAM untouched;
 *   - to ROM while the DMA reads $E000 and up: lost. */
static void test_cpu_write_conflicts(gbt_ctx *t)
{
    bench *b = bench_new();
    uint8_t before;

    start(b, 0x80u);
    idle(b, 4u);
    wr(b, 0x9000u, 0x11u); /* W+5: $8003 copied */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->vram[0x1000] == 0x00u);
    GBT_CHECK(t, b->gb->vram[0x0003] == 0x11u);
    GBT_CHECK(t, b->gb->oam[3] == 0x00u);
    GBT_CHECK(t, b->gb->oam[2] == (0x02u ^ 0x5Au));
    bench_free(b);

    b = bench_new_model(GB_MODEL_CGB_D); /* the clear, and the write lost */
    start(b, 0x80u);
    idle(b, 4u);
    wr(b, 0x9000u, 0x11u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->vram[0x1000] == 0x00u);
    GBT_CHECK(t, b->gb->vram[0x0003] == (0x03u ^ 0x5Au));
    GBT_CHECK(t, b->gb->oam[3] == 0x00u);
    bench_free(b);

    b = bench_new();
    before = b->gb->wram[0x1000];
    start(b, 0xC0u);
    idle(b, 4u);
    wr(b, 0xD000u, 0x0Fu); /* W+5: $C003 copied */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->wram[0x1000] == before);
    GBT_CHECK(t, b->gb->wram[0x0003] == (0x03u ^ 0xA5u));
    GBT_CHECK(t, b->gb->oam[3] == (0x03u ^ 0xA5u));
    bench_free(b);

    b = bench_new();
    before = b->gb->wram[0x1050];
    start(b, 0x40u);
    idle(b, 4u);
    wr(b, 0xD050u, 0x77u); /* W+5: $4003 copied; $C050 */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->wram[0x0050] == 0x77u);
    GBT_CHECK(t, b->gb->wram[0x1050] == before);
    GBT_CHECK(t, b->gb->oam[3] == (0x03u ^ 0xC3u));
    bench_free(b);

    b = bench_new();
    start(b, 0xFEu);
    idle(b, 4u);
    wr(b, 0xC010u, 0x77u); /* W+5: $FE03 read; $D010 */
    wr(b, 0xA000u, 0x0Au); /* W+6: lost, no RAM enabled */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->wram[0x1010] == 0x77u);
    GBT_CHECK(t, b->gb->oam[4] == 0xFFu);
    bench_free(b);
}

/* A write the DMA takes at $A000 or above, by model (GB_write_memory,
 * memory.c:1857-1867): the byte the DMA has just copied to OAM is ANDed
 * with the value on the CGB-B, becomes the value on the CGB-A and 0, and
 * stays on every later CGB; on the AGB it becomes the value again. The
 * write lands nowhere. Below $A000 all of them clear that byte, and the
 * write goes on to src - 1 on the CGB-E and the AGB alone (phase-16.md,
 * M5). */
static void test_write_collision_by_model(gbt_ctx *t)
{
    static const struct {
        gb_model model;
        uint8_t oam; /* $A6, copied, meeting $0F */
    } rows[] = {{GB_MODEL_AGB_A, 0x0Fu}, {GB_MODEL_CGB_E, 0xA6u},
                {GB_MODEL_CGB_D, 0xA6u}, {GB_MODEL_CGB_C, 0xA6u},
                {GB_MODEL_CGB_B, 0x06u}, {GB_MODEL_CGB_A, 0x0Fu},
                {GB_MODEL_CGB_0, 0x0Fu}};
    size_t i;

    for (i = 0; i < GBT_COUNT(rows); i++) {
        int goes_on =
            rows[i].model == GB_MODEL_CGB_E || rows[i].model == GB_MODEL_AGB_A;
        bench *b = bench_new_model(rows[i].model);
        uint8_t before = b->gb->wram[0x1000];

        start(b, 0xC0u);
        idle(b, 4u);
        wr(b, 0xD000u, 0x0Fu); /* W+5: $C003 copied */
        gb_bus_sync(b->gb);
        GBT_CHECK(t, b->gb->wram[0x1000] == before);
        GBT_CHECK(t, b->gb->wram[0x0003] == 0xA6u);
        GBT_CHECK(t, b->gb->oam[2] == 0xA7u);
        GBT_CHECK(t, b->gb->oam[3] == rows[i].oam);
        bench_free(b);
        b = bench_new_model(rows[i].model);
        start(b, 0x80u);
        idle(b, 4u);
        wr(b, 0x9000u, 0x11u);
        gb_bus_sync(b->gb);
        GBT_CHECK(t, b->gb->oam[3] == 0x00u);
        GBT_CHECK(t, b->gb->vram[0x0003] == (goes_on ? 0x11u : 0x59u));
        bench_free(b);
    }
}

/* A CGB's WRAM is not on the external bus: an access to it drives
 * nothing, so a read of absent cartridge RAM right after it returns the
 * bus as a read of ROM two M-cycles earlier left it, decayed to $FF 12
 * ticks after (SameBoy bus_for_addr, memory.c:15-27, GB_read_memory,
 * :805-818, GB_write_memory, :1828-1832); on a DMG it returns the WRAM
 * access's byte. */
static void test_wram_is_off_the_external_bus(gbt_ctx *t)
{
    bench *b = bench_new();

    (void)rd(b, 0x4001u);
    wr(b, 0xC000u, 0x55u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    (void)rd(b, 0x4001u);
    (void)rd(b, 0xC001u);
    GBT_CHECK(t, rd(b, 0xA000u) == 0xFFu);
    (void)rd(b, 0x4001u);
    GBT_CHECK(t, rd(b, 0xA000u) == (0x01u ^ 0xC3u)); /* the bench's bus */
    bench_free(b);
}

/* On the dot after mode 3 the CPU's and the DMA's VRAM reads go through
 * the PPU's VRAM bus and mix with the fetcher's last addresses (SameBoy
 * read_vram, memory.c:307-336; ppu.c, gb_ppu_vram_bus_read). The LCD is
 * off, so the PPU stays on the dot set here. */
static void test_vram_reads_after_mode_3(gbt_ctx *t)
{
    bench *b = bench_new();
    gb_ppu *p = &b->gb->ppu;

    b->gb->vram[0x1900] = 0x11u;
    b->gb->vram[0x0123] = 0x22u;
    p->mode = 0u;
    p->dot = 200u;
    p->hblank_dot = 200u;
    p->index_addr = 0x1900u;
    p->data_addr = 0x0123u;
    GBT_CHECK(t, rd(b, 0x9050u) == 0x11u);
    GBT_CHECK(t, rd(b, 0x8050u) == 0x22u);
    start(b, 0x80u);
    idle(b, 3u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->oam[0] == 0x22u && b->gb->oam[1] == 0x22u);
    bench_free(b);

    /* With the fetcher's last tile data address in $9000-$97FF, a read
     * without bit 12 gives the bus's last byte; the CGB-E then latches the
     * byte it addressed, the CGB-D keeps the old one (memory.c:322-329).
     * The AGB is with the E (docs/research/phase-16.md, M6). */
    {
        static const gb_model models[] = {GB_MODEL_CGB_E, GB_MODEL_CGB_D,
                                          GB_MODEL_AGB_A};
        unsigned m;

        for (m = 0; m < GBT_COUNT(models); m++) {
            b = bench_new_model(models[m]);
            p = &b->gb->ppu;
            b->gb->vram[0x0050] = 0x33u;
            p->vram_bus = 0x44u;
            p->mode = 0u;
            p->dot = 200u;
            p->hblank_dot = 200u;
            p->data_addr = 0x1123u;
            GBT_CHECK(t, rd(b, 0x8050u) == 0x44u);
            GBT_CHECK(t, rd(b, 0x8050u) == (m != 1u ? 0x33u : 0x44u));
            bench_free(b);
        }
    }
}

/* The scan's state after a transfer from WRAM, started `k` M-cycles
 * into the second line, has run 156 M-cycles and then six pairs of
 * M-cycles, each a read of HRAM and, with `quiet`, an M-cycle with no
 * access, else a second read: the objects selected, in a checksum. */
static unsigned scan_after(unsigned k, int ds, int quiet)
{
    bench *b = bench_new();
    gb_ppu *p = &b->gb->ppu;
    unsigned i, sum;

    for (i = 0; i < 40u; i++) {
        gb_bus_write(b->gb, (uint16_t)(0xC000u + 4u * i),
                     (uint8_t)(16u + (i & 7u)));
        gb_bus_write(b->gb, (uint16_t)(0xC001u + 4u * i),
                     (uint8_t)(8u + 4u * i));
        b->gb->oam[4u * i] = (uint8_t)(16u + (i & 7u));
        b->gb->oam[4u * i + 1u] = (uint8_t)(8u + 4u * i);
    }
    b->gb->cgb.double_speed = (uint8_t)ds;
    wr(b, 0xFF40u, 0x97u); /* 16 lines tall: every object, lines 7-15 */
    for (i = 0; i < (ds ? 228u : 114u) + k; i++)
        rd(b, 0xFF90u);
    start(b, 0xC0u);
    for (i = 0; i < 156u; i++)
        rd(b, 0xFF90u);
    for (i = 0; i < 6u; i++) {
        rd(b, 0xFF90u);
        if (quiet)
            idle(b, 1u);
        else
            rd(b, 0xFF90u);
    }
    gb_bus_sync(b->gb);
    sum = p->scan_index + 41u * p->object_count;
    for (i = 0; i < p->object_count; i++)
        sum = sum * 31u + p->object_index[i] + 7u * p->object_x[i];
    bench_free(b);
    return sum;
}

/* The transfer copies a byte every M-cycle whatever the CPU does in it
 * (Pan Docs, "OAM DMA Transfer": 160 M-cycles, one byte each), so the
 * scan sees it end at the same entry after an M-cycle with no access as
 * after one with an access: the bus runs the time it owes M-cycle by
 * M-cycle while a transfer is active (bus.c, run_owed). SameBoy runs an
 * M-cycle with no access together with the next access's, its PPU
 * first (cycle_no_access, sm83_cpu.c:104-107; GB_advance_cycles,
 * timing.c:555-558), and its scan then sees the transfer one M-cycle
 * late: its bookkeeping, noted in docs/research/phase-15.md, "Step 13 as
 * built". At either speed, the transfer started at every M-cycle of a
 * line. */
static void test_scan_sees_each_m_cycle(gbt_ctx *t)
{
    unsigned ds, k, same = 0u, told = 0u;

    for (ds = 0; ds < 2u; ds++) {
        for (k = 0; k < (ds ? 228u : 114u); k++) {
            unsigned quiet = scan_after(k, (int)ds, 1);

            same += quiet == scan_after(k, (int)ds, 0) ? 1u : 0u;
            told += quiet != scan_after(k + 1u, (int)ds, 0) ? 1u : 0u;
        }
    }
    GBT_CHECK(t, same == 114u + 228u);
    GBT_CHECK(t, told >= 60u); /* the checksum tells a start from the next */
}

int main(void)
{
    static const gbt_case cases[] = {
        {"sources", test_sources},
        {"cartridge RAM's conflicts", test_cartridge_ram_conflicts},
        {"CPU read conflicts", test_cpu_read_conflicts},
        {"CPU write conflicts", test_cpu_write_conflicts},
        {"write_collision_by_model", test_write_collision_by_model},
        {"WRAM is off the external bus", test_wram_is_off_the_external_bus},
        {"VRAM reads after mode 3", test_vram_reads_after_mode_3},
        {"the scan sees each M-cycle", test_scan_sees_each_m_cycle},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

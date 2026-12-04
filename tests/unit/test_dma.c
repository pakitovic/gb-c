/*
 * OAM DMA against the CPU on DMG (docs/ROADMAP.md, phase 4, rung 6;
 * docs/research/phase-4.md, M10): the DMA register, the transfer's
 * timing, its sources, the CPU's bus conflicts, a restart and HALT,
 * M-cycle by M-cycle through the CPU's owner functions.
 *
 * Every test turns the LCD off first, so the PPU locks neither VRAM nor
 * OAM (Pan Docs, "Accessing VRAM and OAM") and only the DMA is seen. In
 * the comments, M-cycle W is the one whose write to DMA starts the
 * transfer; W+1 is the next one. W itself holds the warm-up step, which
 * copies nothing, 2 clocks in; the first byte is copied 2 clocks into
 * W+1, so an access at W+1, which lands as it starts, sees nothing
 * copied yet (SameBoy GB_dma_run, memory.c:1879-1917).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define DMA 0xFF46u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

/* A ROM whose $4000-$40FF holds i ^ $C3, the LCD off, VRAM $8000-$80FF
 * holding i ^ $5A, WRAM $C000-$C0FF i ^ $A5 and $DE00-$DEFF i ^ $3C, and
 * OAM cleared: a byte tells where it came from. */
static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);
    unsigned i;

    if (b == NULL)
        abort();
    for (i = 0; i < 0x100u; i++)
        b->rom[0x4000u + i] = (uint8_t)(i ^ 0xC3u);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    gb_cpu_cycle_write(&b->gb->cpu, 0xFF40u, 0x00u); /* LCD off */
    gb_bus_sync(b->gb);
    for (i = 0; i < 0x100u; i++) {
        gb_bus_write(b->gb, (uint16_t)(0x8000u + i), (uint8_t)(i ^ 0x5Au));
        gb_bus_write(b->gb, (uint16_t)(0xC000u + i), (uint8_t)(i ^ 0xA5u));
        gb_bus_write(b->gb, (uint16_t)(0xDE00u + i), (uint8_t)(i ^ 0x3Cu));
    }
    memset(b->gb->oam, 0, sizeof b->gb->oam);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* M-cycle W: the write to DMA. */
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

/* DMA reads back the last value written, and $FF after reset (GBCTR, "OAM
 * DMA"; SameBoy GB_reset, gb.c:1783; Mooneye oam_dma/reg_read). */
static void test_register_reads_back(gbt_ctx *t)
{
    bench *b = bench_new();

    GBT_CHECK(t, rd(b, DMA) == 0xFFu);
    start(b, 0xC0u);
    GBT_CHECK(t, rd(b, DMA) == 0xC0u);
    idle(b, 200u);
    GBT_CHECK(t, rd(b, DMA) == 0xC0u); /* still, once the transfer ends */
    bench_free(b);
}

/* The write's M-cycle holds a warm-up step, then one byte per M-cycle,
 * $XX00 to $FE00 first: an access at W+1 sees nothing copied, one at W+2
 * the first byte, one at W+161 all 160 (GBCTR, "OAM DMA transfer
 * timing"; SameBoy GB_dma_run, memory.c:1879-1917). */
static void test_transfer_timing(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;

    start(b, 0xC0u);                /* W */
    (void)rd(b, 0xFF80u);           /* W+1 */
    GBT_CHECK(t, b->gb->oam[0] == 0x00u);
    (void)rd(b, 0xFF80u);           /* W+2 */
    GBT_CHECK(t, b->gb->oam[0] == (uint8_t)(0x00u ^ 0xA5u));
    GBT_CHECK(t, b->gb->oam[1] == 0x00u);
    idle(b, 158u);                  /* W+3 to W+160 */
    (void)rd(b, 0xFF80u);           /* W+161 */
    for (i = 0; i < 0xA0u; i++)
        GBT_CHECK(t, b->gb->oam[i] == (uint8_t)(i ^ 0xA5u));
    bench_free(b);
}

/* The CPU reads OAM as $FF from W+2 to W+161, its last byte copied, and
 * normally again from W+162; at W+1, before the first copy, it reads it,
 * unless the write restarted a running transfer (SameBoy memory.c:555-558;
 * Mooneye oam_dma_start, oam_dma_timing). */
static void test_cpu_oam_reads(gbt_ctx *t)
{
    bench *b = bench_new();
    unsigned i;

    b->gb->oam[0x10] = 0x77u;
    start(b, 0xC0u);
    GBT_CHECK(t, rd(b, 0xFE10u) == 0x77u);           /* W+1 */
    for (i = 2; i <= 161u; i++)
        GBT_CHECK(t, rd(b, 0xFE10u) == 0xFFu);       /* W+2 to W+161 */
    GBT_CHECK(t, rd(b, 0xFE10u) == (uint8_t)(0x10u ^ 0xA5u)); /* W+162 */
    GBT_CHECK(t, rd(b, 0xFEA0u) == 0x00u); /* $FEA0 reads $00 once idle */
    bench_free(b);
}

/* The CPU cannot write OAM while a transfer is active, W+1 included,
 * before the first copy (SameBoy GB_write_memory, memory.c:1380-1383). */
static void test_cpu_oam_writes(gbt_ctx *t)
{
    bench *b = bench_new();

    start(b, 0xC0u);
    wr(b, 0xFE9Fu, 0x11u);                     /* W+1 */
    idle(b, 159u);
    wr(b, 0xFE9Fu, 0x22u);                     /* W+161 */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->oam[0x9F] == (uint8_t)(0x9Fu ^ 0xA5u));
    wr(b, 0xFE9Fu, 0x33u);                     /* W+162 */
    GBT_CHECK(t, b->gb->oam[0x9F] == 0x33u);
    bench_free(b);
}

/* Sources $E0-$FF read WRAM with bit 13 cleared: $FE copies $DE00 (GBCTR,
 * "OAM DMA address decoding"; SameBoy memory.c:1906; Mooneye
 * oam_dma/sources-GS). VRAM is copied whatever the PPU locks
 * (in_dma_read, memory.c:307). */
static void test_sources(gbt_ctx *t)
{
    static const struct {
        uint8_t page;
        uint8_t xor;
    } cases[] = {{0x40u, 0xC3u}, {0x80u, 0x5Au}, {0xC0u, 0xA5u},
                 {0xFEu, 0x3Cu}, {0xDEu, 0x3Cu}};
    unsigned c, i;

    for (c = 0; c < sizeof cases / sizeof cases[0]; c++) {
        bench *b = bench_new();

        start(b, cases[c].page);
        idle(b, 161u);
        gb_bus_sync(b->gb);
        for (i = 0; i < 0xA0u; i++)
            GBT_CHECK(t, b->gb->oam[i] == (uint8_t)(i ^ cases[c].xor));
        bench_free(b);
    }
}

/* While a byte is copied, a CPU read on the bus the DMA uses returns what
 * the DMA has just read, src - 1; ROM, cartridge RAM and WRAM share the
 * external bus, VRAM has its own, HRAM and I/O are on neither; and a read
 * of the very address the DMA reads next is not redirected (Pan Docs,
 * "OAM DMA Transfer"; SameBoy is_addr_in_dma_use, memory.c:253-269, and
 * GB_read_memory, :785-801). */
static void test_cpu_read_conflicts(gbt_ctx *t)
{
    bench *b = bench_new();

    start(b, 0xC0u);                              /* W */
    GBT_CHECK(t, rd(b, 0x4050u) == (0x50u ^ 0xC3u)); /* W+1: no copy yet */
    GBT_CHECK(t, rd(b, 0x4050u) == (0x00u ^ 0xA5u)); /* W+2: $C000 */
    GBT_CHECK(t, rd(b, 0xD123u) == (0x01u ^ 0xA5u)); /* W+3: $C001 */
    GBT_CHECK(t, rd(b, 0x8050u) == (0x50u ^ 0x5Au)); /* VRAM: free */
    GBT_CHECK(t, rd(b, 0xFF80u) == b->gb->hram[0]);  /* HRAM: free */
    GBT_CHECK(t, rd(b, 0xC005u) == (0x05u ^ 0xA5u)); /* the next read */
    bench_free(b);

    b = bench_new();
    start(b, 0x80u);
    idle(b, 1u);
    GBT_CHECK(t, rd(b, 0x9800u) == (0x00u ^ 0x5Au)); /* VRAM's bus */
    GBT_CHECK(t, rd(b, 0x4050u) == (0x50u ^ 0xC3u)); /* ROM: free */
    idle(b, 157u);                                   /* W+4 to W+160 */
    GBT_CHECK(t, rd(b, 0x9800u) == (0x9Fu ^ 0x5Au)); /* W+161: last */
    GBT_CHECK(t, rd(b, 0x8000u) == (0x00u ^ 0x5Au)); /* W+162: idle */
    bench_free(b);

    b = bench_new();
    start(b, 0xFEu);                 /* reads $DE00 */
    idle(b, 3u);
    GBT_CHECK(t, rd(b, 0xDE03u) == (0x03u ^ 0x3Cu)); /* the next read */
    GBT_CHECK(t, rd(b, 0xC000u) == 0xFFu); /* src - 1 is in OAM */
    bench_free(b);
}

/* A CPU write on the DMA's bus lands at src - 1 below $A000 (here VRAM),
 * and at $A000 or above does not reach memory but ANDs the byte the DMA
 * has just copied to OAM (SameBoy GB_write_memory, memory.c:1838-1870,
 * DMG). */
static void test_cpu_write_conflicts(gbt_ctx *t)
{
    bench *b = bench_new();
    uint8_t before;

    start(b, 0x80u);                          /* W */
    idle(b, 4u);                              /* W+1 to W+4 */
    wr(b, 0x9000u, 0x11u);                    /* W+5: $8003 copied */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->vram[0x1000] == 0x00u);
    GBT_CHECK(t, b->gb->vram[0x0003] == 0x11u);
    bench_free(b);

    b = bench_new();
    before = b->gb->wram[0x1000];
    start(b, 0xC0u);
    idle(b, 4u);
    wr(b, 0xD000u, 0x0Fu);                    /* W+5: $C003 copied */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->wram[0x1000] == before);
    GBT_CHECK(t, b->gb->wram[0x0003] == (0x03u ^ 0xA5u));
    GBT_CHECK(t, b->gb->oam[3] == ((0x03u ^ 0xA5u) & 0x0Fu));
    bench_free(b);
}

/* Writing DMA during a transfer starts the new one at once; the old one,
 * unless on its last step, keeps the CPU out of OAM until the new one's
 * first copy (SameBoy dma_restarting, memory.c:1641 and 555; Mooneye
 * oam_dma_restart). */
static void test_restart(gbt_ctx *t)
{
    bench *b = bench_new();

    b->gb->oam[0x50] = 0x77u;
    start(b, 0xC0u);
    idle(b, 10u);
    start(b, 0x80u);                                 /* W' */
    GBT_CHECK(t, rd(b, 0xFE50u) == 0xFFu);           /* W'+1 */
    idle(b, 160u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->oam[0] == (0x00u ^ 0x5Au));
    GBT_CHECK(t, b->gb->oam[0x50] == (0x50u ^ 0x5Au));
    bench_free(b);

    b = bench_new();
    b->gb->oam[0x50] = 0x77u;
    start(b, 0xC0u);
    idle(b, 160u);                                   /* W+1 to W+160 */
    start(b, 0x80u);                                 /* W+161: last step */
    GBT_CHECK(t, rd(b, 0xFE50u) == (0x50u ^ 0xA5u)); /* not restarting */
    bench_free(b);
}

/* The DMA does not advance in the M-cycles the CPU spends halted, and
 * runs one M-cycle when the CPU wakes or starts an interrupt dispatch
 * (SameBoy GB_dma_run, memory.c:1882; GB_cpu_run, sm83_cpu.c:1625-1661;
 * maintainer's decision, 2026-12-04). An M-cycle that started with the
 * CPU running counts, as SameBoy's HALT flushes its fetch before halting
 * (halt, sm83_cpu.c:1034-1036). */
static void test_halt_freezes_the_dma(gbt_ctx *t)
{
    bench *b = bench_new();
    gb_cpu *cpu = &b->gb->cpu;

    start(b, 0xC0u);                          /* W */
    (void)rd(b, 0xFF80u);                     /* W+1, running */
    cpu->halted = 1u;
    (void)gb_cpu_cycle_halted(cpu);           /* frozen */
    gb_cpu_cycle_no_access(cpu);              /* frozen */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->oam[0] == (0x00u ^ 0xA5u)); /* W+1's copy */
    GBT_CHECK(t, b->gb->oam[1] == 0x00u);
    cpu->halted = 0u;
    gb_cpu_woken(cpu);                        /* one M-cycle at once */
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->oam[1] == (0x01u ^ 0xA5u));
    GBT_CHECK(t, b->gb->oam[2] == 0x00u);
    (void)rd(b, 0xFF80u);
    (void)rd(b, 0xFF80u);
    GBT_CHECK(t, b->gb->oam[2] == (0x02u ^ 0xA5u));
    GBT_CHECK(t, b->gb->oam[3] == 0x00u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"register reads back", test_register_reads_back},
        {"transfer timing", test_transfer_timing},
        {"CPU OAM reads", test_cpu_oam_reads},
        {"CPU OAM writes", test_cpu_oam_writes},
        {"sources", test_sources},
        {"CPU read conflicts", test_cpu_read_conflicts},
        {"CPU write conflicts", test_cpu_write_conflicts},
        {"restart", test_restart},
        {"HALT freezes the DMA", test_halt_freezes_the_dma},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

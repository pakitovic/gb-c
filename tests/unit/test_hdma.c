/*
 * The CGB's VRAM DMA, its general transfer (docs/research/phase-15.md,
 * M10, step 5; Pan Docs, "LCD VRAM DMA Transfers"). Every expected value
 * is SameBoy's (Core/memory.c at commit ea667ad7): the registers'
 * read_high_memory() and write_high_memory() (:676-678, :1703-1743) and
 * the transfer's GB_hdma_run() (:1919-1983), which GB_cpu_run() calls
 * after an opcode's fetch (sm83_cpu.c:1704-1706). The HBlank transfer's
 * blocks are in test_hdma_hblank.c.
 *
 * Each case starts a CGB-E from the boot ROM's handoff on a cartridge
 * whose code at $0100 is LDH ($55),A; NOP; JR -2, at line 144 or 148, in
 * VBlank, where nothing locks VRAM.
 */
#include "core.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

typedef struct bench {
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

static bench *bench_new(gb_model model, uint8_t flag)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());
    size_t i;

    if (b == NULL || memory == NULL)
        abort();
    for (i = 0; i < 0x0100u; i++)
        b->rom[0x4000u + i] = (uint8_t)(i * 3u + 1u); /* a source in ROM */
    b->rom[0x0100u] = 0xE0u;                          /* LDH ($55),A */
    b->rom[0x0101u] = 0x55u;
    b->rom[0x0102u] = 0x00u; /* NOP */
    b->rom[0x0103u] = 0x18u; /* JR -2 */
    b->rom[0x0104u] = 0xFEu;
    b->rom[0x0143u] = flag;
    if (gb_init(memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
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

static void set_addresses(bench *b, uint16_t src, uint16_t dest)
{
    wr(b, 0xFF51u, (uint8_t)(src >> 8));
    wr(b, 0xFF52u, (uint8_t)src);
    wr(b, 0xFF53u, (uint8_t)(dest >> 8));
    wr(b, 0xFF54u, (uint8_t)dest);
}

/* Runs LDH ($55),A with A = hdma5, then the NOP whose fetch the transfer
 * follows: the clocks that step took, and the counter's run over it. */
static uint32_t start(bench *b, uint8_t hdma5, uint16_t *div_run)
{
    uint16_t before;
    uint32_t clocks;

    b->gb->cpu.a = hdma5;
    if (gb_step(b->gb) != 12u)
        abort();
    before = b->gb->timer.counter;
    clocks = gb_step(b->gb);
    if (div_run != NULL)
        *div_run = (uint16_t)(b->gb->timer.counter - before);
    return clocks;
}

/* A general transfer of n blocks holds the CPU 8n + 1 M-cycles after the
 * fetch (2 T-cycles, then 2 a byte read and 2 a byte written, then 2):
 * two blocks make the NOP's step 4 + 68 clocks, the counter running all
 * of them. The bytes land in the CPU's VRAM bank at bits 12-0 of the
 * destination, both addresses move on past them, and HDMA5 reads $FF:
 * done, no block left. */
static void test_general_transfer(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    uint16_t div_run;
    unsigned i, wrong = 0u;

    for (i = 0; i < 0x30u; i++)
        b->gb->wram[0x0040u + i] = (uint8_t)(0xA0u ^ i);
    memset(b->gb->vram, 0x5Au, 0x200u);
    set_addresses(b, 0xC040u, 0x8100u);
    GBT_CHECK(t, start(b, 0x01u, &div_run) == 4u + 68u);
    GBT_CHECK(t, div_run == 72u);
    for (i = 0; i < 0x20u; i++)
        wrong += b->gb->vram[0x0100u + i] != (uint8_t)(0xA0u ^ i);
    GBT_CHECK(t, wrong == 0u);
    GBT_CHECK(t, b->gb->vram[0x00FFu] == 0x5Au);
    GBT_CHECK(t, b->gb->vram[0x0120u] == 0x5Au);
    GBT_CHECK(t, b->gb->vram[0x2100u] == 0x00u); /* bank 1 untouched */
    GBT_CHECK(t, b->gb->dma.hdma.src == 0xC060u);
    GBT_CHECK(t, b->gb->dma.hdma.dest == 0x8120u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0xFFu);
    /* HDMA5 alone carries on from there (SameSuite gbc_dma_cont) */
    b->gb->cpu.pc = 0x0100u;
    GBT_CHECK(t, start(b, 0x00u, NULL) == 4u + 36u);
    for (i = 0; i < 0x10u; i++)
        wrong += b->gb->vram[0x0120u + i] != (uint8_t)(0xA0u ^ (0x20u + i));
    GBT_CHECK(t, wrong == 0u);
    bench_free(b);
}

/* HDMA1-HDMA4 are write-only and keep bits 3-0 of both addresses 0;
 * bits 15-13 of the destination are dropped as it writes. A source at
 * $E000 or above stays there, where SameBoy moves it to $F000 or above
 * (memory.c:1708-1711), since it has nothing to read at either. */
static void test_registers(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    const gb_hdma *h = &b->gb->dma.hdma;

    set_addresses(b, 0x4ABCu, 0xF2DEu);
    GBT_CHECK(t, h->src == 0x4AB0u && h->dest == 0xF2D0u);
    GBT_CHECK(t, rd(b, 0xFF51u) == 0xFFu && rd(b, 0xFF52u) == 0xFFu);
    GBT_CHECK(t, rd(b, 0xFF53u) == 0xFFu && rd(b, 0xFF54u) == 0xFFu);
    wr(b, 0xFF51u, 0xE1u);
    GBT_CHECK(t, h->src == 0xE1B0u);
    start(b, 0x00u, NULL);
    GBT_CHECK(t, h->dest == 0xF2E0u);
    bench_free(b);
}

/* The transfer writes the bank VBK picks, reads ROM and the WRAM bank
 * SVBK picks, and reads the data bus for a source in VRAM, where nothing
 * answers it (memory.c:1934-1941): never the VRAM it would read there. */
static void test_banks_and_sources(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    unsigned i, wrong = 0u, vram = 0u;

    wr(b, 0xFF4Fu, 0x01u);
    set_addresses(b, 0x4000u, 0x8000u);
    start(b, 0x00u, NULL);
    for (i = 0; i < 0x10u; i++)
        wrong += b->gb->vram[0x2000u + i] != (uint8_t)(i * 3u + 1u)
                 || b->gb->vram[i] != 0x00u;
    GBT_CHECK(t, wrong == 0u);
    for (i = 0; i < 0x10u; i++)
        b->gb->wram[0x3000u + i] = (uint8_t)(0x77u - i);
    wr(b, 0xFF70u, 0x03u);
    set_addresses(b, 0xD000u, 0x8010u);
    b->gb->cpu.pc = 0x0100u;
    start(b, 0x00u, NULL);
    for (i = 0; i < 0x10u; i++)
        wrong += b->gb->vram[0x2010u + i] != (uint8_t)(0x77u - i);
    GBT_CHECK(t, wrong == 0u);
    for (i = 0; i < 0x10u; i++)
        b->gb->vram[0x2100u + i] = (uint8_t)(0xC3u + i);
    set_addresses(b, 0x8100u, 0x8020u);
    b->gb->cpu.pc = 0x0100u;
    start(b, 0x00u, NULL);
    for (i = 0; i < 0x10u; i++)
        vram += b->gb->vram[0x2020u + i] == (uint8_t)(0xC3u + i);
    GBT_CHECK(t, vram == 0u);
    bench_free(b);
}

/* A source at $E000 and up reads the cartridge's RAM at the address
 * without its bit 14, and $E000 itself is $A000's, not $B000's: so it is on
 * the GBC, the GBA and the GBA SP (gbc-hw-tests, hdma_valid_sources). One
 * that starts below runs on into it, $DFF0's second block into $A000's. With
 * the RAM disabled the data bus is read, as SameBoy reads it for all of
 * them (memory.c:1934-1941): $FF here, long after the last access. */
static void test_cartridge_ram_from_e000(gbt_ctx *t)
{
    static const gb_model models[] = {
        GB_MODEL_AGB_A, GB_MODEL_CGB_E, GB_MODEL_CGB_D, GB_MODEL_CGB_C,
        GB_MODEL_CGB_B, GB_MODEL_CGB_A, GB_MODEL_CGB_0};
    static const uint16_t sources[] = {0xE000u, 0xE7F0u, 0xEFF0u, 0xF000u,
                                       0xFE00u, 0xFEA0u, 0xFFE0u, 0xDFF0u};
    size_t m, s;
    unsigned i, a;

    for (m = 0; m < GBT_COUNT(models); m++) {
        bench *b = bench_new(models[m], 0x80u);

        b->rom[0x0147u] = 0x1Bu; /* MBC5 with 8 KiB of RAM */
        b->rom[0x0149u] = 0x02u;
        if (gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
            abort();
        gb_reset(b->gb);
        wr(b, 0x0000u, 0x0Au);
        for (a = 0xA000u; a < 0xC000u; a++)
            wr(b, (uint16_t)a, (uint8_t)(a ^ (a >> 8) ^ 0x96u));
        memset(b->gb->wram, 0x00, sizeof b->gb->wram);
        for (s = 0; s < GBT_COUNT(sources); s++) {
            unsigned wrong = 0u;

            set_addresses(b, sources[s], 0x8100u);
            b->gb->cpu.pc = 0x0100u;
            start(b, 0x01u, NULL);
            for (i = 0; i < 0x20u; i++) {
                uint8_t want;

                a = sources[s] + i;
                if (a > 0xFFFFu)
                    break; /* wrapped to ROM */
                want = (uint8_t)(a ^ ((a - 0x4000u) >> 8) ^ 0x96u);
                if (a < 0xE000u)
                    want = 0x00u; /* WRAM */
                wrong += b->gb->vram[0x0100u + i] != want;
            }
            GBT_CHECK(t, wrong == 0u);
        }
        wr(b, 0x0000u, 0x00u);
        set_addresses(b, 0xE000u, 0x8100u);
        b->gb->cpu.pc = 0x0103u; /* off the ROM's bus for a while */
        b->gb->ext_bus_tick = 0u;
        b->gb->dma.hdma.on = 1u;
        b->gb->dma.hdma.steps_left = 1u;
        gb_hdma_run(b->gb);
        for (i = 0, a = 0u; i < 0x10u; i++)
            a += b->gb->vram[0x0100u + i] != 0xFFu;
        GBT_CHECK(t, a == 0u);
        bench_free(b);
    }
}

/* The transfer ends when its destination wraps to $0000 after a block,
 * whatever blocks are left: from $FFF0 one block, to VRAM $1FF0, then
 * HDMA5 reads $80 and the five blocks left, minus one. */
static void test_destination_wraps(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    b->gb->wram[0x0000u] = 0x99u;
    set_addresses(b, 0xC000u, 0xFFF0u);
    GBT_CHECK(t, start(b, 0x05u, NULL) == 4u + 36u);
    GBT_CHECK(t, b->gb->vram[0x1FF0u] == 0x99u);
    GBT_CHECK(t, b->gb->dma.hdma.dest == 0x0000u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0x84u);
    bench_free(b);
}

/* HDMA5 with bit 7 set arms an HBlank transfer: it reads bit 7 clear and
 * the blocks left minus one, and in VBlank runs nothing after the next
 * fetch; bit 7 clear then cancels it, reading $80 (memory.c:1731-1742).
 * Its blocks are in test_hdma_hblank.c. */
static void test_hblank_register(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);

    set_addresses(b, 0xC000u, 0x8000u);
    GBT_CHECK(t, start(b, 0x83u, NULL) == 4u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0x03u);
    wr(b, 0xFF55u, 0x00u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0x80u);
    GBT_CHECK(t, !b->gb->dma.hdma.on && !b->gb->dma.hdma.on_hblank);
    bench_free(b);
}

/* A state saved between LDH ($55),A and the fetch that runs the
 * transfer holds it started (gb.h: a state is taken between steps):
 * loaded into another core, HDMA5 reads it running with one block left
 * ($00) and the next step moves the block in the same clocks. An HBlank
 * transfer armed with all 128 blocks reads $7F and survives the round
 * trip. */
static void test_state_keeps_start(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x80u);
    bench *c = bench_new(GB_MODEL_CGB_E, 0x80u);
    size_t size = gb_state_size(b->gb);
    uint8_t *s = malloc(size);
    unsigned i, wrong = 0u;

    if (s == NULL)
        abort();
    set_addresses(b, 0x4000u, 0x8000u);
    b->gb->cpu.a = 0x00u;
    GBT_CHECK(t, gb_step(b->gb) == 12u && b->gb->dma.hdma.on);
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(c->gb, s, size) == GB_OK);
    GBT_CHECK(t, rd(c, 0xFF55u) == 0x00u);
    GBT_CHECK(t, gb_step(c->gb) == 4u + 36u);
    for (i = 0; i < 0x10u; i++)
        wrong += c->gb->vram[i] != b->rom[0x4000u + i];
    GBT_CHECK(t, wrong == 0u);
    GBT_CHECK(t, gb_step(b->gb) == 4u + 36u); /* the saved core's own */

    b->gb->cpu.pc = 0x0100u;
    set_addresses(b, 0xC000u, 0x8000u);
    GBT_CHECK(t, start(b, 0xFFu, NULL) == 4u);
    GBT_CHECK(t, b->gb->dma.hdma.steps_left == 128u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0x7Fu);
    GBT_CHECK(t, gb_save_state(b->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(c->gb, s, size) == GB_OK);
    GBT_CHECK(t, rd(c, 0xFF55u) == 0x7Fu && c->gb->dma.hdma.on_hblank);
    free(s);
    bench_free(b);
    bench_free(c);
}

/* Outside CGB mode HDMA5 reads $FF and no write starts anything, nor
 * sets an address (memory.c:1703-1711, :1732). A DMG has no such registers
 * at all. */
static void test_not_cgb_mode(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0x00u);
    bench *d = bench_new(GB_MODEL_DMG_B, 0x80u);

    set_addresses(b, 0xC000u, 0x8000u);
    GBT_CHECK(t, b->gb->dma.hdma.src == 0xD430u);
    GBT_CHECK(t, b->gb->dma.hdma.dest == 0x99D0u);
    GBT_CHECK(t, start(b, 0x00u, NULL) == 4u);
    GBT_CHECK(t, rd(b, 0xFF55u) == 0xFFu);
    set_addresses(d, 0xC000u, 0x8000u);
    GBT_CHECK(t, start(d, 0x00u, NULL) == 4u);
    GBT_CHECK(t, rd(d, 0xFF55u) == 0xFFu);
    GBT_CHECK(t, d->gb->dma.hdma.src == 0x0000u);
    bench_free(b);
    bench_free(d);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"a general transfer copies its blocks and holds the CPU",
         test_general_transfer},
        {"HDMA1-HDMA4 set the addresses and read $FF", test_registers},
        {"the transfer writes VBK's bank and reads only what answers",
         test_banks_and_sources},
        {"a source from $E000 up reads the cartridge's RAM",
         test_cartridge_ram_from_e000},
        {"the transfer ends where its destination wraps",
         test_destination_wraps},
        {"HDMA5 arms and cancels an HBlank transfer", test_hblank_register},
        {"a state keeps a transfer HDMA5 started", test_state_keeps_start},
        {"outside CGB mode nothing transfers", test_not_cgb_mode},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

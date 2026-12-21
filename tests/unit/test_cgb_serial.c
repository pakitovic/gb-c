/*
 * The CGB's fast serial clock (docs/research/phase-15.md, M12, D14; Pan
 * Docs, "Serial Data Transfer", "FF02 - SC"; SameBoy memory.c:1747-1763,
 * at ea667ad7).
 *
 * SC bit 1, in CGB mode only, moves the internal clock from counter bit 7
 * to bit 2, and the counter counts the CPU's cycles, so double speed
 * doubles both: the four rates of 8,192, 16,384, 262,144 and 524,288 Hz,
 * a bit every 512, 256, 16 and 8 clocks of 4 MiHz. Each case starts a
 * transfer on the internal clock and times its bits by the bit end
 * callback, which runs at each edge of the clock (phase-14.md, M4), from
 * code at $0100 on a core with no boot ROM.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define SC       0xFF02u
#define IF       0xFF0Fu

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    unsigned ends;
    uint64_t end_clock[8];
} bench;

static int on_bit_end(void *user)
{
    bench *b = user;

    if (b->ends < 8u)
        b->end_clock[b->ends] = gb_clock_count(b->gb);
    b->ends++;
    return 1;
}

/* LD A,1; LDH (KEY1),A; STOP: the switch to double speed. */
static const uint8_t to_double[] = {0x3E, 0x01, 0xE0, 0x4D, 0x10, 0x00};

/* IE = serial, SB = $A5, SC = sc, then HALT until the byte's end, which
 * IME clear lets through with no dispatch (Pan Docs, "HALT"). */
static const uint8_t transfer[] = {
    0x3E, 0x08, 0xE0, 0xFF, /* LD A,$08; LDH (IE),A */
    0x3E, 0xA5, 0xE0, 0x01, /* LD A,$A5; LDH (SB),A */
    0x3E, 0x00, 0xE0, 0x02, /* LD A,sc; LDH (SC),A */
    0x76,                   /* HALT */
};
#define TRANSFER_SC 9u /* the operand of the third LD */

/* A cartridge with the CGB flag ($80) runs in CGB mode, one without it in
 * compatibility mode (Pan Docs, "0143 - CGB flag"). */
static bench *bench_new(gb_model model, int cgb_flag, int fast_cpu, uint8_t sc)
{
    bench *b = calloc(1, sizeof *b);
    size_t at = 0x0100u;
    gb_callbacks cb;

    if (b == NULL)
        abort();
    memset(b->rom, 0x76, sizeof b->rom);   /* HALT */
    memset(b->rom + 0x0104u, 0x00, 0x4Cu); /* a header with no mapper */
    if (fast_cpu) {
        memcpy(b->rom + at, to_double, sizeof to_double);
        at += sizeof to_double;
    }
    memcpy(b->rom + at, transfer, sizeof transfer);
    b->rom[at + TRANSFER_SC] = sc;
    b->rom[0x0143u] = cgb_flag ? 0x80u : 0x00u;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.serial_bit_end = on_bit_end;
    gb_set_callbacks(b->gb, &cb);
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* Runs to the byte's end, IF bit 3, and returns the clocks between two
 * bits if every one of the eight took as many, else 0. */
static uint64_t bit_clocks(bench *b)
{
    uint64_t period;
    unsigned i, n;

    for (n = 0; n < 300000u && !(gb_peek(b->gb, IF) & 0x08u); n++)
        gb_step(b->gb);
    if (b->ends != 8u || !(gb_peek(b->gb, IF) & 0x08u))
        return 0u;
    period = b->end_clock[1] - b->end_clock[0];
    for (i = 2; i < 8u; i++) {
        if (b->end_clock[i] - b->end_clock[i - 1u] != period)
            return 0u;
    }
    return period;
}

/* --- The four rates ------------------------------------------------------ */

static void rate(gbt_ctx *t, int fast_cpu, uint8_t sc, uint64_t expected)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 1, fast_cpu, sc);

    GBT_CHECK(t, bit_clocks(b) == expected);
    bench_free(b);
}

/* 8,192 Hz: counter bit 7, a bit every 512 clocks, as on a DMG. */
static void test_normal_clock_single_speed(gbt_ctx *t)
{
    rate(t, 0, 0x81u, 512u);
}

/* 16,384 Hz: the same bit, the counter twice as fast. */
static void test_normal_clock_double_speed(gbt_ctx *t)
{
    rate(t, 1, 0x81u, 256u);
}

/* 262,144 Hz: counter bit 2, a bit every 16 clocks. */
static void test_fast_clock_single_speed(gbt_ctx *t)
{
    rate(t, 0, 0x83u, 16u);
}

/* 524,288 Hz. */
static void test_fast_clock_double_speed(gbt_ctx *t)
{
    rate(t, 1, 0x83u, 8u);
}

/* --- Bit 1 out of CGB mode ----------------------------------------------- */

/* In compatibility mode SC bit 1 is forced to 1 and the clock stays the
 * normal one (SameBoy memory.c:1749-1751, 1756). */
static void test_compatibility_mode_keeps_the_normal_clock(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 0, 0, 0x83u);

    GBT_CHECK(t, bit_clocks(b) == 512u);
    bench_free(b);
    b = bench_new(GB_MODEL_CGB_E, 0, 0, 0x81u);
    GBT_CHECK(t, bit_clocks(b) == 512u);
    bench_free(b);
}

/* A DMG has no bit 1: SC = $83 is the normal clock. */
static void test_dmg_has_no_fast_clock(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_DMG_B, 1, 0, 0x83u);

    GBT_CHECK(t, bit_clocks(b) == 512u);
    bench_free(b);
}

/* --- SC as read ---------------------------------------------------------- */

static uint8_t written_and_read(bench *b, uint8_t value)
{
    gb_bus_write(b->gb, SC, value);
    return gb_bus_read(b->gb, SC);
}

/* SC reads $7E after the boot ROM on every model (SameBoy gb.c:1743);
 * in CGB mode bit 1 then reads as written, out of it as 1, and on a DMG
 * as 1 (Pan Docs, "FF02 - SC"). */
static void test_sc_reads(gbt_ctx *t)
{
    bench *b = bench_new(GB_MODEL_CGB_E, 1, 0, 0x00u);

    GBT_CHECK(t, gb_peek(b->gb, SC) == 0x7Eu);
    GBT_CHECK(t, written_and_read(b, 0x01u) == 0x7Du);
    GBT_CHECK(t, written_and_read(b, 0x03u) == 0x7Fu);
    GBT_CHECK(t, written_and_read(b, 0x00u) == 0x7Cu);
    GBT_CHECK(t, written_and_read(b, 0x82u) == 0xFEu);
    bench_free(b);

    b = bench_new(GB_MODEL_CGB_E, 0, 0, 0x00u);
    GBT_CHECK(t, gb_peek(b->gb, SC) == 0x7Eu);
    GBT_CHECK(t, written_and_read(b, 0x01u) == 0x7Fu);
    GBT_CHECK(t, written_and_read(b, 0x00u) == 0x7Eu);
    bench_free(b);

    b = bench_new(GB_MODEL_DMG_B, 1, 0, 0x00u);
    GBT_CHECK(t, gb_peek(b->gb, SC) == 0x7Eu);
    GBT_CHECK(t, written_and_read(b, 0x00u) == 0x7Eu);
    GBT_CHECK(t, written_and_read(b, 0x01u) == 0x7Fu);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"normal clock in single speed", test_normal_clock_single_speed},
        {"normal clock in double speed", test_normal_clock_double_speed},
        {"fast clock in single speed", test_fast_clock_single_speed},
        {"fast clock in double speed", test_fast_clock_double_speed},
        {"compatibility mode keeps the normal clock",
         test_compatibility_mode_keeps_the_normal_clock},
        {"a DMG has no fast clock", test_dmg_has_no_fast_clock},
        {"SC reads", test_sc_reads},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}

/*
 * The serial port with its internal clock (docs/research/phase-3.md, M6,
 * D1, D3), through the public API.
 *
 * The clock is the falling edge of bit 7 of the system counter, halved:
 * one bit every 512 clocks, on fixed counter values. The tests never
 * assume where the counter starts (its post-boot value is D8's third
 * change): they time each transfer from the end of a first one, which
 * lands on such an edge. The CPU waits in HALT, where each gb_step() is
 * one M-cycle, so the end is seen at the M-cycle it happens in.
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE   0x8000u
#define BIT_CLOCKS 512u /* 2 falling edges of counter bit 7 (Pan Docs) */

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    unsigned calls;
    uint8_t sent[4];
    uint8_t reply;
} bench;

static uint8_t on_serial_byte(void *user, uint8_t sent)
{
    bench *b = user;

    if (b->calls < sizeof b->sent)
        b->sent[b->calls] = sent;
    b->calls++;
    return b->reply;
}

static bench *bench_new(const uint8_t *code, size_t len, int callback)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    memset(b->rom, 0x76, sizeof b->rom); /* HALT */
    memset(b->rom + 0x0104, 0x00, 0x4C);
    memcpy(b->rom + 0x0100, code, len);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    if (callback)
        cb.serial_byte = on_serial_byte;
    gb_set_callbacks(b->gb, &cb);
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static int serial_requested(const bench *b)
{
    return (gb_peek(b->gb, 0xFF0Fu) & 0x08u) != 0u;
}

/* Steps until IF bit 3 is set; returns the clock count then, or 0 if it
 * never came within limit clocks. */
static uint64_t until_serial(bench *b, uint64_t limit)
{
    uint64_t end = gb_clock_count(b->gb) + limit;

    while (!serial_requested(b) && gb_clock_count(b->gb) < end)
        gb_step(b->gb);
    return serial_requested(b) ? gb_clock_count(b->gb) : 0u;
}

/* Steps until the clock count reaches at least clocks. */
static void until_clock(bench *b, uint64_t clocks)
{
    while (gb_clock_count(b->gb) < clocks)
        gb_step(b->gb);
}

/* Transfer $A5, wait in HALT for it (IE = serial, IME clear, so HALT
 * exits without dispatch), then clear IF and transfer $3C, and wait. */
static const uint8_t two_transfers[] = {
    0x3E, 0x08, 0xE0, 0xFF, /* LD A,$08; LDH (IE),A */
    0x3E, 0xA5, 0xE0, 0x01, /* LD A,$A5; LDH (SB),A */
    0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A: internal clock */
    0x76,                   /* HALT */
    0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    0x3E, 0x3C, 0xE0, 0x01, /* LD A,$3C; LDH (SB),A */
    0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A */
    0x76,                   /* HALT */
};

/* --- Transfers ------------------------------------------------------------ */

/* A transfer started right after another ends 8 bits later, 4,096
 * clocks, on the free-running clock (Pan Docs, "Serial Data Transfer";
 * SameBoy GB_serial_master_edge, timing.c:238-268). At its end SC bit 7
 * clears and IF bit 3 is set. */
static void test_transfer_takes_8_bits(gbt_ctx *t)
{
    bench *b = bench_new(two_transfers, sizeof two_transfers, 0);
    uint64_t first = until_serial(b, 10000u);
    uint64_t second;

    GBT_CHECK(t, first != 0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Fu); /* bit 0 stays */
    until_clock(b, first + 100u);
    GBT_CHECK(t, !serial_requested(b));
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0xFFu); /* in progress */
    second = until_serial(b, 10000u);
    GBT_CHECK(t, second == first + 8u * BIT_CLOCKS);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Fu); /* bit 0 stays */
    bench_free(b);
}

/* SB shifts one bit at a time, MSB out, and with nothing connected a 1
 * comes in (Pan Docs; SameBoy shifts in 1 with no bit callback; phase-3.md,
 * D3): mid-transfer SB shows the bits shifted so far. */
static void test_sb_shifts_bit_by_bit(gbt_ctx *t)
{
    bench *b = bench_new(two_transfers, sizeof two_transfers, 0);
    uint64_t first = until_serial(b, 10000u);

    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xFFu); /* $A5 out, 8 ones in */
    until_clock(b, first + 3u * BIT_CLOCKS - 4u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xF3u); /* $3C << 2 | %11 */
    gb_step(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xE7u); /* $3C << 3 | %111 */
    bench_free(b);
}

/* At the eighth bit the core reports the byte that went out, and the
 * callback's answer becomes SB (gb.h; phase-3.md, D3). */
static void test_callback_gets_the_byte_sent(gbt_ctx *t)
{
    bench *b = bench_new(two_transfers, sizeof two_transfers, 1);

    b->reply = 0x42;
    GBT_CHECK(t, until_serial(b, 10000u) != 0u);
    GBT_CHECK(t, b->calls == 1u && b->sent[0] == 0xA5u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x42u);
    b->reply = 0xFF;
    until_clock(b, gb_clock_count(b->gb) + 100u);
    GBT_CHECK(t, until_serial(b, 10000u) != 0u);
    GBT_CHECK(t, b->calls == 2u && b->sent[1] == 0x3Cu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xFFu);
    bench_free(b);
}

/* With the external clock selected (SC = $80) and no partner to clock it,
 * a transfer never ends (phase-3.md, M6). */
static void test_external_clock_never_ends(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0xA5, 0xE0, 0x01, /* LD A,$A5; LDH (SB),A */
        0x3E, 0x80, 0xE0, 0x02, /* LD A,$80; LDH (SC),A */
        0x76,
    };
    bench *b = bench_new(code, sizeof code, 1);

    GBT_CHECK(t, until_serial(b, 20u * 4096u) == 0u);
    GBT_CHECK(t, b->calls == 0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xA5u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0xFEu);
    bench_free(b);
}

/* Writing SC drives the divide-by-two stage low: if it was high, that is
 * the stage's shifting edge, taken with the old SC (SameBoy memory.c:
 * 1747-1757). Started in the second half of a bit period, a transfer then
 * waits a full extra half period: it ends 256 clocks later than one
 * started in the first half. */
static void test_sc_write_restarts_the_halving(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x08, 0xE0, 0xFF, /* LD A,$08; LDH (IE),A */
        0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A */
        0x76,                   /* HALT */
        0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
        0x06, 0x14,             /* LD B,20 */
        0x05, 0x20, 0xFD,       /* DEC B; JR NZ,-3: 20 * 16 - 4 clocks */
        0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A */
        0x76,                   /* HALT */
    };
    bench *b = bench_new(code, sizeof code, 0);
    uint64_t first = until_serial(b, 10000u);

    uint64_t second;

    GBT_CHECK(t, first != 0u);
    until_clock(b, first + 100u); /* past the IF clear */
    second = until_serial(b, 10000u);
    GBT_CHECK(t, second == first + 8u * BIT_CLOCKS + 256u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"transfer takes 8 bits", test_transfer_takes_8_bits},
        {"SB shifts bit by bit", test_sb_shifts_bit_by_bit},
        {"callback gets the byte sent", test_callback_gets_the_byte_sent},
        {"external clock never ends", test_external_clock_never_ends},
        {"SC write restarts the halving", test_sc_write_restarts_the_halving},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}

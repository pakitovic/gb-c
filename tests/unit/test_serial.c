/*
 * The serial port through the public API: its internal clock
 * (docs/research/phase-3.md, M6, D1) and, from phase 14, the bit endpoint
 * and the external clock (docs/research/phase-14.md, M3, M4, D4).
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

#define CALLS 32u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    unsigned starts;
    unsigned ends;
    uint8_t start_bit[CALLS];
    uint64_t start_clock[CALLS];
    uint64_t end_clock[CALLS];
    uint8_t end_sc[CALLS]; /* SC and IF as each end sees them */
    uint8_t end_if[CALLS];
    char order[2u * CALLS + 1u]; /* 'S' and 'E', in the order called */
    uint8_t reply;               /* its bits answer serial_bit_end, MSB first */
} bench;

static void on_bit_start(void *user, int bit)
{
    bench *b = user;

    if (b->starts < CALLS) {
        b->start_bit[b->starts] = (uint8_t)bit;
        b->start_clock[b->starts] = gb_clock_count(b->gb);
    }
    if (b->starts + b->ends < 2u * CALLS)
        b->order[b->starts + b->ends] = 'S';
    b->starts++;
}

static int on_bit_end(void *user)
{
    bench *b = user;
    unsigned n = b->ends % 8u;

    if (b->ends < CALLS) {
        b->end_clock[b->ends] = gb_clock_count(b->gb);
        b->end_sc[b->ends] = gb_peek(b->gb, 0xFF02u);
        b->end_if[b->ends] = gb_peek(b->gb, 0xFF0Fu);
    }
    if (b->starts + b->ends < 2u * CALLS)
        b->order[b->starts + b->ends] = 'E';
    b->ends++;
    return ((b->reply >> (7u - n)) & 1u) != 0u;
}

/* The bits of start calls first to first + 7, MSB first, as a byte. */
static uint8_t started(const bench *b, unsigned first)
{
    uint8_t byte = 0;
    unsigned i;

    for (i = first; i < first + 8u && i < CALLS; i++)
        byte = (uint8_t)(byte << 1 | (b->start_bit[i] & 1u));
    return byte;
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
    if (callback) {
        cb.serial_bit_start = on_bit_start;
        cb.serial_bit_end = on_bit_end;
    }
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

/* The internal clock gives the far side two moments for each bit, as
 * SameBoy's (docs/research/phase-14.md, M4, D4). Start: the bit the port
 * puts on SOUT, SB bit 7, at the SC write that starts the transfer
 * (memory.c:1757-1761) and after each shift but the eighth
 * (GB_serial_master_edge, timing.c:260-265). End: the falling edge of the
 * divide-by-two stage, every 512 clocks (timing.c:243-258). So a byte is
 * eight starts, which spell it MSB first, and eight ends, each start
 * after the first in the same instant as the end before it. */
static void test_bit_start_at_the_write_and_after_each_shift(gbt_ctx *t)
{
    bench *b = bench_new(two_transfers, sizeof two_transfers, 1);
    uint64_t first;
    unsigned i;

    b->reply = 0xFF;
    first = until_serial(b, 10000u);
    GBT_CHECK(t, first != 0u);
    GBT_CHECK(t, b->starts == 8u && b->ends == 8u);
    GBT_CHECK(t, started(b, 0u) == 0xA5u);
    GBT_CHECK(t, b->start_clock[0] < b->end_clock[0]);
    for (i = 0; i < 7u; i++) {
        GBT_CHECK(t, b->start_clock[i + 1u] == b->end_clock[i]);
        GBT_CHECK(t, b->end_clock[i + 1u] == b->end_clock[i] + BIT_CLOCKS);
    }
    until_clock(b, first + 100u);
    GBT_CHECK(t, b->starts == 9u && b->ends == 8u); /* the next SC write */
    GBT_CHECK(t, until_serial(b, 10000u) != 0u);
    GBT_CHECK(t, b->starts == 16u && b->ends == 16u);
    GBT_CHECK(t, started(b, 8u) == 0x3Cu);
    bench_free(b);
}

/* At each end SB shifts left and the bit the callback returns, the one
 * on SIN, enters at bit 0 (SameBoy timing.c:251-258; M4). */
static void test_bit_end_enters_sb(gbt_ctx *t)
{
    bench *b = bench_new(two_transfers, sizeof two_transfers, 1);
    uint64_t first;

    b->reply = 0x42;
    first = until_serial(b, 10000u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x42u);
    b->reply = 0x96;
    until_clock(b, first + 3u * BIT_CLOCKS);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xE4u); /* $3C << 3 | %100 */
    GBT_CHECK(t, until_serial(b, 10000u) != 0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x96u);
    bench_free(b);
}

/* The edge counts its bit before it asks the far side (SameBoy
 * GB_serial_master_edge, timing.c:244-258): inside the eighth end SC
 * bit 7 is already clear and IF bit 3 set, and inside the others the
 * transfer is under way. A far side that asks this console for a bit
 * from its own eighth edge so finds the port disabled, which is how the
 * second of two masters comes to read a 0 (phase-14.md, M6, Q9). */
static void test_bit_end_sees_the_bit_counted(gbt_ctx *t)
{
    bench *b = bench_new(two_transfers, sizeof two_transfers, 1);
    unsigned i;

    b->reply = 0xFF;
    GBT_CHECK(t, until_serial(b, 10000u) != 0u);
    GBT_CHECK(t, b->ends == 8u);
    for (i = 0; i < 7u; i++) {
        GBT_CHECK(t, b->end_sc[i] == 0xFFu);
        GBT_CHECK(t, (b->end_if[i] & 0x08u) == 0u);
    }
    GBT_CHECK(t, b->end_sc[7] == 0x7Fu);
    GBT_CHECK(t, (b->end_if[7] & 0x08u) != 0u);
    bench_free(b);
}

/* SC written again with the divide-by-two stage high, in the middle of a
 * transfer: the write is the stage's falling edge, taken with the old
 * SC, so the far side gets that edge's end and the start of the bit
 * after it, and only then the start of the new transfer (SameBoy
 * memory.c:1748-1761, the edge before the callback). The edge counted a
 * bit after the count was cleared, so the new transfer ends seven edges
 * later, not eight (memory.c:1748, 1752-1754), and the stage, driven low
 * half a bit early, gives them half a bit late: 7.5 bits after the first
 * transfer's end. */
static void test_sc_rewrite_is_an_edge_then_a_start(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x08, 0xE0, 0xFF, /* LD A,$08; LDH (IE),A */
        0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A */
        0x76,                   /* HALT */
        0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
        0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A: the stage low */
        0x06, 0x14,             /* LD B,20 */
        0x05, 0x20, 0xFD,       /* DEC B; JR NZ,-3: 20 * 16 - 4 clocks */
        0xE0, 0x02,             /* LDH (SC),A: the stage high */
        0x76,                   /* HALT */
    };
    bench *b = bench_new(code, sizeof code, 1);
    uint64_t first, second;

    b->reply = 0xFF;
    first = until_serial(b, 10000u);
    GBT_CHECK(t, first != 0u);
    until_clock(b, first + 100u); /* past the IF clear and the SC write */
    second = until_serial(b, 10000u);
    GBT_CHECK(t, second == first + 7u * BIT_CLOCKS + BIT_CLOCKS / 2u);
    GBT_CHECK(t, strcmp(b->order + 16, "SESSESESESESESESE") == 0);
    bench_free(b);
}

/* An SB write in the middle of a transfer is no moment of its own: the
 * bit on SOUT was given at its start, and the far side learns of the new
 * SB at the next start (SameBoy writes SB with no callback,
 * memory.c:1583; M4). SB goes from $FF to $00 about two bits in, so the
 * starts are ones and then zeros, eight in all. */
static void test_sb_write_starts_no_bit(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x08, 0xE0, 0xFF, /* LD A,$08; LDH (IE),A */
        0x3E, 0xFF, 0xE0, 0x01, /* LD A,$FF; LDH (SB),A */
        0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A */
        0x06, 0x40,             /* LD B,64 */
        0x05, 0x20, 0xFD,       /* DEC B; JR NZ,-3: 64 * 16 - 4 clocks */
        0xAF, 0xE0, 0x01,       /* XOR A; LDH (SB),A */
        0x76,                   /* HALT */
    };
    bench *b = bench_new(code, sizeof code, 1);
    unsigned ones = 0, i;

    b->reply = 0xFF;
    GBT_CHECK(t, until_serial(b, 10000u) != 0u);
    GBT_CHECK(t, b->starts == 8u && b->ends == 8u);
    while (ones < 8u && b->start_bit[ones])
        ones++;
    GBT_CHECK(t, ones >= 2u && ones <= 4u);
    for (i = ones; i < 8u; i++)
        GBT_CHECK(t, !b->start_bit[i]);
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
    GBT_CHECK(t, b->starts == 0u && b->ends == 0u);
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

/* --- The far side: the external clock --------------------------------------
 */

/* LD A,sb; LDH (SB),A; LD A,sc; LDH (SC),A */
#define ARM(sb, sc) 0x3E, (sb), 0xE0, 0x01, 0x3E, (sc), 0xE0, 0x02

/* Runs the first four instructions, past the SC write. */
static void arm(bench *b)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        gb_step(b->gb);
}

static uint16_t pc(const bench *b)
{
    gb_cpu_regs regs;

    gb_get_cpu_regs(b->gb, &regs);
    return regs.pc;
}

/* What the port gives to a clock from the other side (SameBoy
 * GB_serial_get_data_bit, gb.c:1350-1363; phase-14.md, M3, D4): 0 with
 * SC bit 7 clear, 1 while it clocks itself, else SB bit 7. */
static void test_serial_out(gbt_ctx *t)
{
    static const uint8_t off[] = {ARM(0xA5, 0x00), 0x76};
    static const uint8_t master[] = {ARM(0x25, 0x81), 0x76};
    static const uint8_t high[] = {ARM(0xA5, 0x80), 0x76};
    static const uint8_t low[] = {ARM(0x25, 0x80), 0x76};
    bench *b = bench_new(off, sizeof off, 0);

    arm(b);
    GBT_CHECK(t, gb_serial_out(b->gb) == 0);
    bench_free(b);
    b = bench_new(master, sizeof master, 0);
    arm(b);
    GBT_CHECK(t, gb_serial_out(b->gb) == 1);
    bench_free(b);
    b = bench_new(high, sizeof high, 0);
    arm(b);
    GBT_CHECK(t, gb_serial_out(b->gb) == 1);
    bench_free(b);
    b = bench_new(low, sizeof low, 0);
    arm(b);
    GBT_CHECK(t, gb_serial_out(b->gb) == 0);
    bench_free(b);
}

/* With SC bit 0 clear each pulse from the other side shifts one bit: SB
 * moves left and the bit on SIN enters at bit 0. The eighth clears SC
 * bit 7 and sets IF bit 3 (SameBoy GB_serial_set_data_bit,
 * gb.c:1365-1386; Pan Docs, "Serial Data Transfer"; phase-14.md, M3).
 * The port's own two moments are the internal clock's: none is called. */
static void test_external_pulse_shifts(gbt_ctx *t)
{
    static const uint8_t code[] = {ARM(0xA5, 0x80), 0x76};
    bench *b = bench_new(code, sizeof code, 1);
    uint8_t out = 0;
    unsigned i;

    arm(b);
    for (i = 0; i < 8u; i++) {
        GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0xFEu);
        GBT_CHECK(t, !serial_requested(b));
        out = (uint8_t)(out << 1 | (unsigned)gb_serial_out(b->gb));
        gb_serial_clock(b->gb, ((0x3Cu >> (7u - i)) & 1u) != 0u);
        if (i == 2u)
            GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x29u); /* $A5 << 3 | 1 */
    }
    GBT_CHECK(t, out == 0xA5u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x3Cu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Eu);
    GBT_CHECK(t, serial_requested(b));
    GBT_CHECK(t, b->starts == 0u && b->ends == 0u);
    bench_free(b);
}

/* A pulse that arrives with SC bit 7 clear is dropped (SameBoy
 * GB_serial_set_data_bit, gb.c:1367-1370, "Serial disabled"; maintainer's
 * decision against docboy's reading, phase-14.md, M3). */
static void test_external_pulse_dropped_when_disabled(gbt_ctx *t)
{
    static const uint8_t code[] = {ARM(0xA5, 0x00), 0x76};
    bench *b = bench_new(code, sizeof code, 0);
    unsigned i;

    arm(b);
    for (i = 0; i < 8u; i++)
        gb_serial_clock(b->gb, 0);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xA5u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Eu);
    GBT_CHECK(t, !serial_requested(b));
    bench_free(b);
}

/* So is one that arrives while the port clocks itself (SameBoy
 * gb.c:1372-1376; two masters, phase-14.md, M6). */
static void test_external_pulse_dropped_on_the_internal_clock(gbt_ctx *t)
{
    static const uint8_t code[] = {ARM(0xA5, 0x81), 0x76};
    bench *b = bench_new(code, sizeof code, 1);
    unsigned i;

    arm(b);
    GBT_CHECK(t, b->ends == 0u); /* no edge of its own yet */
    for (i = 0; i < 8u; i++)
        gb_serial_clock(b->gb, 0);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0xA5u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0xFFu);
    GBT_CHECK(t, !serial_requested(b));
    bench_free(b);
}

/* An SC write restarts the count of bits on the external clock too
 * (SameBoy memory.c:1748): three pulses, SC written again, and the byte
 * ends eight pulses later, not five. */
static void test_sc_write_restarts_the_external_count(gbt_ctx *t)
{
    static const uint8_t code[] = {ARM(0xA5, 0x80), 0xE0, 0x02, 0x76};
    bench *b = bench_new(code, sizeof code, 0);
    unsigned i;

    arm(b);
    for (i = 0; i < 3u; i++)
        gb_serial_clock(b->gb, 1);
    gb_step(b->gb); /* LDH (SC),A */
    for (i = 0; i < 7u; i++)
        gb_serial_clock(b->gb, 1);
    GBT_CHECK(t, !serial_requested(b));
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0xFEu);
    gb_serial_clock(b->gb, 1);
    GBT_CHECK(t, serial_requested(b));
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Eu);
    bench_free(b);
}

/* The eighth pulse's IF bit 3 is an interrupt request as any other: a
 * console waiting in HALT with IE bit 3 set goes on, as a game waiting
 * for its byte does (Pan Docs, "HALT"). */
static void test_external_byte_wakes_halt(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E,
        0x08,
        0xE0,
        0xFF,            /* LD A,$08; LDH (IE),A */
        ARM(0xA5, 0x80), /* the external clock */
        0x76,            /* HALT */
        0x00,
        0x00,
        0x18,
        0xFE, /* NOP; NOP; JR -2 */
    };
    bench *b = bench_new(code, sizeof code, 0);
    uint16_t halted;
    unsigned i;

    for (i = 0; i < 20u; i++)
        gb_step(b->gb);
    halted = pc(b);
    for (i = 0; i < 7u; i++)
        gb_serial_clock(b->gb, 1);
    for (i = 0; i < 20u; i++)
        gb_step(b->gb);
    GBT_CHECK(t, pc(b) == halted);
    gb_serial_clock(b->gb, 1);
    for (i = 0; i < 20u; i++)
        gb_step(b->gb);
    GBT_CHECK(t, pc(b) > halted);
    bench_free(b);
}

/* A console in STOP still takes pulses: the clock is the other side's,
 * not the frozen counter's (SameBoy GB_serial_set_data_bit does not look
 * at the CPU; phase-14.md, M8). The eighth sets IF bit 3, which does not
 * wake a stopped CPU: only a selected joypad line does (phase-6.md). */
static void test_external_pulses_in_stop(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E,
        0x08,
        0xE0,
        0xFF,            /* LD A,$08; LDH (IE),A */
        ARM(0xA5, 0x80), /* the external clock */
        0x10,
        0x00, /* STOP */
        0x00,
        0x00,
        0x18,
        0xFE, /* NOP; NOP; JR -2 */
    };
    bench *b = bench_new(code, sizeof code, 0);
    uint16_t stopped;
    unsigned i;

    for (i = 0; i < 20u; i++)
        gb_step(b->gb);
    stopped = pc(b);
    for (i = 0; i < 8u; i++)
        gb_serial_clock(b->gb, ((0x3Cu >> (7u - i)) & 1u) != 0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x3Cu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Eu);
    GBT_CHECK(t, serial_requested(b));
    for (i = 0; i < 20u; i++)
        gb_step(b->gb);
    GBT_CHECK(t, pc(b) == stopped);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"transfer takes 8 bits", test_transfer_takes_8_bits},
        {"SB shifts bit by bit", test_sb_shifts_bit_by_bit},
        {"bit start at the write and after each shift",
         test_bit_start_at_the_write_and_after_each_shift},
        {"bit end enters SB", test_bit_end_enters_sb},
        {"bit end sees the bit counted", test_bit_end_sees_the_bit_counted},
        {"SC rewrite is an edge then a start",
         test_sc_rewrite_is_an_edge_then_a_start},
        {"SB write starts no bit", test_sb_write_starts_no_bit},
        {"external clock never ends", test_external_clock_never_ends},
        {"SC write restarts the halving", test_sc_write_restarts_the_halving},
        {"serial out", test_serial_out},
        {"external pulse shifts", test_external_pulse_shifts},
        {"external pulse dropped when disabled",
         test_external_pulse_dropped_when_disabled},
        {"external pulse dropped on the internal clock",
         test_external_pulse_dropped_on_the_internal_clock},
        {"SC write restarts the external count",
         test_sc_write_restarts_the_external_count},
        {"external byte wakes HALT", test_external_byte_wakes_halt},
        {"external pulses in STOP", test_external_pulses_in_stop},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}

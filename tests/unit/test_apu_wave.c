/*
 * CH3, the wave channel (docs/research/phase-8.md, M7, D22 sixth step),
 * through the public API.
 *
 * Each case runs LD A,n / LDH (r),A pairs from $0100 with no boot ROM, so
 * the APU starts as the boot ROM leaves it (D15): powered, CH3 off, lf_div
 * at 1. Then it loops on JR -2. CH3 is observed through the level the
 * audio callback reports for it, NR52's CH3 flag and wave RAM read back
 * with gb_peek().
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE     0x8000u
#define MAX_EVENTS   32768u
#define NR30         0x1Au
#define NR31         0x1Bu
#define NR32         0x1Cu
#define NR33         0x1Du
#define NR34         0x1Eu
#define WAVE         0x30u
#define NR52_ADDR    0xFF26u
/* One length clock: every second DIV-APU event, 256 Hz (Pan Docs,
 * "DIV-APU"), 16,384 clocks. */
#define LENGTH_CLOCK 16384u

typedef struct event {
    uint64_t clock;
    gb_audio_what what;
    uint8_t value;
} event;

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    event events[MAX_EVENTS];
    size_t count;
    uint64_t last_clock; /* of any change reported */
    int backwards;       /* a change reported before an earlier one */
} bench;

typedef struct write {
    uint8_t reg; /* low byte of $FF10-$FF3F */
    uint8_t value;
} write;

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    bench *b = user;

    if (clock < b->last_clock)
        b->backwards = 1;
    b->last_clock = clock;
    if (what == GB_AUDIO_CH3 && b->count < MAX_EVENTS) {
        b->events[b->count].clock = clock;
        b->events[b->count].what = what;
        b->events[b->count].value = value;
        b->count++;
    }
}

static bench *bench_new_model(gb_model model)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.audio = on_audio;
    gb_set_callbacks(b->gb, &cb);
    return b;
}

static bench *bench_new(void)
{
    return bench_new_model(GB_MODEL_DMG_B);
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* Runs the writes from $0100 after a reset, then JR -2 until `clocks`
 * have run. */
static void run(bench *b, const write *w, size_t n, uint64_t clocks)
{
    size_t i, pc = 0x0100u;

    memset(b->rom, 0, sizeof b->rom);
    for (i = 0; i < n; i++) {
        b->rom[pc++] = 0x3Eu; /* LD A,n */
        b->rom[pc++] = w[i].value;
        b->rom[pc++] = 0xE0u; /* LDH (n),A */
        b->rom[pc++] = w[i].reg;
    }
    b->rom[pc++] = 0x18u; /* JR -2 */
    b->rom[pc] = 0xFEu;
    b->count = 0;
    gb_reset(b->gb);
    while (gb_clock_count(b->gb) < clocks)
        gb_step(b->gb);
}

/* Runs a ROM image already written from $0100 after a reset, until
 * `clocks` have run. */
static void run_rom(bench *b, uint64_t clocks)
{
    b->count = 0;
    b->last_clock = 0u;
    b->backwards = 0;
    gb_reset(b->gb);
    while (gb_clock_count(b->gb) < clocks)
        gb_step(b->gb);
}

/* Writes LD A,value; LDH (reg),A at pc. */
static size_t put_write(uint8_t *rom, size_t pc, uint8_t reg, uint8_t value)
{
    rom[pc++] = 0x3Eu;
    rom[pc++] = value;
    rom[pc++] = 0xE0u;
    rom[pc++] = reg;
    return pc;
}

static int ch3_on(const bench *b)
{
    return (gb_peek(b->gb, NR52_ADDR) & 4u) != 0u;
}

static uint8_t wave(const bench *b, unsigned i)
{
    return gb_peek(b->gb, (uint16_t)(0xFF30u + i));
}

/* Writes wave RAM's 16 bytes as given, then the setup that follows. */
static size_t with_wave(write *out, const uint8_t *bytes, const write *w,
                        size_t n)
{
    size_t i;

    for (i = 0; i < 16u; i++)
        out[i] = (write){(uint8_t)(WAVE + i), bytes[i]};
    for (i = 0; i < n; i++)
        out[16u + i] = w[i];
    return 16u + n;
}

static const uint8_t ramp[16] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xAB,
                                 0xCD, 0xEF, 0x01, 0x23, 0x45, 0x67,
                                 0x89, 0xAB, 0xCD, 0xEF};

/* Pan Docs ("Sound Channel 3"): CH3 plays wave RAM's 32 4-bit samples in
 * order, high nibble first, one every (2048 - period) APU cycles (2 MiHz);
 * after a trigger the first sample read is the second, index 1 (SameBoy
 * GB_apu_run(), 1060-1080: the index steps before each read). With period
 * $7F0 a sample lasts 16 APU cycles, 32 clocks, and the ramp gives levels
 * 1, 2, 3 ... 15, 0, 1 ... */
static void test_plays_wave_ram(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write play[] = {{NR30, 0x80u},
                                 {NR32, 0x20u}, /* volume 100% */
                                 {NR33, 0xF0u},
                                 {NR34, 0x87u}};
    write w[20];
    size_t i, n = with_wave(w, ramp, play, 4);
    unsigned level = 1u;
    int ordered = 1, spaced = 1;

    run(b, w, n, 6000u);
    GBT_CHECK(t, ch3_on(b));
    /* The trigger feeds the sample buffer's old byte (0, never read: no
     * change to report), and the ramp's levels follow. */
    GBT_CHECK(t, b->count > 40u);
    for (i = 0; i < 40u && i < b->count; i++) {
        if (b->events[i].value != level)
            ordered = 0;
        if (i > 0u && b->events[i].clock - b->events[i - 1u].clock != 32u)
            spaced = 0;
        level = (level + 1u) & 0xFu;
    }
    GBT_CHECK(t, ordered);
    GBT_CHECK(t, spaced);
    bench_free(b);
}

/* NR32 bits 6-5 shift the sample right by 4, 0, 1 or 2 (Pan Docs, "NR32";
 * SameBoy NR32, 2065-2069): with the ramp at 50% the levels run 0, 1, 1,
 * 2 ... 7, and muted CH3 stays at 0. */
static void test_output_level(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write half[] = {
        {NR30, 0x80u}, {NR32, 0x40u}, {NR33, 0xF0u}, {NR34, 0x87u}};
    static const write mute[] = {
        {NR30, 0x80u}, {NR32, 0x00u}, {NR33, 0xF0u}, {NR34, 0x87u}};
    write w[20];
    size_t i, n;
    unsigned top = 0u;

    n = with_wave(w, ramp, half, 4);
    run(b, w, n, 6000u);
    for (i = 0; i < b->count; i++)
        if (b->events[i].value > top)
            top = b->events[i].value;
    GBT_CHECK(t, top == 7u);
    n = with_wave(w, ramp, mute, 4);
    run(b, w, n, 6000u);
    for (i = 0; i < b->count; i++)
        GBT_CHECK(t, b->events[i].value == 0u);
    bench_free(b);
}

/* On a DMG the CPU reaches wave RAM while CH3 plays only on the APU cycle
 * CH3 reads it, and then reaches the byte CH3 reads, whatever its address
 * (Pan Docs, "Wave pattern RAM"; SameBoy GB_apu_read(), 1209-1218,
 * wave_form_just_read). With period $7FF CH3 reads a byte every APU cycle,
 * so a read always meets that window and returns the byte being played;
 * with period $000 a read meets $FF. */
static void test_read_while_playing(gbt_ctx *t)
{
    bench *b = bench_new();
    static const uint8_t same[16] = {0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A,
                                     0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A,
                                     0x5A, 0x5A, 0x5A, 0x5A};
    static const write fast[] = {{NR30, 0x80u}, {NR33, 0xFFu}, {NR34, 0x87u}};
    static const write slow[] = {{NR30, 0x80u}, {NR33, 0x00u}, {NR34, 0x80u}};
    write w[20];
    size_t n;

    n = with_wave(w, same, fast, 3);
    run(b, w, n, 4000u);
    GBT_CHECK(t, ch3_on(b));
    GBT_CHECK(t, wave(b, 0xFu) == 0x5Au);
    n = with_wave(w, same, slow, 3);
    run(b, w, n, 3000u);
    GBT_CHECK(t, ch3_on(b));
    GBT_CHECK(t, wave(b, 0xFu) == 0xFFu);
    bench_free(b);
}

/* The same window for writes (SameBoy GB_apu_write(), 1790-1796): with
 * period $7FF a write to $FF3F lands in the byte CH3 is reading, one of
 * the sixteen; after CH3 stops exactly one byte holds it. */
static void test_write_while_playing(gbt_ctx *t)
{
    static const uint8_t zero[16] = {0};
    static const write w0[] = {{NR30, 0x80u},
                               {NR33, 0xFFu},
                               {NR34, 0x87u},
                               {0x3Fu, 0xABu},
                               {NR30, 0x00u}};
    bench *b = bench_new();
    write w[21];
    size_t n = with_wave(w, zero, w0, 5);
    unsigned i, hits = 0u;

    run(b, w, n, 4000u);
    GBT_CHECK(t, !ch3_on(b));
    for (i = 0; i < 16u; i++)
        hits += wave(b, i) == 0xABu;
    GBT_CHECK(t, hits == 1u);
    bench_free(b);
}

/* A DMG retriggering CH3 on the APU cycle before it reads wave RAM
 * corrupts wave RAM's first bytes (Pan Docs, "Obscure Behavior"; SameBoy
 * NR34, 2084-2117, DMG-B's majority variant): with period $7FF the
 * countdown is 0 after every read, so a retrigger while CH3 plays always
 * corrupts. The block of 4 bytes CH3 is about to read is copied over bytes
 * 0-3 (its first byte the bitwise majority of itself, byte 0 and the next
 * byte read), or, in the first block, byte 0 takes that byte. Bytes 4-15
 * other than the block's first never change. From off, a trigger corrupts
 * nothing. */
static void test_retrigger_corrupts(gbt_ctx *t)
{
    static const uint8_t bytes[16] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55,
                                      0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB,
                                      0xCC, 0xDD, 0xEE, 0xFF};
    static const write again[] = {
        {NR30, 0x80u}, {NR33, 0xFFu}, {NR34, 0x87u}, {NR34, 0x87u}};
    static const write once[] = {
        {NR30, 0x80u}, {NR33, 0xFFu}, {NR34, 0x87u}, {NR30, 0x00u}};
    static const write stop = {NR30, 0x00u};
    bench *b = bench_new();
    write w[21];
    uint8_t got[16];
    size_t n;
    unsigned i, changed = 0u;

    n = with_wave(w, bytes, again, 4);
    w[n++] = stop;
    run(b, w, n, 4000u);
    for (i = 0; i < 16u; i++)
        got[i] = wave(b, i);
    for (i = 0; i < 16u; i++)
        changed += got[i] != bytes[i];
    GBT_CHECK(t, changed > 0u);
    for (i = 4; i < 16u; i++)
        if ((i & 3u) != 0u)
            GBT_CHECK(t, got[i] == bytes[i]);
    if (got[1] == bytes[1]) { /* first block: byte 0 took a byte 1-3 */
        GBT_CHECK(t, got[0] == bytes[1] || got[0] == bytes[2]
                         || got[0] == bytes[3]);
    } else { /* a later block over bytes 0-3 */
        unsigned k = (unsigned)(got[1] & 0xFu) - 1u;

        GBT_CHECK(t, k >= 4u && (k & 3u) == 0u);
        if (k >= 4u && (k & 3u) == 0u) {
            uint8_t a = bytes[0], x = bytes[k];
            int found = 0;

            for (i = k; i < k + 4u; i++) {
                uint8_t c = bytes[i];

                if (got[0] == (uint8_t)((a & x) | (a & c) | (x & c)))
                    found = 1;
            }
            GBT_CHECK(t, found);
            GBT_CHECK(t, got[k] == got[0]);
            GBT_CHECK(t, got[2] == bytes[k + 2u] && got[3] == bytes[k + 3u]);
        }
    }
    n = with_wave(w, bytes, once, 4);
    run(b, w, n, 4000u);
    for (i = 0; i < 16u; i++)
        GBT_CHECK(t, wave(b, i) == bytes[i]);
    bench_free(b);
}

/* The MGB's retrigger (docs/research/phase-12.md, M3, h; SameBoy NR34,
 * apu.c:2101, its author's Game Boy Light): always the source-byte
 * corruption, with no plain copy in the first block. There the block's
 * first byte is byte 0 itself, the majority of byte 0, byte 0 and the
 * byte about to be read is byte 0, and the block is copied over itself:
 * where a DMG-B's byte 0 takes a byte 1-3, the MGB's wave RAM does not
 * change. Past the first block both corrupt alike. CH3 plays at three
 * periods and is retriggered after 0-7 NOPs, so the retrigger meets a
 * read due in the first block and in later ones; `out` gets wave RAM
 * after CH3 is turned off. */
static void retrigger_on(gb_model model, uint8_t period_low, unsigned nops,
                         uint8_t *out)
{
    bench *b = bench_new_model(model);
    size_t pc = 0x0100u;
    unsigned i;

    memset(b->rom, 0, sizeof b->rom);
    pc = put_write(b->rom, pc, NR30, 0x00u);
    for (i = 0; i < 16u; i++)
        pc = put_write(b->rom, pc, (uint8_t)(0x30u + i),
                       (uint8_t)(0x11u * i ^ 0xA5u));
    pc = put_write(b->rom, pc, NR30, 0x80u);
    pc = put_write(b->rom, pc, NR33, period_low);
    pc = put_write(b->rom, pc, NR34, 0x87u);
    pc += nops; /* NOPs */
    pc = put_write(b->rom, pc, NR34, 0x87u);
    pc = put_write(b->rom, pc, NR30, 0x00u);
    b->rom[pc++] = 0x18u; /* JR -2 */
    b->rom[pc] = 0xFEu;
    run_rom(b, 4000u);
    for (i = 0; i < 16u; i++)
        out[i] = wave(b, i);
    bench_free(b);
}

static void test_retrigger_mgb(gbt_ctx *t)
{
    static const uint8_t periods[] = {0xFFu, 0xFEu, 0xFDu, 0xFCu, 0xF8u};
    unsigned p, nops, i, copies = 0u, blocks = 0u;

    for (p = 0; p < sizeof periods; p++)
        for (nops = 0; nops < 8u; nops++) {
            uint8_t dmg[16], mgb[16], was[16];
            int first, same = 1, unchanged = 1;

            retrigger_on(GB_MODEL_DMG_B, periods[p], nops, dmg);
            retrigger_on(GB_MODEL_MGB, periods[p], nops, mgb);
            for (i = 0; i < 16u; i++) {
                was[i] = (uint8_t)(0x11u * i ^ 0xA5u);
                same = same && dmg[i] == mgb[i];
                unchanged = unchanged && mgb[i] == was[i];
            }
            /* The DMG-B's plain copy: byte 0 alone took a byte 1-3. */
            first =
                dmg[0] != was[0] && dmg[1] == was[1]
                && (dmg[0] == was[1] || dmg[0] == was[2] || dmg[0] == was[3]);
            if (first) {
                copies++;
                GBT_CHECK(t, unchanged);
            } else {
                blocks += dmg[1] != was[1];
                GBT_CHECK(t, same);
            }
        }
    GBT_CHECK(t, copies > 0u);
    GBT_CHECK(t, blocks > 0u);
}

/* CH3's length counts 256 steps, not 64 (Pan Docs, "Length timer"): from
 * length 0 a trigger loads 256, so CH3 still plays after 64 length clocks
 * and stops after 256. */
static void test_length_256(gbt_ctx *t)
{
    static const write w[] = {
        {NR30, 0x80u}, {NR31, 0x00u}, {NR33, 0x00u}, {NR34, 0xC0u}};
    bench *b = bench_new();

    run(b, w, 4, 70u * LENGTH_CLOCK);
    GBT_CHECK(t, ch3_on(b));
    run(b, w, 4, 258u * LENGTH_CLOCK);
    GBT_CHECK(t, !ch3_on(b));
    bench_free(b);
}

/* After CH3's length runs out with its DAC on, a DMG keeps clocking its
 * reads, which meet the wave bus pulled high (SameBoy
 * read_wave_sample_bus(), 873-883, PR #790): the sample buffer fills with
 * $FF, so a retrigger feeds level 15 at once, before its first read of
 * wave RAM, which is all 0. */
static void test_expired_reads_bus_high(gbt_ctx *t)
{
    static const uint8_t zero[16] = {0};
    static const write w0[] = {{NR30, 0x80u},
                               {NR32, 0x20u},
                               {NR31, 0xFEu}, /* length 2 */
                               {NR33, 0xF0u},
                               {NR34, 0xC7u}};
    /* About 84,000 clocks, past three length clocks (a trigger enabling
     * length may clock it once at once, which leaves 1), then a
     * retrigger: LD BC,3000; DEC BC; LD A,B; OR C; JR NZ,-5; LD A,$87;
     * LDH (NR34),A; JR -2. */
    static const uint8_t tail[] = {0x01u, 0xB8u, 0x0Bu, 0x0Bu, 0x78u,
                                   0xB1u, 0x20u, 0xFBu, 0x3Eu, 0x87u,
                                   0xE0u, NR34,  0x18u, 0xFEu};
    bench *b = bench_new();
    write w[21];
    size_t i, pc = 0x0100u, n = with_wave(w, zero, w0, 5);
    int off = 0, high = 0;

    memset(b->rom, 0, sizeof b->rom);
    for (i = 0; i < n; i++) {
        b->rom[pc++] = 0x3Eu; /* LD A,n */
        b->rom[pc++] = w[i].value;
        b->rom[pc++] = 0xE0u; /* LDH (n),A */
        b->rom[pc++] = w[i].reg;
    }
    memcpy(b->rom + pc, tail, sizeof tail);
    b->count = 0;
    gb_reset(b->gb);
    while (gb_clock_count(b->gb) < 70000u)
        gb_step(b->gb);
    off = !ch3_on(b);
    while (gb_clock_count(b->gb) < 110000u)
        gb_step(b->gb);
    GBT_CHECK(t, off);
    GBT_CHECK(t, ch3_on(b));
    for (i = 0; i < b->count; i++)
        if (b->events[i].value == 15u)
            high = 1;
    GBT_CHECK(t, high);
    bench_free(b);
}

/* A trigger with the DAC off leaves CH3 off but triggered; turning the
 * DAC on then lets its reads go on against the wave bus pulled high
 * (SameBoy GB_apu_run(), 1081-1099; read_wave_sample_bus(), 873-883),
 * which fill the sample buffer with $FF. gb-c runs the APU after each
 * instruction, so with 3-M-cycle instructions a run is 6 APU cycles. A
 * read on a run's first cycle follows a run that ended with it due, and
 * one on its last cycle is left to the next run: both become late reads.
 * Periods $700, $701 and $702 put the first read on three neighbouring
 * cycles, so at least one lands inside a run and must fill the buffer at
 * once. Each retrigger, 50 instructions later and before the second read,
 * feeds the buffer's high nibble, level 15, though wave RAM is all 0
 * (independent review of PR #111, S3). */
static void test_bus_read_inside_a_run(gbt_ctx *t)
{
    static const uint8_t zero[16] = {0};
    bench *b = bench_new();
    unsigned lo;

    for (lo = 0; lo < 3u; lo++) {
        const write w0[] = {{NR32, 0x20u},
                            {NR30, 0x00u},
                            {NR33, (uint8_t)lo},
                            {NR34, 0x87u}, /* DAC off: triggered */
                            {NR30, 0x80u}};
        write w[21];
        size_t i, pc = 0x0100u, n = with_wave(w, zero, w0, 5);
        int high = 0;

        memset(b->rom, 0, sizeof b->rom);
        for (i = 0; i < n; i++)
            pc = put_write(b->rom, pc, w[i].reg, w[i].value);
        for (i = 0; i < 50u; i++) {
            b->rom[pc++] = 0x21u; /* LD HL,$0000: 3 M-cycles, one run */
            pc += 2u;
        }
        pc = put_write(b->rom, pc, NR34, 0x87u);
        b->rom[pc++] = 0x18u; /* JR -2 */
        b->rom[pc] = 0xFEu;
        run_rom(b, 3000u);
        GBT_CHECK(t, ch3_on(b));
        for (i = 0; i < b->count; i++)
            if (b->events[i].value == 15u)
                high = 1;
        GBT_CHECK(t, high);
    }
    bench_free(b);
}

/* The audio callback reports changes in clock order (gb.h), also when a
 * late read of the wave bus feeds CH3 in the same run as CH1's duty steps.
 * CH3 is put on the high bus with period $7FF, whose countdown is 0 after
 * every read, so each retrigger leaves a late read due on the next run's
 * second APU cycle (SameBoy GB_apu_run(), 944-956, 1097-1099); wave RAM
 * byte 14, which NR34's address selects, holds $50, so the late read
 * changes CH3's level. CH1 plays a 50% duty at period $7FF, a change every
 * 4 M-cycles, and 0-7 NOPs move each retrigger across its phases
 * (independent review of PR #111, S4). On a single-speed DMG the pulse
 * steps fall on that same second cycle (lf_div is always 1), so the
 * order of the two within a run shows in no clock; the check guards the
 * order the run gives. */
static void test_late_read_in_clock_order(gbt_ctx *t)
{
    static const uint8_t bytes[16] = {0, 0, 0, 0, 0, 0, 0,    0,
                                      0, 0, 0, 0, 0, 0, 0x50, 0};
    static const write w0[] = {
        {0x11u, 0x80u},                 /* NR11: duty 50% */
        {0x12u, 0xF0u},                 /* NR12: volume 15 */
        {0x13u, 0xFFu}, {0x14u, 0x87u}, /* CH1, period $7FF */
        {NR32, 0x20u},  {NR33, 0xFFu}};
    bench *b = bench_new();
    write w[22];
    size_t i, pc = 0x0100u, n = with_wave(w, bytes, w0, 6);
    unsigned d;
    int late = 0;

    memset(b->rom, 0, sizeof b->rom);
    for (i = 0; i < n; i++)
        pc = put_write(b->rom, pc, w[i].reg, w[i].value);
    for (d = 0; d < 8u; d++) {
        pc = put_write(b->rom, pc, NR30, 0x00u);
        pc = put_write(b->rom, pc, NR34, 0x87u); /* DAC off: triggered */
        pc = put_write(b->rom, pc, NR30, 0x80u); /* the high bus */
        pc += d;                                 /* NOPs */
        pc = put_write(b->rom, pc, NR34, 0x87u);
        pc += 20u;
    }
    b->rom[pc++] = 0x18u; /* JR -2 */
    b->rom[pc] = 0xFEu;
    run_rom(b, 4000u);
    for (i = 0; i < b->count; i++)
        if (b->events[i].value == 5u)
            late = 1;
    GBT_CHECK(t, late);
    GBT_CHECK(t, !b->backwards);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"CH3 plays wave RAM's samples in order", test_plays_wave_ram},
        {"NR32 shifts the sample", test_output_level},
        {"wave RAM reads reach CH3's byte while it plays",
         test_read_while_playing},
        {"wave RAM writes reach CH3's byte while it plays",
         test_write_while_playing},
        {"a retrigger corrupts wave RAM", test_retrigger_corrupts},
        {"the MGB's retrigger never plain-copies", test_retrigger_mgb},
        {"CH3's length counts 256", test_length_256},
        {"an expired CH3 reads the bus high", test_expired_reads_bus_high},
        {"a high-bus read inside a run fills the buffer",
         test_bus_read_inside_a_run},
        {"a late read is reported in clock order",
         test_late_read_in_clock_order},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

/*
 * The synthetic ROM on one to four real consoles
 * (docs/research/phase-17.md, D7.3, and its gate): they connect, exchange
 * and return to the ping, and what each one saw, byte by byte, is what the
 * protocol says it must see. The bytes expected are written out here from
 * the protocol (Pan Docs, "4-Player Adapter"; phase-17.md, M5), not taken
 * from the library.
 */
#include "adapter_rom.h"
#include "bench.h"
#include "rom.h"

#include <string.h>

#include "gbt.h"

#define PORTS      GB_DMG07_PORTS
#define ALL        0x0Fu
#define SECOND     4194304u
#define MAX_BYTES  0x1000u
#define NEVER      0xFFu
#define MAX_ROUNDS 3u

/* A round: a ping and the transmission after it. */
typedef struct round_plan {
    uint8_t there; /* bit n: port n's console is connected */
    /* Consoles whose block nobody can foretell: they were plugged in in
     * the middle of a transmission. */
    uint8_t unknown;
    /* The console of this port is unplugged as this packet of the
     * transmission starts. */
    uint8_t leaver, leaves_at;
} round_plan;

/* A log, or what one must hold; known is 0 where any byte will do. */
typedef struct stream {
    uint8_t byte[MAX_BYTES];
    uint8_t known[MAX_BYTES];
    unsigned length;
} stream;

static void put(stream *s, unsigned byte, int known)
{
    if (s->length == MAX_BYTES)
        return;
    s->byte[s->length] = (uint8_t)byte;
    s->known[s->length++] = (uint8_t)known;
}

/* A ping packet for port: the connected consoles as its first two status
 * bytes show them, and as its third does. */
static void put_ping(stream *s, unsigned port, unsigned before, unsigned after)
{
    put(s, 0xFEu, 1);
    put(s, before << 4 | (port + 1u), 1);
    put(s, before << 4 | (port + 1u), 1);
    put(s, after << 4 | (port + 1u), 1);
}

/* Byte i of port's block in packet k. The first packet carries what the
 * ping left in the adapter's buffer: the last four replies, which are
 * three $AA and the size from the console that asked (measured) and the
 * usual ones from the others. The packets after it carry the data that
 * port sent in the one before, and packet PACKETS + 1 the $FF of the
 * console that asked to go back. */
static unsigned block_byte(const adapter_rom_settings *set,
                           const round_plan *plan, unsigned port, unsigned k,
                           unsigned i)
{
    const uint8_t usual[4] = {0x88, 0x88, set->rate, set->size};
    const uint8_t asks[4] = {0xAA, 0xAA, 0xAA, set->size};

    if (!(plan->there >> port & 1u)
        || (plan->leaver == port && k > plan->leaves_at))
        return 0x00u;
    if (k == 0u)
        return port + 1u == set->start ? asks[i] : usual[i];
    if (k == set->packets + 1u && port + 1u == set->back)
        return 0xFFu;
    return adapter_rom_data(port, (k - 1u) * set->size + i);
}

/* The transmission of a round, from the first $CC to the last $FF. The
 * request goes out in packet PACKETS. With a size of 1 or 2 the return
 * comes next; with 3 or 4, after one more packet (measured, O1). */
static void put_transmission(stream *s, const adapter_rom_settings *set,
                             const round_plan *plan)
{
    unsigned packets = set->packets + (set->size > 2u ? 2u : 1u);
    unsigned k, port, i;

    for (i = 0; i < 4u; i++)
        put(s, 0xCCu, 1);
    for (k = 0; k < packets; k++) {
        for (port = 0; port < PORTS; port++) {
            for (i = 0; i < set->size; i++)
                put(s, block_byte(set, plan, port, k, i),
                    !(plan->unknown >> port & 1u));
        }
    }
    for (i = 0; i < 4u * set->size; i++)
        put(s, 0xFFu, 1);
}

/* What port's console sees from the ping of round first on: every
 * console is in step by then, so the ping's packets are PINGS and the
 * first shows them all in its third status byte. */
static void put_rounds(stream *s, const adapter_rom_settings *set,
                       const round_plan *plan, unsigned first, unsigned rounds,
                       unsigned port)
{
    unsigned r, k;

    for (r = first; r < rounds; r++) {
        for (k = 0; k < set->pings; k++)
            put_ping(s, port, k == 0u ? 0u : plan[r].there, plan[r].there);
        put_transmission(s, set, &plan[r]);
    }
}

/* The console's log so far. */
static void read_log(stream *s, const gb_core_t *gb)
{
    gb_cpu_regs regs;
    unsigned i;

    gb_get_cpu_regs(gb, &regs);
    s->length = ((unsigned)regs.h << 8 | regs.l) - ADAPTER_ROM_LOG;
    if (s->length > MAX_BYTES)
        s->length = 0u;
    for (i = 0; i < s->length; i++)
        s->byte[i] = gb_peek(gb, (uint16_t)(ADAPTER_ROM_LOG + i));
}

/* Whether the log holds want from its byte at on. */
static int holds(const stream *log, unsigned at, const stream *want)
{
    unsigned i;

    if (want->length == 0u || want->length == MAX_BYTES
        || at + want->length > log->length)
        return 0;
    for (i = 0; i < want->length; i++) {
        if (want->known[i] && log->byte[at + i] != want->byte[i])
            return 0;
    }
    return 1;
}

/* The first ping, while the consoles arrive: whole packets with the
 * console's number, whose bits only grow and end at there. Returns where
 * the first $CC is, or 0 if anything else came. */
static unsigned first_ping(const stream *log, unsigned port, unsigned there)
{
    unsigned at = 0, i, bits = 0;

    /* A console plugged in in the middle of a byte loses bits until its
     * eighth falls on a byte's end. */
    while (at + 4u <= log->length
           && !(log->byte[at] == 0xFEu
                && (log->byte[at + 1u] & 0x0Fu) == port + 1u
                && (log->byte[at + 2u] & 0x0Fu) == port + 1u))
        at++;
    if (at > (port == 0u ? 0u : 24u))
        return 0u;
    while (at + 4u <= log->length && log->byte[at] == 0xFEu) {
        for (i = 1; i < 4u; i++) {
            unsigned status = log->byte[at + i];

            if ((status & 0x0Fu) != port + 1u || (bits & ~(status >> 4)) != 0u)
                return 0u;
            bits = status >> 4;
        }
        at += 4u;
    }
    return bits == there && at < log->length && log->byte[at] == 0xCCu ? at
                                                                       : 0u;
}

/* Plugs in the consoles of the first n ports, one packet of the ping and
 * a bit apart, each some clocks into its program. */
static void plug_in(bench *b, const uint8_t *rom, const gb_model *model,
                    unsigned n)
{
    unsigned port;

    for (port = 0; port < n; port++) {
        bench_plug(b, port, model[port], rom, GBSC_ROM_SIZE,
                   5000u + 3001u * port);
        bench_run(b, 73331u);
    }
}

static const gb_model dmg[PORTS] = {GB_MODEL_DMG_B, GB_MODEL_DMG_B,
                                    GB_MODEL_DMG_B, GB_MODEL_DMG_B};

/* Checks the logs of the first n consoles, there from the first ping, over
 * the rounds of plan. */
static void check_logs(gbt_ctx *t, const bench *b, unsigned n,
                       const adapter_rom_settings *set, const round_plan *plan,
                       unsigned rounds, unsigned left)
{
    static stream log, want;
    unsigned port, at;

    for (port = 0; port < n; port++) {
        if (left >> port & 1u)
            continue;
        read_log(&log, b->gb[port]);
        at = first_ping(&log, port, plan[0].there);
        GBT_CHECK(t, at != 0u);
        want.length = 0u;
        put_transmission(&want, set, &plan[0]);
        put_rounds(&want, set, plan, 1u, rounds, port);
        GBT_CHECK(t, holds(&log, at, &want));
    }
}

/* The clocks a packet of the transmission takes, from M6's rule: a floor
 * set by the rate's low half, or its bytes at a step set by the high one
 * and a tail, whichever is longer. In hundredths of a microsecond. */
static uint32_t packet_clocks(const adapter_rom_settings *set)
{
    uint64_t least = 1699200u + (set->rate & 15u) * 99750u;
    uint64_t step = 100200u + (set->rate >> 4) * 10507u;
    uint64_t bytes = 4u * set->size * step + 38400u;

    return (uint32_t)((bytes > least ? bytes : least) * SECOND / 100000000u);
}

/* Two packets of the first transmission take the time of the rate sent,
 * but for the program's own loop. */
static void check_rate(gbt_ctx *t, bench *b, const adapter_rom_settings *set)
{
    uint64_t start, taken, want = 2u * (uint64_t)packet_clocks(set);

    GBT_CHECK(t, bench_until(b, 0u, ADAPTER_ROM_PACKETS, 1u, 4u * SECOND));
    start = gb_clock_count(b->gb[0]);
    GBT_CHECK(t, bench_until(b, 0u, ADAPTER_ROM_PACKETS, 3u, SECOND));
    taken = gb_clock_count(b->gb[0]) - start;
    GBT_CHECK(t, taken + 500u > want && taken < want + 500u);
}

/* n consoles, two rounds, with each size; the last console asks for the
 * transmission and the first to go back, or the other way round. */
static void run_consoles(gbt_ctx *t, unsigned n, const gb_model *model)
{
    /* What F1 Pole Position, Uno and Top Rank Tennis send (phase-17.md,
     * "The settings games send"), and a size of 2, which no game of that
     * list has. */
    static const uint8_t rate_size[][2] = {
        {0x00, 4}, {0x60, 1}, {0x85, 3}, {0x11, 2}};
    static uint8_t rom[GBSC_ROM_SIZE];
    unsigned i, there = (1u << n) - 1u;

    for (i = 0; i < GBT_COUNT(rate_size); i++) {
        adapter_rom_settings set = {
            rate_size[i][0], rate_size[i][1], 6, 3, 1, 1};
        round_plan plan[2] = {{0, 0, NEVER, 0}, {0, 0, NEVER, 0}};
        bench b;

        *(i % 2u ? &set.start : &set.back) = (uint8_t)n;
        plan[0].there = plan[1].there = (uint8_t)there;
        adapter_rom_make(rom, &set);
        bench_init(&b);
        plug_in(&b, rom, model, n);
        check_rate(t, &b, &set);
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_ROUNDS, 2u, 4u * SECOND));
        /* Every console takes the byte that port 0's has just taken. */
        bench_run(&b, 1000u);
        check_logs(t, &b, n, &set, plan, 2u, 0u);
        bench_free(&b);
    }
}

static void test_one_console(gbt_ctx *t)
{
    run_consoles(t, 1u, dmg);
}

static void test_two_consoles(gbt_ctx *t)
{
    run_consoles(t, 2u, dmg);
}

static void test_three_consoles(gbt_ctx *t)
{
    run_consoles(t, 3u, dmg);
}

static void test_four_consoles(gbt_ctx *t)
{
    run_consoles(t, 4u, dmg);
}

/* The adapter is wired and knows no models (D6). */
static void test_four_models(gbt_ctx *t)
{
    static const gb_model model[PORTS] = {GB_MODEL_MGB, GB_MODEL_SGB2,
                                          GB_MODEL_CGB_E, GB_MODEL_AGB_A};

    run_consoles(t, 4u, model);
}

/* One of four consoles leaves in the transmission: its block is zeros from
 * the packet after, for all the others, and the next ping does not show
 * it. It is switched on again and plugged in in the middle of the second
 * transmission, which it cannot follow, and the third round has the four
 * again. */
static void test_a_console_leaves_and_comes_back(gbt_ctx *t)
{
    static uint8_t rom[GBSC_ROM_SIZE];
    static stream log, want;
    unsigned size, at;

    for (size = 1u; size <= 4u; size++) {
        unsigned who = 1u + size % 3u;
        const adapter_rom_settings set = {0x20, (uint8_t)size, 8, 6, 1, 1};
        const round_plan plan[MAX_ROUNDS] = {
            {ALL, 0, (uint8_t)who, 3},
            {(uint8_t)(ALL & ~(1u << who)), (uint8_t)(1u << who), NEVER, 0},
            {ALL, 0, NEVER, 0}};
        bench b;

        adapter_rom_make(rom, &set);
        bench_init(&b);
        plug_in(&b, rom, dmg, PORTS);
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_PACKETS, 3u, 2u * SECOND));
        bench_unplug(&b, who);
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_ROUNDS, 1u, SECOND));
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_PACKETS, 0u, SECOND));
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_PACKETS, 2u, SECOND));
        /* Into the middle of a byte. */
        while (b.hub.bit != 4u)
            (void)gb_dmg07_step(&b.hub);
        bench_plug(&b, who, GB_MODEL_DMG_B, rom, sizeof rom, 5000u);
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_ROUNDS, 3u, 3u * SECOND));
        bench_run(&b, 1000u);
        check_logs(t, &b, PORTS, &set, plan, MAX_ROUNDS, 1u << who);

        /* The one that came back sees the third round whole. */
        read_log(&log, b.gb[who]);
        want.length = 0u;
        put_rounds(&want, &set, plan, 2u, MAX_ROUNDS, who);
        for (at = 0; at < log.length && !holds(&log, at, &want); at++)
            continue;
        GBT_CHECK(t, at + want.length == log.length);
        bench_free(&b);
    }
}

/* One leaves as a ping packet starts: that packet still shows it and the
 * next one does not. It is back as a later one starts, and that packet's
 * third status byte shows it. */
static void test_a_console_leaves_the_ping(gbt_ctx *t)
{
    static const adapter_rom_settings set = {0x00, 1, 40, 5, 1, 1};
    static uint8_t rom[GBSC_ROM_SIZE];
    static stream log, want;
    unsigned who, port;

    adapter_rom_make(rom, &set);
    for (who = 1u; who < PORTS; who++) {
        unsigned rest = ALL & ~(1u << who);
        bench b;

        bench_init(&b);
        plug_in(&b, rom, dmg, PORTS);
        /* PINGS changes with a packet's first byte: 9 is the tenth packet
         * about to start once the ninth's last byte has gone out. */
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_PINGS, 9u, SECOND));
        bench_run(&b, 4u * 6497u);
        bench_unplug(&b, who);
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_PINGS, 12u, SECOND));
        bench_run(&b, 4u * 6497u);
        bench_plug(&b, who, GB_MODEL_DMG_B, rom, sizeof rom, 5000u);
        GBT_CHECK(t, bench_until(&b, 0u, ADAPTER_ROM_PINGS, 15u, SECOND));
        bench_run(&b, 1000u);
        for (port = 0; port < PORTS; port++) {
            if (port == who)
                continue;
            read_log(&log, b.gb[port]);
            want.length = 0u;
            put_ping(&want, port, ALL, ALL); /* the ninth */
            put_ping(&want, port, ALL, ALL);
            put_ping(&want, port, rest, rest);
            put_ping(&want, port, rest, rest);
            put_ping(&want, port, rest, ALL); /* the thirteenth */
            put_ping(&want, port, ALL, ALL);
            put(&want, 0xFEu, 1);
            GBT_CHECK(t, log.length >= want.length
                             && holds(&log, log.length - want.length, &want));
        }
        bench_free(&b);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"one console", test_one_console},
        {"two consoles", test_two_consoles},
        {"three consoles", test_three_consoles},
        {"four consoles", test_four_consoles},
        {"four models", test_four_models},
        {"a console leaves and comes back",
         test_a_console_leaves_and_comes_back},
        {"a console leaves the ping", test_a_console_leaves_the_ping},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

/*
 * The Four Player Adapter library, rule by rule (include/gb/gb_dmg07.h;
 * docs/research/phase-17.md, M4-M7, D3-D6, "Step 2 as built"), over fake
 * consoles whose replies each test chooses (fake_core.h). The captures of
 * a real adapter are replayed apart (replay.c), and the core's own port
 * is in test_dmg07_core.c.
 *
 * The expected times are the dossier's, in milliseconds, not the
 * library's constants in clocks.
 */
#include "gb/gb_dmg07.h"

#include <string.h>

#include "fake_core.h"
#include "gbt.h"

typedef struct bench {
    gb_dmg07_t hub;
    gb_core_t gb[GB_DMG07_PORTS];
    /* The bytes of the last exchange, by port. */
    uint8_t got[GB_DMG07_PORTS];
} bench;

static void keep(gb_core_t *gb, uint8_t received)
{
    *(uint8_t *)gb->user = received;
}

/* An adapter with a console on each port whose bit of ports is set. */
static void bench_init(bench *b, unsigned ports)
{
    unsigned i;

    memset(b, 0, sizeof *b);
    gb_dmg07_init(&b->hub);
    for (i = 0; i < GB_DMG07_PORTS; i++) {
        fake_core_init(&b->gb[i], GB_MODEL_DMG_B);
        b->gb[i].until = &b->hub.left[i];
        b->gb[i].byte = keep;
        b->gb[i].user = &b->got[i];
        if (ports >> i & 1u)
            (void)gb_dmg07_plug(&b->hub, i, &b->gb[i]);
    }
}

/* Runs one byte, in which every console sends its reply. */
static void run_byte(bench *b)
{
    unsigned long bytes = b->gb[0].bytes;

    while (b->gb[0].bytes == bytes)
        (void)gb_dmg07_step(&b->hub);
}

/* A byte in which port n sends r<n>; returns what port 0 received. */
static uint8_t swap4(bench *b, uint8_t r0, uint8_t r1, uint8_t r2, uint8_t r3)
{
    b->gb[0].reply = r0;
    b->gb[1].reply = r1;
    b->gb[2].reply = r2;
    b->gb[3].reply = r3;
    run_byte(b);
    return b->got[0];
}

/* A byte in which port sends reply and the others zero. */
static uint8_t swap(bench *b, unsigned port, uint8_t reply)
{
    unsigned i;

    for (i = 0; i < GB_DMG07_PORTS; i++)
        b->gb[i].reply = i == port ? reply : 0u;
    run_byte(b);
    return b->got[0];
}

/* A ping packet in which every port of who answers, port 0 with rate, and
 * port 0's size, the last packet's reply, comes first. Returns the last
 * status byte. */
static uint8_t ping(bench *b, unsigned who, uint8_t size, uint8_t rate)
{
    uint8_t r[4];
    unsigned i;

    (void)swap(b, 0u, size);
    for (i = 0; i < 4u; i++)
        r[i] = who >> i & 1u ? 0x88u : 0u;
    (void)swap4(b, r[0], r[1], r[2], r[3]);
    (void)swap4(b, r[0], r[1], r[2], r[3]);
    return swap(b, 0u, rate);
}

/* Four bytes received by port 0, which sends zeros. */
static int next4(bench *b, unsigned a, unsigned c, unsigned d, unsigned e)
{
    int ok = swap(b, 0u, 0u) == a;

    ok &= swap(b, 0u, 0u) == c;
    ok &= swap(b, 0u, 0u) == d;
    ok &= swap(b, 0u, 0u) == e;
    return ok;
}

/* From the ping, connects who and asks for the transmission from port;
 * the next byte is the first data packet's. */
static void start(bench *b, unsigned who, unsigned port, uint8_t size,
                  uint8_t rate)
{
    unsigned i;

    (void)ping(b, who, size, rate);
    (void)swap(b, 0u, size);
    for (i = 0; i < 3u; i++)
        (void)swap(b, port, 0xAAu);
    for (i = 0; i < 4u; i++)
        (void)swap(b, port, 0u);
}

/* Bytes that pass with nobody asking for anything. */
static void idle(bench *b, unsigned bytes)
{
    while (bytes-- > 0u)
        (void)swap(b, 0u, 0u);
}

/* Clocks from the first pulse of the byte before to the last byte's. */
static uint32_t step_of(const bench *b)
{
    return (uint32_t)(b->gb[0].first - b->gb[0].before);
}

/* The time from the first pulse of a packet to the next one's, whose
 * bytes are count and which comes next. */
static uint32_t period_of(bench *b, unsigned count)
{
    uint64_t first;

    (void)swap(b, 0u, 0u);
    first = b->gb[0].first;
    idle(b, count);
    return (uint32_t)(b->gb[0].first - first);
}

/* Whether clocks are us microseconds, to within 25 (105 clocks). */
static int is_us(uint32_t clocks, uint32_t us)
{
    uint64_t want = (uint64_t)us * GB_CLOCK_HZ / 1000000u;

    return clocks + 105u >= want && clocks <= want + 105u;
}

/* --- The ping (M5) -------------------------------------------------------- */

/* $FE and three status bytes: the port's number in bits 0-2, and nobody
 * connected (Pan Docs, "Ping Packet Fields"). */
static void test_the_ping_tells_each_port_its_number(gbt_ctx *t)
{
    bench b;
    unsigned packet, byte, port;

    bench_init(&b, 15u);
    for (packet = 0; packet < 3u; packet++) {
        for (byte = 0; byte < 4u; byte++) {
            run_byte(&b);
            for (port = 0; port < 4u; port++)
                GBT_CHECK(t, b.got[port] == (byte == 0u ? 0xFEu : port + 1u));
        }
    }
}

/* Both $88 connect a port, and the third status byte of the same packet
 * shows it (measured: FE 01 01 11). */
static void test_two_answers_connect_in_the_same_packet(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 1u);
    GBT_CHECK(t, next4(&b, 0xFE, 0x01, 0x01, 0x01));
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xFEu);
    GBT_CHECK(t, swap(&b, 0u, 0x88) == 0x01u);
    GBT_CHECK(t, swap(&b, 0u, 0x88) == 0x01u);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0x11u);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xFEu);
    GBT_CHECK(t, swap(&b, 0u, 0x88) == 0x11u);

    /* One of the two is not enough, whichever it is. */
    bench_init(&b, 1u);
    (void)swap(&b, 0u, 0x00);
    (void)swap(&b, 0u, 0x88);
    (void)swap(&b, 0u, 0x89);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0x01u);
    (void)swap(&b, 0u, 0x88);
    (void)swap(&b, 0u, 0x08);
    (void)swap(&b, 0u, 0x88);
    GBT_CHECK(t, swap(&b, 0u, 0x88) == 0x01u);
    GBT_CHECK(t, next4(&b, 0xFE, 0x01, 0x01, 0x01));
}

/* The bits of the four, in every combination, with port 0's or without
 * (Pan Docs: "FE 62 62 62" for player 2 with players 2 and 3). */
static void test_every_port_connects_by_itself(gbt_ctx *t)
{
    unsigned who, port;

    for (who = 0; who < 16u; who++) {
        bench b;

        bench_init(&b, 15u);
        (void)ping(&b, who, 0u, 0u);
        for (port = 0; port < 4u; port++)
            GBT_CHECK(t, b.got[port] == (who << 4 | (port + 1u)));
    }
}

/* A console that stops answering loses its bit at the end of the packet,
 * not before (D5; unmeasured), whether it misses one answer or both. */
static void test_a_silent_console_is_dropped_at_the_packets_end(gbt_ctx *t)
{
    unsigned missed;

    for (missed = 1; missed < 4u; missed++) {
        bench b;

        bench_init(&b, 3u);
        GBT_CHECK(t, ping(&b, 3u, 1u, 0u) == 0x31u);
        (void)swap(&b, 0u, 1u);
        GBT_CHECK(t, swap4(&b, 0x88, missed & 1u ? 0u : 0x88u, 0, 0) == 0x31u);
        GBT_CHECK(t, swap4(&b, 0x88, missed & 2u ? 0u : 0x88u, 0, 0) == 0x31u);
        GBT_CHECK(t, swap(&b, 0u, 0u) == 0x31u);
        GBT_CHECK(t, swap(&b, 0u, 1u) == 0xFEu);
        GBT_CHECK(t, swap(&b, 0u, 0x88) == 0x11u);
    }
    {
        bench b;

        /* Port 0's as any other's. */
        bench_init(&b, 3u);
        GBT_CHECK(t, ping(&b, 3u, 1u, 0u) == 0x31u);
        GBT_CHECK(t, ping(&b, 2u, 1u, 0u) == 0x31u);
        GBT_CHECK(t, next4(&b, 0xFE, 0x21, 0x21, 0x21));
    }
}

/* The rate comes with the third status byte and rules from the next
 * packet; only its low half counts in the ping: 16.992 ms and 0.9975 more
 * for each unit, bytes 1.549 ms apart (M6). */
static void test_the_rate_sets_the_pings_period(gbt_ctx *t)
{
    unsigned rate;

    for (rate = 1; rate < 256u; rate++) {
        bench b;
        uint64_t first;

        bench_init(&b, 1u);
        idle(&b, 4u);
        first = b.gb[0].first;
        (void)ping(&b, 1u, 0u, (uint8_t)rate);
        GBT_CHECK(t, is_us(step_of(&b), 1549u));
        first = b.gb[0].first - first; /* 3 bytes back, 1 packet on */
        GBT_CHECK(t, is_us((uint32_t)first, 16992u));
        idle(&b, 1u);
        /* The packet that brought it keeps the old period. */
        GBT_CHECK(t, is_us(step_of(&b), 16992u - 3u * 1549u));
        idle(&b, 3u);
        GBT_CHECK(t, is_us(step_of(&b), 1549u));
        idle(&b, 1u);
        GBT_CHECK(t, is_us(step_of(&b),
                           16992u + (rate & 15u) * 9975u / 10u - 3u * 1549u));
    }
}

/* A rate of $00 leaves the one there was (Pan Docs, "RATE Setting"), and
 * only port 0's counts, once it is connected (unmeasured). */
static void test_whose_rate_counts(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 3u);
    (void)ping(&b, 3u, 1u, 0x05);
    (void)ping(&b, 3u, 1u, 0x00);
    (void)ping(&b, 3u, 1u, 0x00);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 4988u));

    /* Port 1's. */
    bench_init(&b, 3u);
    (void)ping(&b, 3u, 1u, 0x00);
    (void)swap(&b, 0u, 1u);
    (void)swap4(&b, 0x88, 0x88, 0, 0);
    (void)swap4(&b, 0x88, 0x88, 0, 0);
    (void)swap4(&b, 0x00, 0x0F, 0, 0);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u));

    /* Port 0's with no answer before it. */
    bench_init(&b, 1u);
    (void)ping(&b, 0u, 1u, 0x0F);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u));
}

/* --- The change to the transmission (M5) ---------------------------------- */

/* Three $AA in a packet, and the next one is $CC four times; two are not
 * enough, nor three spread over two packets. */
static void test_three_aa_start_the_transmission(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 1u);
    (void)ping(&b, 1u, 1u, 0u);
    (void)swap(&b, 0u, 1u);
    GBT_CHECK(t, swap(&b, 0u, 0xAA) == 0x11u);
    GBT_CHECK(t, swap(&b, 0u, 0xAA) == 0x11u);
    GBT_CHECK(t, swap(&b, 0u, 0xAA) == 0x11u);
    GBT_CHECK(t, swap(&b, 0u, 0xAA) == 0xCCu);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xCCu);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xCCu);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xCCu);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xAAu);

    bench_init(&b, 1u);
    (void)ping(&b, 1u, 1u, 0u);
    (void)ping(&b, 1u, 1u, 0xAA);
    (void)swap(&b, 0u, 0xAA);
    (void)swap(&b, 0u, 0xAA);
    (void)swap(&b, 0u, 0xAA);
    (void)swap(&b, 0u, 0x01);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0xFEu);
}

/* A console that sends $AA from the middle of a packet on still gets the
 * transmission, in the next packet that holds three: the $AA in the place
 * of its second answer does not drop it (inferred: Faceball 2000 always
 * begins there, and sends $AA until $CC comes). One that was not connected
 * is not by it. */
static void test_a_request_from_the_middle_of_a_packet(gbt_ctx *t)
{
    static const uint8_t answers[4] = {0x01, 0x88, 0x88, 0x01};
    unsigned from, port, i;

    for (port = 0; port < 2u; port++) {
        for (from = 0; from < 4u; from++) {
            unsigned change = from < 2u ? 4u : 8u;
            bench b;

            bench_init(&b, 3u);
            (void)ping(&b, 3u, 1u, 0x01);
            for (i = 0; i < change + 4u; i++) {
                uint8_t r[2] = {answers[i % 4u], answers[i % 4u]};
                unsigned want = i % 4u == 0u ? 0xFEu : 0x31u;

                if (i >= from)
                    r[port] = 0xAAu;
                GBT_CHECK(t, swap4(&b, r[0], r[1], 0, 0)
                                 == (i < change ? want : 0xCCu));
            }
        }
    }
    {
        bench b;

        bench_init(&b, 3u);
        (void)ping(&b, 1u, 1u, 0u);
        (void)swap(&b, 0u, 1u);
        (void)swap4(&b, 0x88, 0x88, 0, 0);
        (void)swap4(&b, 0x88, 0xAA, 0, 0);
        (void)swap(&b, 0u, 0u);
        GBT_CHECK(t, next4(&b, 0xFE, 0x11, 0x11, 0x11));
    }
}

/* That $AA stands for the second answer and no more: any other byte there
 * drops the port, and so does a first answer that is missing. It counts
 * for a port whether port 0's console is connected or not, and one in the
 * third status byte's place is port 0's rate as always (inferred). */
static void test_what_aa_for_an_answer_stands_for(gbt_ctx *t)
{
    static const uint8_t other[] = {0x00, 0x01, 0x89, 0xAB, 0xFF};
    unsigned i;
    bench b;

    for (i = 0; i < GBT_COUNT(other); i++) {
        bench_init(&b, 3u);
        (void)ping(&b, 3u, 1u, 0u);
        (void)swap(&b, 0u, 1u);
        (void)swap4(&b, 0x88, 0x88, 0, 0);
        (void)swap4(&b, 0x88, other[i], 0, 0);
        (void)swap(&b, 0u, 0u);
        GBT_CHECK(t, next4(&b, 0xFE, 0x11, 0x11, 0x11));
    }

    bench_init(&b, 3u);
    (void)ping(&b, 3u, 1u, 0u);
    (void)swap(&b, 0u, 1u);
    (void)swap4(&b, 0x88, 0x00, 0, 0);
    (void)swap4(&b, 0x88, 0xAA, 0, 0);
    (void)swap(&b, 0u, 0u);
    GBT_CHECK(t, next4(&b, 0xFE, 0x11, 0x11, 0x11));

    /* Port 1's, with nobody on port 0 connected. */
    bench_init(&b, 3u);
    (void)ping(&b, 2u, 1u, 0u);
    (void)swap(&b, 0u, 1u);
    (void)swap4(&b, 0, 0x88, 0, 0);
    (void)swap4(&b, 0, 0xAA, 0, 0);
    (void)swap(&b, 0u, 0u);
    GBT_CHECK(t, next4(&b, 0xFE, 0x21, 0x21, 0x21));

    /* Port 0's rate, the third reply after 88 AA. */
    bench_init(&b, 1u);
    (void)ping(&b, 1u, 1u, 0x01);
    (void)swap(&b, 0u, 0x01);
    (void)swap(&b, 0u, 0x88);
    (void)swap(&b, 0u, 0xAA);
    (void)swap(&b, 0u, 0xAA);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 9975u));
}

/* $AA with the third status byte is a rate, unless it is the third in its
 * packet (the dossier's "Pitfalls"). */
static void test_aa_is_a_rate_too(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 1u);
    (void)ping(&b, 1u, 1u, 0xAA);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 9975u));

    /* Asked at rate $01, the transmission keeps it: $AA would give steps
     * of 2.05 ms. */
    bench_init(&b, 1u);
    start(&b, 1u, 0u, 1u, 0x01);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 998u));
    idle(&b, 1u);
    GBT_CHECK(t, is_us(step_of(&b), 1002u));
}

/* Any connected console may ask, once port 0's is connected; each port's
 * $AA are counted by themselves (D5; unmeasured). */
static void test_who_may_start(gbt_ctx *t)
{
    unsigned who, port;

    for (who = 0; who < 16u; who++) {
        for (port = 0; port < 4u; port++) {
            int may = (who & 1u) && (who >> port & 1u);
            bench b;
            unsigned i;

            bench_init(&b, 15u);
            (void)ping(&b, who, 1u, 0u);
            (void)swap(&b, 0u, 1u);
            for (i = 0; i < 3u; i++)
                (void)swap(&b, port, 0xAAu);
            GBT_CHECK(t, swap(&b, 0u, 0u) == (may ? 0xCCu : 0xFEu));
        }
    }
    {
        bench b;

        bench_init(&b, 3u);
        (void)ping(&b, 3u, 1u, 0u);
        (void)swap(&b, 0u, 1u);
        (void)swap(&b, 0u, 0xAAu);
        (void)swap(&b, 1u, 0xAAu);
        (void)swap(&b, 0u, 0xAAu);
        GBT_CHECK(t, swap(&b, 0u, 0u) == 0xFEu);
    }
}

/* --- The transmission (M5) ------------------------------------------------ */

/* The byte port sends in reply n of a packet: different for each. */
static uint8_t mark(unsigned port, unsigned n)
{
    return (uint8_t)((port + 1u) << 4 | (n + 1u));
}

/* A packet is the four blocks of the one before, port 0's first. A
 * console's bytes are its replies 1 to SIZE, one behind the packet, and
 * the rest is ignored. The four consoles get the same (Pan Docs,
 * "Transmission Protocol"; measured on port 0). */
static void test_each_packet_carries_the_replies_of_the_one_before(gbt_ctx *t)
{
    unsigned size;

    for (size = 1; size <= 4u; size++) {
        unsigned packet, n, port;
        bench b;

        bench_init(&b, 15u);
        start(&b, 15u, 0u, (uint8_t)size, 0u);
        for (packet = 0; packet < 4u; packet++) {
            for (n = 0; n < 4u * size; n++) {
                (void)swap4(&b, mark(0u, n), mark(1u, n), mark(2u, n),
                            mark(3u, n));
                if (packet == 0u)
                    continue;
                for (port = 0; port < 4u; port++)
                    GBT_CHECK(t, b.got[port] == mark(n / size, n % size + 1u));
            }
        }
    }
}

/* The size comes with the next packet's $FE; out of 1 to 4 it is ignored
 * and the last one stays, and only port 0's counts, once connected (D5;
 * unmeasured). */
static void test_the_size(gbt_ctx *t)
{
    static const uint8_t bad[] = {0x00, 0x05, 0x10, 0x81, 0xFF};
    unsigned i;
    bench b;

    for (i = 0; i < GBT_COUNT(bad); i++) {
        bench_init(&b, 1u);
        (void)ping(&b, 1u, 0u, 0u);
        (void)ping(&b, 1u, 3u, 0u);
        start(&b, 1u, 0u, bad[i], 0u);
        /* Three bytes of port 0's, then port 1's zeros. */
        GBT_CHECK(t, next4(&b, 0xAA, 0xAA, 0xAA, 0x00));
    }

    /* Port 1 sends 4 where port 0 sends 2. */
    bench_init(&b, 3u);
    (void)ping(&b, 3u, 0u, 0u);
    (void)swap4(&b, 2u, 4u, 0u, 0u);
    for (i = 0; i < 3u; i++)
        (void)swap4(&b, 0xAAu, 0x88u, 0u, 0u);
    idle(&b, 4u);
    GBT_CHECK(t, next4(&b, 0xAA, 0xAA, 0x88, 0x88));

    /* A size before port 0 is connected does not count: it stays 1. */
    bench_init(&b, 1u);
    (void)swap(&b, 0u, 4u);
    (void)swap(&b, 0u, 0x88u);
    (void)swap(&b, 0u, 0x88u);
    (void)swap(&b, 0u, 0u);
    start(&b, 1u, 0u, 0u, 0u);
    GBT_CHECK(t, next4(&b, 0xAA, 0x00, 0x00, 0x00));
}

/* The first data packet is what the ping left in the four-byte buffer:
 * the last three replies and the size, cut to SIZE (measured for port 0:
 * AA AA AA 04). What is sent during $CC is not in it. */
static void test_the_first_packet_is_the_pings_buffer(gbt_ctx *t)
{
    static const uint8_t want[2][4] = {{0xAA, 0xAA, 0xAA, 0},
                                       {0x88, 0x88, 0x21, 0}};
    unsigned size, i;

    for (size = 1; size <= 4u; size++) {
        bench b;

        bench_init(&b, 3u);
        (void)ping(&b, 3u, 0u, 0u);
        (void)swap4(&b, (uint8_t)size, 3u, 0u, 0u);
        (void)swap4(&b, 0xAA, 0x88, 0u, 0u);
        (void)swap4(&b, 0xAA, 0x88, 0u, 0u);
        (void)swap4(&b, 0xAA, 0x21, 0u, 0u);
        for (i = 0; i < 4u; i++)
            (void)swap4(&b, 0x55, 0x55, 0x55, 0x55);
        for (i = 0; i < 4u * size; i++) {
            unsigned block = i / size, n = i % size;
            unsigned expect = 0u;

            if (block < 2u)
                expect = n < 3u ? want[block][n] : block == 0u ? size : 3u;
            GBT_CHECK(t, swap(&b, 0u, 0u) == expect);
        }
    }
}

/* The bytes of a packet are 1.002 ms apart and 0.10507 more for each unit
 * of the rate's high half; the packet lasts the longer of the ping's
 * floor and its bytes and 0.384 ms (M6), at every rate and size. */
static void test_the_transmissions_period(gbt_ctx *t)
{
    unsigned size, rate;

    for (size = 1; size <= 4u; size++) {
        for (rate = 1; rate < 256u; rate++) {
            /* In hundredths, so that 16 bytes add up no rounding. */
            uint32_t step = 100200u + (rate >> 4) * 10507u;
            uint32_t floor_us = 16992u + (rate & 15u) * 9975u / 10u;
            uint32_t bytes_us = 4u * size * step / 100u + 384u;
            bench b;

            bench_init(&b, 1u);
            start(&b, 1u, 0u, (uint8_t)size, (uint8_t)rate);
            GBT_CHECK(t, is_us(period_of(&b, 4u * size),
                               floor_us > bytes_us ? floor_us : bytes_us));
            idle(&b, 1u);
            GBT_CHECK(t, is_us(step_of(&b), step / 100u));
        }
    }
}

/* --- The return to the ping (M5, O1) -------------------------------------- */

/* Sends count $FF from port, the first in reply from of a packet that
 * starts now, and returns how many bytes later the indicator starts,
 * counted from that packet's first; 0 if it does not in four packets. */
static unsigned ask_restart(bench *b, unsigned port, unsigned from,
                            unsigned count)
{
    unsigned bytes = 4u * b->hub.size, i;
    unsigned got = 0;

    for (i = 0; i < 6u * bytes; i++) {
        uint8_t reply = i >= from && i < from + count ? 0xFFu : 0u;

        /* A block of the $FF sent is no indicator: a whole packet is. */
        got = swap(b, port, reply) == 0xFFu ? got + 1u : 0u;
        if (got == bytes)
            return i + 1u - bytes;
    }
    return 0u;
}

/* Three $FF in a row, and a whole packet of $FF comes. Three replies that
 * end within the data, 1 to SIZE, wait for the packet that carries them;
 * three that end past it change at the end of their own. Measured from
 * reply 1 on: the next packet with sizes 1 and 2, one later with 3 and 4.
 * The other places are what the mechanism predicts (O1). */
static void test_three_ff_return_to_the_ping(gbt_ctx *t)
{
    unsigned size, from;

    for (size = 1; size <= 4u; size++) {
        unsigned bytes = 4u * size;

        for (from = 0; from < bytes; from++) {
            unsigned third = from + 2u;
            unsigned place = third % bytes, packet = third / bytes;
            int data = place >= 1u && place <= size;
            bench b;

            bench_init(&b, 1u);
            start(&b, 1u, 0u, (uint8_t)size, 0u);
            idle(&b, bytes);
            GBT_CHECK(t, ask_restart(&b, 0u, from, 3u)
                             == (packet + (data ? 2u : 1u)) * bytes);
            /* Then the ping, with nobody connected (measured). */
            GBT_CHECK(t, next4(&b, 0xFE, 0x01, 0x01, 0x01));
        }
        {
            bench b;

            bench_init(&b, 1u);
            start(&b, 1u, 0u, (uint8_t)size, 0u);
            idle(&b, bytes);
            GBT_CHECK(t, ask_restart(&b, 0u, 1u, 2u) == 0u);
            /* The captures' own request: four, from reply 1. */
            GBT_CHECK(t, ask_restart(&b, 0u, 1u, 4u)
                             == (size < 3u ? bytes : 2u * bytes));
        }
    }
}

/* The $FF are counted in a row, for each port by itself, and only for a
 * connected console (D5). The captures' empty port is mostly so: its $FF
 * seldom return the adapter, and when they do is not modelled (M7). */
static void test_who_may_return_to_the_ping(gbt_ctx *t)
{
    unsigned port;
    bench b;

    for (port = 0; port < 4u; port++) {
        bench_init(&b, 15u);
        start(&b, 7u, 0u, 1u, 0u);
        idle(&b, 4u);
        GBT_CHECK(t, ask_restart(&b, port, 1u, 3u) == (port < 3u ? 4u : 0u));
    }

    bench_init(&b, 3u);
    start(&b, 3u, 0u, 1u, 0u);
    idle(&b, 5u);
    (void)swap(&b, 0u, 0xFF);
    (void)swap(&b, 1u, 0xFF);
    (void)swap(&b, 0u, 0xFF);
    (void)swap(&b, 0u, 0xFF);
    (void)swap(&b, 0u, 0x00);
    (void)swap(&b, 0u, 0xFF);
    idle(&b, 2u);
    GBT_CHECK(t, ask_restart(&b, 0u, 0u, 0u) == 0u);

    /* $FF sent before the first data packet do not count. */
    bench_init(&b, 1u);
    (void)ping(&b, 1u, 1u, 0u);
    (void)swap(&b, 0u, 1u);
    for (port = 0; port < 3u; port++)
        (void)swap(&b, 0u, 0xAA);
    for (port = 0; port < 5u; port++)
        (void)swap(&b, 0u, 0xFF);
    idle(&b, 3u);
    GBT_CHECK(t, ask_restart(&b, 0u, 0u, 0u) == 0u);

    /* Those of its first replies do, with the three $AA just before. */
    bench_init(&b, 1u);
    start(&b, 1u, 0u, 1u, 0u);
    GBT_CHECK(t, ask_restart(&b, 0u, 0u, 3u) == 4u);
}

/* A second request while the first waits its packet changes nothing. */
static void test_a_request_in_progress_is_not_put_off(gbt_ctx *t)
{
    bench b;
    unsigned i;

    bench_init(&b, 3u);
    start(&b, 3u, 0u, 4u, 0u);
    idle(&b, 16u);
    for (i = 0; i < 32u; i++) {
        uint8_t first = i >= 1u && i <= 3u ? 0xFFu : 0u;
        uint8_t second = i >= 17u && i <= 19u ? 0xFFu : 0u;

        (void)swap4(&b, first, second, 0u, 0u);
    }
    for (i = 0; i < 16u; i++)
        GBT_CHECK(t, swap(&b, 0u, 0u) == 0xFFu);
    GBT_CHECK(t, swap(&b, 0u, 0u) == 0xFEu);
}

/* Nor does it put off another port's. With a size of 3 the third $FF of
 * port 0 is data, seen a packet later; port 1's, a reply behind, is not,
 * and is seen at the end of this packet as if it had asked alone. */
static void test_a_request_does_not_wait_for_anothers(gbt_ctx *t)
{
    unsigned i;
    bench b;

    bench_init(&b, 3u);
    start(&b, 3u, 0u, 3u, 0u);
    idle(&b, 12u);
    for (i = 0; i < 12u; i++)
        (void)swap4(&b, i >= 1u && i <= 3u ? 0xFFu : 0u,
                    i >= 2u && i <= 4u ? 0xFFu : 0u, 0u, 0u);
    for (i = 0; i < 12u; i++)
        GBT_CHECK(t, swap(&b, 0u, 0u) == 0xFFu);
    GBT_CHECK(t, swap(&b, 0u, 0u) == 0xFEu);
}

/* The indicators' packets: $CC four times, with the ping's times, and
 * $FF with the transmission's, floor and rate included (M6; measured). */
static void test_the_indicators_times(gbt_ctx *t)
{
    static const uint8_t rates[] = {0x01, 0x0F, 0x2F, 0xF1};
    unsigned size, i, n;

    for (size = 1; size <= 4u; size++) {
        for (i = 0; i < GBT_COUNT(rates); i++) {
            uint32_t floor_us = 16992u + (rates[i] & 15u) * 9975u / 10u;
            uint32_t step = 100200u + (rates[i] >> 4) * 10507u;
            uint32_t bytes_us = 4u * size * step / 100u + 384u;
            uint32_t period = floor_us > bytes_us ? floor_us : bytes_us;
            bench b;

            bench_init(&b, 1u);
            (void)ping(&b, 1u, (uint8_t)size, rates[i]);
            (void)swap(&b, 0u, (uint8_t)size);
            for (n = 0; n < 3u; n++)
                (void)swap(&b, 0u, 0xAAu);
            GBT_CHECK(t, swap(&b, 0u, 0u) == 0xCCu);
            for (n = 0; n < 3u; n++) {
                GBT_CHECK(t, swap(&b, 0u, 0u) == 0xCCu);
                GBT_CHECK(t, is_us(step_of(&b), 1549u));
            }
            idle(&b, 1u);
            GBT_CHECK(t, is_us(step_of(&b), floor_us - 3u * 1549u));

            idle(&b, 4u * size - 1u);
            GBT_CHECK(t, ask_restart(&b, 0u, 1u, 3u) != 0u);
            GBT_CHECK(t, is_us(step_of(&b), step / 100u));
            GBT_CHECK(t, swap(&b, 0u, 0u) == 0xFEu);
            GBT_CHECK(
                t, is_us(step_of(&b), period - (4u * size - 1u) * step / 100u));
        }
    }
}

/* The return keeps the rate that port 0 sends again. One of $00 leaves
 * what is in the rate's place in the buffer, which the $FF of the request
 * filled: 31.955 ms, as nine packets of capture 1 last (measured, O2). A
 * return that port 0 did not ask for finds its data there instead: a zero
 * here, as in capture 4. */
static void test_the_rate_after_a_return(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 3u);
    start(&b, 3u, 0u, 1u, 0x02);
    idle(&b, 4u);
    GBT_CHECK(t, ask_restart(&b, 0u, 1u, 3u) == 4u);
    /* The first ping still has the old period. */
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 1995u));
    idle(&b, 3u);
    (void)ping(&b, 3u, 1u, 0x00);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 14963u));
    idle(&b, 3u);
    (void)ping(&b, 3u, 1u, 0x01);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u + 998u));

    bench_init(&b, 3u);
    start(&b, 3u, 0u, 1u, 0x02);
    idle(&b, 4u);
    GBT_CHECK(t, ask_restart(&b, 1u, 1u, 3u) == 4u);
    (void)ping(&b, 3u, 1u, 0x00);
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u));
}

/* Nothing of the ping before is left after a return: the answers start
 * again, so the second $88 alone connects nobody, though port 0 answered
 * in the packet in which port 1 asked for the transmission. */
static void test_the_answers_start_again_after_a_return(gbt_ctx *t)
{
    unsigned i;
    bench b;

    bench_init(&b, 3u);
    (void)ping(&b, 3u, 1u, 0u);
    (void)swap(&b, 0u, 1u);
    for (i = 0; i < 3u; i++)
        (void)swap4(&b, i < 2u ? 0x88 : 0x00, 0xAA, 0u, 0u);
    idle(&b, 8u);
    GBT_CHECK(t, ask_restart(&b, 0u, 1u, 3u) == 4u);
    (void)swap(&b, 0u, 0x00);
    (void)swap(&b, 0u, 0x00);
    (void)swap(&b, 0u, 0x88);
    GBT_CHECK(t, swap(&b, 0u, 0x00) == 0x01u);
}

/* A session can start again after a return, with another size. */
static void test_a_second_session(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 1u);
    start(&b, 1u, 0u, 4u, 0x10);
    idle(&b, 16u);
    GBT_CHECK(t, ask_restart(&b, 0u, 1u, 4u) == 32u);
    start(&b, 1u, 0u, 2u, 0x10);
    GBT_CHECK(t, next4(&b, 0xAA, 0xAA, 0x00, 0x00));
    idle(&b, 4u);
    (void)swap(&b, 0u, 0x00);
    (void)swap(&b, 0u, 0x12);
    (void)swap(&b, 0u, 0x34);
    idle(&b, 5u);
    GBT_CHECK(t, next4(&b, 0x12, 0x34, 0x00, 0x00));

    /* With no size it can take, the one before stays (unmeasured). */
    idle(&b, 4u);
    GBT_CHECK(t, ask_restart(&b, 0u, 1u, 4u) == 8u);
    start(&b, 1u, 0u, 0u, 0x10);
    GBT_CHECK(t, next4(&b, 0xAA, 0xAA, 0x00, 0x00));
}

/* --- The ports (M4, M7, D5, D6) ------------------------------------------- */

/* A bit every 67 clocks, 15.96 us, most significant first, on the four
 * ports at once (M4). */
static void test_a_byte_is_eight_pulses(gbt_ctx *t)
{
    bench b;
    unsigned port;

    bench_init(&b, 15u);
    idle(&b, 1u);
    for (port = 0; port < 4u; port++) {
        GBT_CHECK(t, b.gb[port].pulses == 8u);
        GBT_CHECK(t, b.gb[port].last - b.gb[port].first == 7u * 67u);
        GBT_CHECK(t, b.gb[port].first == b.gb[0].first);
        GBT_CHECK(t, b.got[port] == 0xFEu);
    }
    /* The first comes a ping's floor after the power (unmeasured). */
    GBT_CHECK(t, is_us((uint32_t)b.gb[0].first, 16992u));
}

/* A console that is not waiting for the adapter sends nothing: with SC
 * bit 7 clear, and also while it clocks itself, when the core's port
 * would answer ones, three $FF among them (D3). */
static void test_a_console_that_is_not_waiting_sends_zeros(gbt_ctx *t)
{
    static const uint8_t sc[] = {0x00, 0x01, 0x81};
    unsigned i;

    for (i = 0; i < GBT_COUNT(sc); i++) {
        bench b;

        bench_init(&b, 3u);
        start(&b, 3u, 0u, 1u, 0u);
        b.gb[1].sc = sc[i];
        idle(&b, 4u);
        (void)swap4(&b, 0u, 0xFF, 0u, 0u);
        (void)swap4(&b, 0u, 0xFF, 0u, 0u);
        (void)swap4(&b, 0u, 0xFF, 0u, 0u);
        (void)swap4(&b, 0u, 0xFF, 0u, 0u);
        GBT_CHECK(t, next4(&b, 0x00, 0x00, 0x00, 0x00));
    }
}

/* A port that is emptied reads zero from then on, and a console that
 * comes back takes up the bytes in progress, at the others' moment. */
static void test_a_console_leaves_and_comes_back(gbt_ctx *t)
{
    unsigned long pulses;
    bench b;

    bench_init(&b, 7u);
    start(&b, 7u, 0u, 1u, 0u);
    (void)swap4(&b, 0u, 0u, 0u, 0u);
    (void)swap4(&b, 0x11, 0x22, 0x33, 0u);
    idle(&b, 2u);
    GBT_CHECK(t, next4(&b, 0x11, 0x22, 0x33, 0x00));

    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 1u, NULL) == GB_OK);
    pulses = b.gb[1].pulses;
    idle(&b, 1u);
    (void)swap4(&b, 0x11, 0x22, 0x33, 0u);
    idle(&b, 2u);
    GBT_CHECK(t, next4(&b, 0x11, 0x00, 0x33, 0x00));
    GBT_CHECK(t, b.gb[1].pulses == pulses);

    (void)gb_dmg07_step(&b.hub);
    b.hub.left[1] = 1;
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 1u, &b.gb[1]) == GB_OK);
    GBT_CHECK(t, b.hub.left[1] == b.hub.left[0]);
    idle(&b, 1u);
    (void)swap4(&b, 0x11, 0x44, 0x33, 0u);
    idle(&b, 2u);
    GBT_CHECK(t, next4(&b, 0x11, 0x44, 0x33, 0x00));
}

/* Port 0 feeds the adapter: without it the others run with no pulse, and
 * plugging it in, or again after a reset, starts the adapter afresh, a
 * floor after that console's moment, with the others where they stood
 * against it (Pan Docs, "Power"; D6). */
static void test_port_0_feeds_the_adapter(gbt_ctx *t)
{
    bench b;
    unsigned i;

    bench_init(&b, 6u);
    b.gb[1].until = b.gb[2].until = NULL;
    b.gb[1].step = 16u;
    for (i = 0; i < 200000u; i++)
        GBT_CHECK(t, gb_dmg07_step(&b.hub) != 0u);
    GBT_CHECK(t, b.gb[1].ran > 200000u && b.gb[2].ran > 200000u);
    GBT_CHECK(t, b.gb[1].pulses == 0u && b.gb[2].pulses == 0u);
    b.gb[1].until = &b.hub.left[1];
    b.gb[2].until = &b.hub.left[2];
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 0u, &b.gb[0]) == GB_OK);
    GBT_CHECK(t, next4(&b, 0xFE, 0x01, 0x01, 0x01));
    GBT_CHECK(t, b.gb[1].bytes == 4u && b.gb[2].bytes == 4u);

    bench_init(&b, 3u);
    start(&b, 3u, 0u, 3u, 0x25);
    idle(&b, 5u);
    /* Another port's console says nothing to the adapter. */
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 1u, &b.gb[1]) == GB_OK);
    (void)swap(&b, 0u, 0u);
    GBT_CHECK(t, b.hub.position == 6u);
    b.gb[0].until = NULL;
    b.gb[0].step = 100u;
    (void)gb_dmg07_step(&b.hub);
    b.gb[0].until = &b.hub.left[0];
    b.gb[0].bits = b.gb[1].bits = 0u;
    {
        uint64_t now = b.gb[0].ran;
        int32_t apart = b.hub.left[1] - b.hub.left[0];

        GBT_CHECK(t, gb_dmg07_plug(&b.hub, 0u, &b.gb[0]) == GB_OK);
        GBT_CHECK(t, b.hub.left[1] - b.hub.left[0] == apart && apart == 100);
        GBT_CHECK(t, next4(&b, 0xFE, 0x01, 0x01, 0x01));
        GBT_CHECK(t, is_us((uint32_t)(b.gb[0].first - now), 16992u + 4647u));
    }
    GBT_CHECK(t, is_us(period_of(&b, 4u), 16992u));
    idle(&b, 3u);
    start(&b, 1u, 0u, 0u, 0u);
    GBT_CHECK(t, next4(&b, 0xAA, 0x00, 0x00, 0x00));
}

/* An adapter that wakes remembers nothing, whatever its memory held. */
static void test_the_adapter_wakes_blank(gbt_ctx *t)
{
    gb_dmg07_t hub;
    unsigned port, i;

    memset(&hub, 0xA5, sizeof hub);
    gb_dmg07_init(&hub);
    for (port = 0; port < 4u; port++) {
        GBT_CHECK(t, hub.console[port] == NULL && hub.left[port] == 0);
        GBT_CHECK(t, hub.in[port] == 0u && hub.run[port] == 0u);
        for (i = 0; i < 4u; i++)
            GBT_CHECK(t, hub.received[port][i] == 0u
                             && hub.sending[port][i] == 0u);
    }
    GBT_CHECK(t, hub.position == 0u && hub.bit == 0u);
    GBT_CHECK(t, hub.answered == 0u && hub.connected == 0u);
    GBT_CHECK(t, hub.change == 0u && hub.size == 1u);
    GBT_CHECK(t, hub.next_rate == 0u && hub.rate == 0u);
}

/* Plugging moves nobody else's time, nor that of a port in use; and when
 * the console the others wait for leaves, their pulse comes at once. */
static void test_plugging_keeps_the_consoles_times(gbt_ctx *t)
{
    unsigned long pulses;
    bench b;

    bench_init(&b, 7u);
    idle(&b, 1u);
    b.hub.left[0] = 300;
    b.hub.left[1] = 200;
    b.hub.left[2] = 100;
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 1u, &b.gb[1]) == GB_OK);
    GBT_CHECK(t, b.hub.left[1] == 200);
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 0u, NULL) == GB_OK);
    GBT_CHECK(t, b.hub.left[1] == 200 && b.hub.left[2] == 100);

    bench_init(&b, 7u);
    pulses = b.gb[0].pulses;
    (void)gb_dmg07_step(&b.hub);
    (void)gb_dmg07_step(&b.hub);
    GBT_CHECK(t, gb_dmg07_next(&b.hub) == 2u);
    GBT_CHECK(t, b.gb[0].pulses == pulses);
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 2u, NULL) == GB_OK);
    GBT_CHECK(t, b.gb[0].pulses == pulses + 1u);
    GBT_CHECK(t, b.gb[1].pulses == pulses + 1u);
    GBT_CHECK(t, gb_dmg07_next(&b.hub) == 0u);
}

/* What gb_dmg07_plug() refuses changes nothing. */
static void test_what_cannot_be_plugged(gbt_ctx *t)
{
    static const gb_model with[] = {
        GB_MODEL_DMG_0, GB_MODEL_DMG_B, GB_MODEL_DMG_C, GB_MODEL_MGB,
        GB_MODEL_SGB2,  GB_MODEL_CGB_E, GB_MODEL_CGB_D, GB_MODEL_CGB_C,
        GB_MODEL_CGB_B, GB_MODEL_CGB_A, GB_MODEL_CGB_0, GB_MODEL_AGB_A};
    static const gb_model without[] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL};
    gb_core_t other;
    unsigned i, port;
    bench b;

    bench_init(&b, 1u);
    idle(&b, 2u);
    for (port = 0; port < 4u; port++) {
        for (i = 0; i < GBT_COUNT(without); i++) {
            fake_core_init(&other, without[i]);
            GBT_CHECK(t, gb_dmg07_plug(&b.hub, port, &other)
                             == GB_ERR_UNSUPPORTED);
        }
    }
    for (port = 1; port < 6u; port++)
        GBT_CHECK(t, gb_dmg07_plug(&b.hub, port, &b.gb[0])
                         == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 4u, NULL) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_dmg07_plug(NULL, 1u, &b.gb[1]) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, b.hub.console[0] == &b.gb[0] && b.hub.position == 2u);
    for (port = 1; port < 4u; port++)
        GBT_CHECK(t, b.hub.console[port] == NULL);
    for (i = 0; i < GBT_COUNT(with); i++) {
        for (port = 0; port < 4u; port++) {
            gb_dmg07_init(&b.hub);
            fake_core_init(&other, with[i]);
            GBT_CHECK(t, gb_dmg07_plug(&b.hub, port, &other) == GB_OK);
            GBT_CHECK(t, b.hub.console[port] == &other);
        }
    }
}

/* --- The session (D3) ----------------------------------------------------- */

/* Each console, in the order of the ports, runs until it reaches the next
 * pulse; the pulse comes when the last one has. So every console takes it
 * at its first boundary at or after its time, whatever it runs. */
static void test_each_console_runs_to_the_next_pulse(gbt_ctx *t)
{
    static const uint32_t step[4] = {4u, 24u, 12u, 20u};
    uint64_t time = 0;
    bench b;
    unsigned n, port;

    bench_init(&b, 15u);
    for (port = 0; port < 4u; port++) {
        b.gb[port].until = NULL;
        b.gb[port].step = step[port];
    }
    time = (uint64_t)b.hub.left[0];
    for (n = 1; n < 200u; n++) {
        for (port = 0; port < 4u; port++) {
            while (b.gb[port].ran < time) {
                GBT_CHECK(t, b.gb[3].pulses == n - 1u);
                GBT_CHECK(t, gb_dmg07_next(&b.hub) == port);
                GBT_CHECK(t, gb_dmg07_step(&b.hub) == step[port]);
            }
        }
        for (port = 0; port < 4u; port++) {
            GBT_CHECK(t, b.gb[port].pulses == n);
            GBT_CHECK(t, b.gb[port].last >= time);
            GBT_CHECK(t, b.gb[port].last < time + step[port]);
        }
        time = b.gb[0].ran + (uint64_t)b.hub.left[0];
    }
}

/* A console whose step passes several pulses, as a CGB's general
 * transfer of 2,048 bytes does, 4,100 clocks (phase-15.md, "Step 15 as
 * built"), takes them together at its end, and time is not lost. */
static void test_a_step_longer_than_a_byte(gbt_ctx *t)
{
    bench b;
    uint64_t first;

    bench_init(&b, 3u);
    idle(&b, 1u);
    first = b.gb[0].first;
    b.gb[1].until = NULL;
    b.gb[1].step = 4100u;
    idle(&b, 400u);
    GBT_CHECK(t, b.gb[1].bytes == 401u);
    GBT_CHECK(t, b.got[1] == 0xFEu);
    GBT_CHECK(t, is_us((uint32_t)(b.gb[0].first - first), 100u * 16992u + 27u));
}

/* With nothing plugged in there is nothing to run. */
static void test_an_empty_adapter(gbt_ctx *t)
{
    bench b;

    bench_init(&b, 0u);
    GBT_CHECK(t, gb_dmg07_next(&b.hub) == GB_DMG07_PORTS);
    GBT_CHECK(t, gb_dmg07_step(&b.hub) == 0u);
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 0u, &b.gb[0]) == GB_OK);
    GBT_CHECK(t, gb_dmg07_next(&b.hub) == 0u);
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 0u, NULL) == GB_OK);
    GBT_CHECK(t, gb_dmg07_step(&b.hub) == 0u);
}

/* --- A held console ------------------------------------------------------- */

/* A console whose host holds its CPU takes its turns without running: its
 * time passes towards the next pulse, 114 clocks a turn, the pulses reach
 * its port, and 616 turns are a frame of it (phase-14.md, "Step 4b as
 * built"). */
static void test_a_held_console(gbt_ctx *t)
{
    bench b;
    unsigned turns = 0, frames = 0;
    int32_t left;

    bench_init(&b, 3u);
    b.gb[0].until = NULL;
    b.gb[0].step = 24u;
    while (b.gb[1].bytes < 40u) {
        if (gb_dmg07_next(&b.hub) == 0u) {
            (void)gb_dmg07_step(&b.hub);
            continue;
        }
        GBT_CHECK(t, gb_dmg07_next(&b.hub) == 1u);
        left = b.hub.left[1];
        turns++;
        if (gb_dmg07_hold(&b.hub)) {
            frames++;
            GBT_CHECK(t, turns == 616u * frames);
        }
        /* It has reached the pulse and been given others, or not yet. */
        GBT_CHECK(t, b.hub.left[1] == left - 114 || left <= 114);
    }
    GBT_CHECK(t, b.gb[1].steps == 0u && b.gb[1].bytes == b.gb[0].bytes);
    GBT_CHECK(t, frames == turns / 616u && frames > 5u);
    /* Its time is the other's, but for a turn. */
    GBT_CHECK(t, turns * 114u < b.gb[0].ran + 114u + 24u
                     && turns * 114u + 114u + 24u > b.gb[0].ran);

    /* The frame it was held in ends with the console. */
    while (b.hub.held[1] != 114u * 5u) {
        if (gb_dmg07_next(&b.hub) == 0u)
            (void)gb_dmg07_step(&b.hub);
        else
            (void)gb_dmg07_hold(&b.hub);
    }
    GBT_CHECK(t, gb_dmg07_plug(&b.hub, 1u, &b.gb[1]) == GB_OK);
    GBT_CHECK(t, b.hub.held[1] == 0u);
    bench_init(&b, 0u);
    GBT_CHECK(t, gb_dmg07_hold(&b.hub) == 0 && b.hub.held[0] == 0u);
}

/* --- The save state (D8) -------------------------------------------------- */

#define STATE GB_DMG07_STATE_SIZE

/* Where each value of a state is. */
enum {
    S_VERSION,
    S_PORTS,
    S_PHASE,
    S_POSITION,
    S_BIT,
    S_ANSWERED,
    S_CONNECTED,
    S_CHANGE,
    S_NEXT_RATE,
    S_RATE,
    S_SIZE,
    S_IN,
    S_RUN = 15,
    S_RECEIVED = 19,
    S_SENDING = 35,
    S_LEFT = 51,
    S_HELD = 67
};

/* The layout, byte by byte, each value one that no other has. */
static void test_the_states_layout(gbt_ctx *t)
{
    static const uint8_t first[S_LEFT] = {
        1,    11,   2,    9,    5,    6,    7,    1,    0xE1, 0xE2, 3,
        0xA0, 0xA1, 0xA2, 0xA3, 0xB0, 0xB1, 0xB2, 0xB3, 0x10, 0x11, 0x12,
        0x13, 0x20, 0x21, 0x22, 0x23, 0x30, 0x31, 0x32, 0x33, 0x40, 0x41,
        0x42, 0x43, 0x50, 0x51, 0x52, 0x53, 0x60, 0x61, 0x62, 0x63, 0x70,
        0x71, 0x72, 0x73, 0x80, 0x81, 0x82, 0x83};
    static const uint8_t rest[STATE - S_LEFT] = {
        0x45, 0x23, 0x01, 0, 0xFE, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0, 7, 0, 0, 0,
        0,    0,    0,    0, 0xDE, 0x11, 0x01, 0,    0, 0, 0, 0, 0, 0, 0, 0};
    uint8_t state[STATE + 1u];
    unsigned i, j;
    bench b;

    bench_init(&b, 11u);
    b.hub.phase = 2u;
    b.hub.position = 9u;
    b.hub.bit = 5u;
    b.hub.answered = 6u;
    b.hub.connected = 7u;
    b.hub.change = 1u;
    b.hub.next_rate = 0xE1u;
    b.hub.rate = 0xE2u;
    b.hub.size = 3u;
    for (i = 0; i < 4u; i++) {
        b.hub.in[i] = (uint8_t)(0xA0u + i);
        b.hub.run[i] = (uint8_t)(0xB0u + i);
        for (j = 0; j < 4u; j++) {
            b.hub.received[i][j] = (uint8_t)(0x10u * (i + 1u) + j);
            b.hub.sending[i][j] = (uint8_t)(0x10u * (i + 5u) + j);
        }
    }
    b.hub.left[0] = 0x12345;
    b.hub.left[1] = -2;
    b.hub.left[2] = 99; /* an empty port's are not state */
    b.hub.held[2] = 114u;
    b.hub.left[3] = 7;
    b.hub.held[1] = GB_CLOCKS_PER_FRAME - 114u;
    memset(state, 0xEE, sizeof state);
    GBT_CHECK(t, gb_dmg07_save_state(&b.hub, state, sizeof state));
    GBT_CHECK(t, memcmp(state, first, sizeof first) == 0);
    GBT_CHECK(t, memcmp(state + S_LEFT, rest, sizeof rest) == 0);
    GBT_CHECK(t, state[STATE] == 0xEEu);
    GBT_CHECK(t, !gb_dmg07_save_state(&b.hub, state, STATE - 1u));
    GBT_CHECK(t, !gb_dmg07_save_state(&b.hub, NULL, STATE));
    GBT_CHECK(t, !gb_dmg07_save_state(NULL, state, STATE));
}

/* Saves from's state and loads it into to, an adapter that has run
 * otherwise, with the same consoles. */
static int carry(const gb_dmg07_t *from, gb_dmg07_t *to, uint8_t pattern)
{
    gb_dmg07_t other;
    uint8_t state[STATE], again[STATE];
    unsigned port;

    memset(&other, pattern, sizeof other);
    for (port = 0; port < 4u; port++)
        other.console[port] = from->console[port];
    if (!gb_dmg07_save_state(from, state, sizeof state)
        || !gb_dmg07_load_state(&other, state, sizeof state)
        || !gb_dmg07_save_state(&other, again, sizeof again)
        || memcmp(state, again, sizeof state) != 0)
        return 0;
    *to = other;
    return 1;
}

/* What the consoles see, a digest of each byte and its time. */
static void note(gb_core_t *gb, uint8_t received)
{
    uint32_t *sum = gb->user;

    *sum = (*sum ^ received ^ (uint32_t)gb->first) * 16777619u;
    /* The replies of a game, by their place in a ping packet, with a new
     * size every 211 bytes, and in between those that ask for the
     * transmission and for the ping. */
    if (gb->bytes % 211u >= 203u)
        gb->reply = 0xFFu;
    else if (gb->bytes % 211u >= 40u && gb->bytes % 211u < 50u)
        gb->reply = 0xAAu;
    else if (gb->bytes % 4u == 0u)
        gb->reply = (uint8_t)(1u + gb->bytes / 211u % 4u);
    else
        gb->reply = gb->bytes % 4u == 3u ? (uint8_t)(gb->bytes * 37u) : 0x88u;
}

/* Runs four consoles, one of them held, and cuts the session before every
 * turn, or none. Counts the turns cut in each phase. */
static void run_cut(gbt_ctx *t, int cut, uint32_t sum[4], unsigned seen[4])
{
    static const uint32_t step[4] = {52u, 4100u, 0u, 24u};
    bench b;
    unsigned port, turn;

    bench_init(&b, 15u);
    for (port = 0; port < 4u; port++) {
        sum[port] = 2166136261u;
        b.gb[port].until = NULL;
        b.gb[port].step = step[port];
        b.gb[port].byte = note;
        b.gb[port].user = &sum[port];
    }
    for (turn = 0; b.gb[0].bytes < 1000u; turn++) {
        if (cut) {
            seen[b.hub.phase]++;
            if (!carry(&b.hub, &b.hub, (uint8_t)(turn * 85u))) {
                GBT_CHECK(t, 0);
                return;
            }
        }
        if (gb_dmg07_next(&b.hub) == 2u)
            sum[2] += (uint32_t)gb_dmg07_hold(&b.hub) * turn;
        else
            (void)gb_dmg07_step(&b.hub);
    }
}

/* A session cut by a state before every turn is the one never cut. */
static void test_a_session_cut_by_states(gbt_ctx *t)
{
    uint32_t whole[4], cut[4];
    unsigned seen[4] = {0}, i;

    run_cut(t, 0, whole, seen);
    run_cut(t, 1, cut, seen);
    for (i = 0; i < 4u; i++) {
        GBT_CHECK(t, whole[i] == cut[i]);
        GBT_CHECK(t, seen[i] > 0u);
    }
}

/* Loads a state with one value changed: whether it is taken. A refusal
 * must leave the adapter as it was. */
static int takes(gbt_ctx *t, const bench *b, const uint8_t *good, unsigned at,
                 unsigned value)
{
    gb_dmg07_t hub = b->hub;
    uint8_t state[STATE], before[STATE], after[STATE];
    int taken;

    memcpy(state, good, sizeof state);
    state[at] = (uint8_t)value;
    GBT_CHECK(t, gb_dmg07_save_state(&hub, before, sizeof before));
    taken = gb_dmg07_load_state(&hub, state, sizeof state);
    GBT_CHECK(t, gb_dmg07_save_state(&hub, after, sizeof after));
    GBT_CHECK(t, memcmp(after, taken ? state : before, sizeof after) == 0);
    return taken;
}

static void put32(uint8_t *at, uint32_t value)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        at[i] = (uint8_t)(value >> (8u * i));
}

/* Whether a time of left clocks for port 1 is taken. */
static int takes_left(gbt_ctx *t, const bench *b, const uint8_t *good,
                      uint32_t left)
{
    uint8_t state[STATE];

    memcpy(state, good, sizeof state);
    put32(state + S_LEFT + 4u, left);
    return takes(t, b, state, S_VERSION, 1u);
}

static int takes_held(gbt_ctx *t, const bench *b, const uint8_t *good,
                      uint32_t held)
{
    uint8_t state[STATE];

    memcpy(state, good, sizeof state);
    put32(state + S_HELD, held);
    return takes(t, b, state, S_VERSION, 1u);
}

/* A value the adapter never holds is refused, the last one it may hold is
 * taken, and the adapter then stays as it was. */
static void test_the_states_refused(gbt_ctx *t)
{
    /* The most of the change and of the position, with a size of 3, by
     * phase: the ping, $CC, the transmission and $FF. */
    static const uint8_t change[4] = {1, 0, 2, 0}, last[4] = {3, 3, 11, 11};
    uint8_t good[STATE + 1u], state[STATE];
    bench b;
    unsigned i;

    bench_init(&b, 3u);
    b.hub.size = 3u;
    GBT_CHECK(t, gb_dmg07_save_state(&b.hub, good, sizeof good));
    good[STATE] = 0u;
    idle(&b, 7u);

    GBT_CHECK(t, takes(t, &b, good, S_VERSION, 1u));
    GBT_CHECK(t, !takes(t, &b, good, S_VERSION, 0u));
    GBT_CHECK(t, !takes(t, &b, good, S_VERSION, 2u));
    GBT_CHECK(t, !takes(t, &b, good, S_PORTS, 1u)); /* other consoles */
    GBT_CHECK(t, !takes(t, &b, good, S_PORTS, 7u));
    GBT_CHECK(t, !takes(t, &b, good, S_PHASE, 4u));
    for (i = 0; i < 4u; i++) {
        memcpy(state, good, sizeof state);
        state[S_PHASE] = (uint8_t)i;
        GBT_CHECK(t, takes(t, &b, state, S_CHANGE, change[i]));
        GBT_CHECK(t, !takes(t, &b, state, S_CHANGE, change[i] + 1u));
        GBT_CHECK(t, takes(t, &b, state, S_POSITION, last[i]));
        GBT_CHECK(t, !takes(t, &b, state, S_POSITION, last[i] + 1u));
    }
    GBT_CHECK(t, takes(t, &b, good, S_BIT, 7u));
    GBT_CHECK(t, !takes(t, &b, good, S_BIT, 8u));
    GBT_CHECK(t, takes(t, &b, good, S_ANSWERED, 15u));
    GBT_CHECK(t, !takes(t, &b, good, S_ANSWERED, 16u));
    GBT_CHECK(t, takes(t, &b, good, S_CONNECTED, 15u));
    GBT_CHECK(t, !takes(t, &b, good, S_CONNECTED, 16u));
    GBT_CHECK(t, takes(t, &b, good, S_SIZE, 1u));
    GBT_CHECK(t, takes(t, &b, good, S_SIZE, 4u));
    GBT_CHECK(t, !takes(t, &b, good, S_SIZE, 0u));
    GBT_CHECK(t, !takes(t, &b, good, S_SIZE, 5u));

    /* A second before a pulse at most, and less than the longest step
     * past it: a CGB's 2,048 bytes and an instruction, 4,124 clocks. */
    GBT_CHECK(t, takes_left(t, &b, good, 4194304u));
    GBT_CHECK(t, !takes_left(t, &b, good, 4194305u));
    GBT_CHECK(t, takes_left(t, &b, good, 0u));
    GBT_CHECK(t, takes_left(t, &b, good, 0u - 4123u));
    GBT_CHECK(t, !takes_left(t, &b, good, 0u - 4124u));
    /* Every console past the pulse, which would be given at once: the
     * session would have nobody to run. */
    memcpy(state, good, sizeof state);
    put32(state + S_LEFT, 0u);
    GBT_CHECK(t, takes(t, &b, state, S_VERSION, 1u));
    GBT_CHECK(t, !takes_left(t, &b, state, 0u));
    GBT_CHECK(t, !takes_left(t, &b, state, 0u - 4u));

    GBT_CHECK(t, takes_held(t, &b, good, 70224u - 114u));
    GBT_CHECK(t, !takes_held(t, &b, good, 70224u));
    GBT_CHECK(t, !takes_held(t, &b, good, 113u));
    /* An empty port has no time. */
    GBT_CHECK(t, !takes(t, &b, good, S_LEFT + 8u, 1u));
    GBT_CHECK(t, !takes(t, &b, good, S_HELD + 8u, 114u));

    GBT_CHECK(t, !gb_dmg07_load_state(&b.hub, good, STATE - 1u));
    GBT_CHECK(t, !gb_dmg07_load_state(&b.hub, good, STATE + 1u));
    GBT_CHECK(t, !gb_dmg07_load_state(&b.hub, NULL, STATE));
    GBT_CHECK(t, !gb_dmg07_load_state(NULL, good, STATE));
    GBT_CHECK(t, gb_dmg07_load_state(&b.hub, good, STATE));

    /* An adapter with nothing plugged in has a state too. */
    bench_init(&b, 0u);
    GBT_CHECK(t, carry(&b.hub, &b.hub, 0x5Au));
    GBT_CHECK(t, gb_dmg07_next(&b.hub) == GB_DMG07_PORTS);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"the ping tells each port its number",
         test_the_ping_tells_each_port_its_number},
        {"two answers connect in the same packet",
         test_two_answers_connect_in_the_same_packet},
        {"every port connects by itself", test_every_port_connects_by_itself},
        {"a silent console is dropped at the packet's end",
         test_a_silent_console_is_dropped_at_the_packets_end},
        {"the rate sets the ping's period",
         test_the_rate_sets_the_pings_period},
        {"whose rate counts", test_whose_rate_counts},
        {"three $AA start the transmission",
         test_three_aa_start_the_transmission},
        {"a request from the middle of a packet",
         test_a_request_from_the_middle_of_a_packet},
        {"what $AA for an answer stands for",
         test_what_aa_for_an_answer_stands_for},
        {"$AA is a rate too", test_aa_is_a_rate_too},
        {"who may start", test_who_may_start},
        {"each packet carries the replies of the one before",
         test_each_packet_carries_the_replies_of_the_one_before},
        {"the size", test_the_size},
        {"the first packet is the ping's buffer",
         test_the_first_packet_is_the_pings_buffer},
        {"the transmission's period", test_the_transmissions_period},
        {"three $FF return to the ping", test_three_ff_return_to_the_ping},
        {"who may return to the ping", test_who_may_return_to_the_ping},
        {"a request in progress is not put off",
         test_a_request_in_progress_is_not_put_off},
        {"a request does not wait for another's",
         test_a_request_does_not_wait_for_anothers},
        {"the indicators' times", test_the_indicators_times},
        {"the rate after a return", test_the_rate_after_a_return},
        {"the answers start again after a return",
         test_the_answers_start_again_after_a_return},
        {"a second session", test_a_second_session},
        {"a byte is eight pulses", test_a_byte_is_eight_pulses},
        {"a console that is not waiting sends zeros",
         test_a_console_that_is_not_waiting_sends_zeros},
        {"a console leaves and comes back",
         test_a_console_leaves_and_comes_back},
        {"port 0 feeds the adapter", test_port_0_feeds_the_adapter},
        {"the adapter wakes blank", test_the_adapter_wakes_blank},
        {"plugging keeps the consoles' times",
         test_plugging_keeps_the_consoles_times},
        {"what cannot be plugged", test_what_cannot_be_plugged},
        {"each console runs to the next pulse",
         test_each_console_runs_to_the_next_pulse},
        {"a step longer than a byte", test_a_step_longer_than_a_byte},
        {"an empty adapter", test_an_empty_adapter},
        {"a held console", test_a_held_console},
        {"the state's layout", test_the_states_layout},
        {"a session cut by states", test_a_session_cut_by_states},
        {"the states refused", test_the_states_refused},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

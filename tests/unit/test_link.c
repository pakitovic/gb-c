/*
 * The link library through its public header: the cable, the session's
 * rule and the models it refuses (include/gb/gb_link.h;
 * docs/research/phase-14.md, M3, M4, M6, M8, M10, D6-D8).
 *
 * Each test joins two cores, each with its own ROM, whose serial
 * callbacks call the library as a frontend's do. What two linked
 * SameBoys do at every phase of an instruction is the comparison's
 * (tests/sameboy-compare/link.cmake); these pin each rule by itself.
 */
#include "gb/gb_link.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

/* An instruction takes 24 clocks at most (CALL, and an interrupt's
 * dispatch is 20). */
#define LONGEST 24

typedef struct pair pair;

typedef struct side {
    pair *p;
    unsigned console;
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    uint64_t ran; /* clocks, by what gb_link_step() returned */
} side;

struct pair {
    side s[2];
    gb_link_t link;
};

static void on_bit_start(void *user, int bit)
{
    side *s = user;

    gb_link_bit_start(&s->p->link, s->console, bit);
}

static int on_bit_end(void *user)
{
    side *s = user;

    return gb_link_bit_end(&s->p->link, s->console);
}

/* A core of model at the $0100 handoff, running code over a ROM of
 * fill. */
static gb_core_t *core_new(side *s, gb_model model, const uint8_t *code,
                           size_t len, uint8_t fill)
{
    gb_callbacks cb;

    memset(s->rom, fill, sizeof s->rom);
    memset(s->rom + 0x0104, 0x00, 0x4C);
    memcpy(s->rom + 0x0100, code, len);
    if (model >= GB_MODEL_CGB_E && model <= GB_MODEL_AGB_A)
        s->rom[0x0143] = 0x80u; /* CGB mode */
    s->memory = malloc(gb_core_size());
    if (s->memory == NULL
        || gb_init(s->memory, gb_core_size(), model, &s->gb) != GB_OK
        || gb_load_rom(s->gb, s->rom, sizeof s->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = s;
    cb.serial_bit_start = on_bit_start;
    cb.serial_bit_end = on_bit_end;
    gb_set_callbacks(s->gb, &cb);
    gb_reset(s->gb);
    return s->gb;
}

/* Two linked consoles of model: console 0 runs first, console 1 second,
 * over HALTs. */
static pair *pair_of(gb_model model, const uint8_t *first, size_t first_len,
                     const uint8_t *second, size_t second_len)
{
    pair *p = calloc(1, sizeof *p);

    if (p == NULL)
        abort();
    p->s[0].p = p->s[1].p = p;
    p->s[1].console = 1u;
    core_new(&p->s[0], model, first, first_len, 0x76u);
    core_new(&p->s[1], model, second, second_len, 0x76u);
    if (gb_link_init(&p->link, p->s[0].gb, p->s[1].gb) != GB_OK)
        abort();
    return p;
}

/* Two linked DMG-Bs. */
static pair *pair_new(const uint8_t *first, size_t first_len,
                      const uint8_t *second, size_t second_len)
{
    return pair_of(GB_MODEL_DMG_B, first, first_len, second, second_len);
}

static void pair_free(pair *p)
{
    free(p->s[0].memory);
    free(p->s[1].memory);
    free(p);
}

/* Runs the session until each console has run at least clocks. */
static void run(pair *p, uint64_t clocks)
{
    while (p->s[0].ran < clocks || p->s[1].ran < clocks) {
        unsigned next = gb_link_next(&p->link);

        p->s[next].ran += gb_link_step(&p->link);
    }
}

static uint8_t sb(const pair *p, unsigned console)
{
    return gb_peek(p->s[console].gb, 0xFF01u);
}

static uint8_t sc(const pair *p, unsigned console)
{
    return gb_peek(p->s[console].gb, 0xFF02u);
}

static int requested(const pair *p, unsigned console)
{
    return (gb_peek(p->s[console].gb, 0xFF0Fu) & 0x08u) != 0u;
}

static uint8_t reg_b(const pair *p, unsigned console)
{
    gb_cpu_regs regs;

    gb_get_cpu_regs(p->s[console].gb, &regs);
    return regs.b;
}

/* LD A,sb; LDH (SB),A; LD A,sc; LDH (SC),A */
#define ARM(sb, sc) 0x3E, (sb), 0xE0, 0x01, 0x3E, (sc), 0xE0, 0x02
#define NOPS8       0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
/* LD B,$77, which a console that still runs reaches. */
#define MARK        0x06, 0x77

/* The master starts 32 clocks after the slave has armed. */
static const uint8_t master_a5[] = {NOPS8, ARM(0xA5, 0x81), 0x76};
static const uint8_t slave_3c[] = {ARM(0x3C, 0x80), 0x76};

/* A byte takes 8 bits of 512 clocks; twice that passes any transfer. */
#define TRANSFER 8192u

/* --- The models (D8) ------------------------------------------------------ */

/* The models with the port are linked, in either place, the CGB
 * (phase-15.md, D14) and the AGB among them; an SGB on the NTSC or PAL clock
 * has no connector and is refused, in either place (phase-14.md, M9, D8). A
 * refusal leaves the link as it was. */
static void test_only_models_with_the_port_are_linked(gbt_ctx *t)
{
    static const gb_model with[] = {
        GB_MODEL_DMG_0, GB_MODEL_DMG_B, GB_MODEL_DMG_C, GB_MODEL_MGB,
        GB_MODEL_SGB2,  GB_MODEL_DMG_A, GB_MODEL_MGL,   GB_MODEL_CGB_E,
        GB_MODEL_CGB_D, GB_MODEL_CGB_C, GB_MODEL_CGB_B, GB_MODEL_CGB_A,
        GB_MODEL_CGB_0, GB_MODEL_AGB_A};
    static const gb_model without[] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL,
                                       GB_MODEL_SGB};
    static const uint8_t code[] = {0x76};
    static side a, b;
    gb_link_t link;
    unsigned i;

    core_new(&b, GB_MODEL_DMG_B, code, sizeof code, 0x76u);
    for (i = 0; i < GBT_COUNT(with); i++) {
        core_new(&a, with[i], code, sizeof code, 0x76u);
        GBT_CHECK(t, gb_link_init(&link, a.gb, b.gb) == GB_OK);
        GBT_CHECK(t, gb_link_init(&link, b.gb, a.gb) == GB_OK);
        free(a.memory);
    }
    link.console[0] = link.console[1] = NULL;
    link.bit[0] = link.bit[1] = 0x5Au;
    link.lead = 0x5A;
    for (i = 0; i < GBT_COUNT(without); i++) {
        core_new(&a, without[i], code, sizeof code, 0x76u);
        GBT_CHECK(t, gb_link_init(&link, a.gb, b.gb) == GB_ERR_UNSUPPORTED);
        GBT_CHECK(t, gb_link_init(&link, b.gb, a.gb) == GB_ERR_UNSUPPORTED);
        free(a.memory);
    }
    GBT_CHECK(t, gb_link_init(&link, b.gb, NULL) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_link_init(&link, NULL, b.gb) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_link_init(NULL, b.gb, b.gb) == GB_ERR_INVALID_ARGUMENT);
    /* A cable has two ends. */
    GBT_CHECK(t, gb_link_init(&link, b.gb, b.gb) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, link.console[0] == NULL && link.console[1] == NULL);
    GBT_CHECK(t, link.bit[0] == 0x5Au && link.bit[1] == 0x5Au);
    GBT_CHECK(t, link.lead == 0x5A);
    free(b.memory);
}

/* --- The cable (M4) ------------------------------------------------------- */

/* A byte each way: the master clocks, and each console ends with the
 * other's byte, its SC bit 7 clear and IF bit 3 set (Pan Docs, "Serial
 * Data Transfer"; SameBoy's cable, libretro/libretro.c:336-359). Either
 * console may be the master. */
static void test_a_byte_each_way(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < 2u; m++) {
        pair *p = m == 0u ? pair_new(master_a5, sizeof master_a5, slave_3c,
                                     sizeof slave_3c)
                          : pair_new(slave_3c, sizeof slave_3c, master_a5,
                                     sizeof master_a5);

        run(p, 200u);
        GBT_CHECK(t, sc(p, m) == 0xFFu && sc(p, 1u - m) == 0xFEu);
        GBT_CHECK(t, !requested(p, m) && !requested(p, 1u - m));
        run(p, TRANSFER);
        GBT_CHECK(t, sb(p, m) == 0x3Cu);
        GBT_CHECK(t, sb(p, 1u - m) == 0xA5u);
        GBT_CHECK(t, sc(p, m) == 0x7Fu && sc(p, 1u - m) == 0x7Eu);
        GBT_CHECK(t, requested(p, m) && requested(p, 1u - m));
        pair_free(p);
    }
}

/* The cable keeps the bit of the last start and gives it at every end
 * until another start: the master's outgoing bit is fixed at the start,
 * whatever its SB holds at the end (M4; libretro.c, serial_start1(),
 * serial_end1()). Before any start the line is high (libretro.c:336). The
 * bit the end returns is the other console's, read before its pulse. */
static void test_the_cable_keeps_the_bit_of_the_start(gbt_ctx *t)
{
    static const uint8_t idle[] = {0x76};
    static const uint8_t slave[] = {ARM(0x80, 0x80), 0x76};
    unsigned m;

    for (m = 0; m < 2u; m++) {
        pair *p = m == 0u ? pair_new(idle, sizeof idle, slave, sizeof slave)
                          : pair_new(slave, sizeof slave, idle, sizeof idle);
        unsigned other = 1u - m;

        run(p, 200u);
        /* Nothing started yet: a 1 goes over, and the slave's bit 7, a
         * 1, comes back, taken before the pulse moved it out. */
        GBT_CHECK(t, gb_link_bit_end(&p->link, m) == 1);
        GBT_CHECK(t, sb(p, other) == 0x01u);
        gb_link_bit_start(&p->link, m, 0);
        GBT_CHECK(t, gb_link_bit_end(&p->link, m) == 0);
        GBT_CHECK(t, sb(p, other) == 0x02u);
        GBT_CHECK(t, gb_link_bit_end(&p->link, m) == 0);
        GBT_CHECK(t, sb(p, other) == 0x04u);
        /* Not 0 is a 1, whatever its low byte: the cable keeps a bit. */
        gb_link_bit_start(&p->link, m, 256);
        GBT_CHECK(t, gb_link_bit_end(&p->link, m) == 0);
        GBT_CHECK(t, sb(p, other) == 0x09u);
        /* The other console's own bit is not touched by this one's. */
        gb_link_bit_start(&p->link, other, 0);
        GBT_CHECK(t, gb_link_bit_end(&p->link, m) == 0);
        GBT_CHECK(t, sb(p, other) == 0x13u);
        pair_free(p);
    }
}

/* A slave that leaves SC bit 7 clear takes no pulse and answers zeros:
 * its SB stays and the master reads $00 (M3; SameBoy
 * GB_serial_get_data_bit(), GB_serial_set_data_bit(), Core/gb.c:
 * 1350-1386). */
static void test_a_slave_that_is_not_armed(gbt_ctx *t)
{
    static const uint8_t slave[] = {ARM(0x3C, 0x00), 0x76};
    pair *p = pair_new(master_a5, sizeof master_a5, slave, sizeof slave);

    run(p, TRANSFER);
    GBT_CHECK(t, sb(p, 0u) == 0x00u && sc(p, 0u) == 0x7Fu);
    GBT_CHECK(t, sb(p, 1u) == 0x3Cu && !requested(p, 1u));
    pair_free(p);
}

/* --- Two masters, two slaves (M6) ----------------------------------------- */

/* Two masters each clock their own byte and the cable carries nothing:
 * each end finds the other on its internal clock, which answers 1 and
 * drops the pulse. But for the last bit of the console that ends second:
 * both end in the same instant, console 0 runs first and clears its SC
 * bit 7, and console 1's last end then asks a console whose SC bit 7 is
 * clear, which answers 0. So console 0 reads $FF and console 1 $FE, as
 * on two linked SameBoys (phase-14.md, "Step 1 as built"; maintainer's
 * decision on Q9, 2026-12-14). It comes from the order the session runs
 * the consoles in; no source says what hardware does. */
static void test_two_masters(gbt_ctx *t)
{
    static const uint8_t master[] = {ARM(0x00, 0x81), 0x76};
    pair *p = pair_new(master, sizeof master, master, sizeof master);

    run(p, TRANSFER);
    GBT_CHECK(t, sb(p, 0u) == 0xFFu);
    GBT_CHECK(t, sb(p, 1u) == 0xFEu);
    GBT_CHECK(t, sc(p, 0u) == 0x7Fu && sc(p, 1u) == 0x7Fu);
    GBT_CHECK(t, requested(p, 0u) && requested(p, 1u));
    pair_free(p);
}

/* Two slaves wait for ever: nobody clocks (M6). */
static void test_two_slaves(gbt_ctx *t)
{
    static const uint8_t other[] = {ARM(0xA5, 0x80), 0x76};
    pair *p = pair_new(slave_3c, sizeof slave_3c, other, sizeof other);

    run(p, 16u * TRANSFER);
    GBT_CHECK(t, sb(p, 0u) == 0x3Cu && sb(p, 1u) == 0xA5u);
    GBT_CHECK(t, sc(p, 0u) == 0xFEu && sc(p, 1u) == 0xFEu);
    GBT_CHECK(t, !requested(p, 0u) && !requested(p, 1u));
    pair_free(p);
}

/* --- STOP (M8) ------------------------------------------------------------ */

/* A slave in STOP takes the master's byte, since the clock is the
 * master's, and stays stopped: IF bit 3 does not wake it (SameBoy
 * GB_serial_set_data_bit() does not look at the CPU; phase-6.md). */
static void test_a_slave_in_stop_takes_the_byte(gbt_ctx *t)
{
    static const uint8_t slave[] = {ARM(0x3C, 0x80), 0x10, 0x00, MARK, 0x76};
    pair *p = pair_new(master_a5, sizeof master_a5, slave, sizeof slave);

    run(p, TRANSFER);
    GBT_CHECK(t, sb(p, 0u) == 0x3Cu && sb(p, 1u) == 0xA5u);
    GBT_CHECK(t, requested(p, 1u) && sc(p, 1u) == 0x7Eu);
    GBT_CHECK(t, reg_b(p, 1u) != 0x77u);
    pair_free(p);
}

/* A master in STOP clocks nothing: its counter is frozen, so its
 * transfer waits and the slave with it, while the session goes on
 * running both. A selected button wakes it and the byte goes over
 * (phase-6.md, M5; phase-14.md, M8). */
static void test_a_master_in_stop_waits(gbt_ctx *t)
{
    /* JOYP = $10 selects the buttons' row, so A wakes the console. */
    static const uint8_t master[] = {
        0x3E, 0x10, 0xE0, 0x00, NOPS8, ARM(0xA5, 0x81), 0x10, 0x00, MARK, 0x76,
    };
    pair *p = pair_new(master, sizeof master, slave_3c, sizeof slave_3c);

    run(p, 16u * TRANSFER);
    GBT_CHECK(t, sc(p, 0u) == 0xFFu && sc(p, 1u) == 0xFEu);
    GBT_CHECK(t, !requested(p, 0u) && !requested(p, 1u));
    GBT_CHECK(t, reg_b(p, 0u) != 0x77u);
    /* The session kept both consoles in step meanwhile. */
    GBT_CHECK(t, p->s[1].ran >= 16u * TRANSFER);
    gb_set_joypad(p->s[0].gb, GB_BUTTON_A);
    run(p, 18u * TRANSFER);
    GBT_CHECK(t, reg_b(p, 0u) == 0x77u);
    GBT_CHECK(t, sb(p, 0u) == 0x3Cu && sb(p, 1u) == 0xA5u);
    GBT_CHECK(t, requested(p, 0u) && requested(p, 1u));
    pair_free(p);
}

/* --- The session (M10, D7) ------------------------------------------------ */

/* The console that has run fewer clocks runs one instruction, console 0
 * when they are level (SameBoy libretro/libretro.c:1484-1492: "if (delta
 * >= 0) delta -= GB_run(&gameboy[0]); else delta += GB_run(&gameboy[1]);").
 * Console 0 runs NOPs, 4 clocks each, and console 1 a JP to itself, 16
 * clocks: from level, 0 runs, then 1, then 0 until it has caught up, and
 * once more for being level. */
static void test_the_console_behind_runs_next(gbt_ctx *t)
{
    static const uint8_t jp[] = {0xC3, 0x00, 0x01};
    static const uint8_t nops[] = {0x00};
    static const unsigned order[] = {0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static side a, b;
    gb_link_t link;
    uint64_t ran[2] = {0u, 0u};
    unsigned i;

    core_new(&a, GB_MODEL_DMG_B, nops, sizeof nops, 0x00u);
    core_new(&b, GB_MODEL_DMG_B, jp, sizeof jp, 0x76u);
    if (gb_link_init(&link, a.gb, b.gb) != GB_OK)
        abort();
    for (i = 0; i < GBT_COUNT(order); i++) {
        unsigned next = gb_link_next(&link);
        uint64_t before = gb_clock_count(next == 0u ? a.gb : b.gb);
        uint32_t clocks = gb_link_step(&link);

        GBT_CHECK(t, next == order[i]);
        GBT_CHECK(t, clocks == (next == 0u ? 4u : 16u));
        /* One instruction of that core, and none of the other. */
        GBT_CHECK(t,
                  gb_clock_count(next == 0u ? a.gb : b.gb) == before + clocks);
        ran[next & 1u] += clocks;
        GBT_CHECK(t, gb_clock_count(a.gb) - ran[0]
                         == gb_clock_count(b.gb) - ran[1]);
    }
    free(a.memory);
    free(b.memory);
}

/* So the two never stand more than one instruction apart, 24 clocks,
 * whatever each runs: here a transfer, HALT and an interrupt's
 * dispatch. */
static void test_the_consoles_stay_one_instruction_apart(gbt_ctx *t)
{
    /* IE = serial, EI, a transfer, HALT; the handler at $0058 is HALTs,
     * which IF bit 3 keeps leaving. */
    static const uint8_t master[] = {
        0x3E, 0x08, 0xE0, 0xFF, 0xFB, ARM(0xA5, 0x81), 0x76, 0x18, 0xFE,
    };
    pair *p = pair_new(master, sizeof master, slave_3c, sizeof slave_3c);
    int worst = 0;
    unsigned i;

    for (i = 0; i < 20000u; i++) {
        unsigned next = gb_link_next(&p->link);
        int64_t apart;

        GBT_CHECK(t, next == (p->s[0].ran <= p->s[1].ran ? 0u : 1u));
        p->s[next].ran += gb_link_step(&p->link);
        apart = (int64_t)p->s[0].ran - (int64_t)p->s[1].ran;
        if (apart < 0)
            apart = -apart;
        if (apart > worst)
            worst = (int)apart;
    }
    GBT_CHECK(t, worst > 0 && worst <= LONGEST);
    GBT_CHECK(t, sb(p, 1u) == 0xA5u);
    pair_free(p);
}

/* --- The link's save state (docs/research/phase-14.md, D9) -----------------
 */

static const uint8_t nops[] = {NOPS8};

/* A CGB's general transfer stops the CPU until its last byte, so the step
 * that starts one of 2,048 bytes runs 4,100 clocks more than its
 * instruction, in either speed (Pan Docs, "VRAM DMA Transfers"; SameBoy
 * GB_hdma_run(); phase-15.md, "Step 15 as built"). The lead goes that far
 * from level, and a state saved there loads. */
static void test_a_general_transfer_is_one_long_step(gbt_ctx *t)
{
    /* The LCD off, HDMA1-4 = 0 (from $0000 to $8000), HDMA5 = $7F: 128
     * blocks of 16 bytes. */
    static const uint8_t gdma[] = {
        0xAF, 0xE0, 0x40, 0xE0, 0x51, 0xE0, 0x52, 0xE0, 0x53,
        0xE0, 0x54, 0x3E, 0x7F, 0xE0, 0x55, 0x18, 0xFE,
    };
    pair *p = pair_of(GB_MODEL_CGB_E, gdma, sizeof gdma, nops, sizeof nops);
    gb_link_t back = p->link;
    uint8_t state[GB_LINK_STATE_SIZE];
    int32_t worst = 0;
    unsigned i;
    int loads = 1;

    for (i = 0; i < 2000u; i++) {
        gb_link_step(&p->link);
        if (p->link.lead > worst)
            worst = p->link.lead;
        if (-p->link.lead > worst)
            worst = -p->link.lead;
        loads &= gb_link_save_state(&p->link, state, sizeof state)
                 && gb_link_load_state(&back, state, sizeof state)
                 && back.lead == p->link.lead;
    }
    GBT_CHECK(t, worst > 4100);
    GBT_CHECK(t, loads);
    pair_free(p);
}

/* Every byte of a state from `at` on, for `count` of them, is `value`. */
static int all_bytes(const uint8_t *at, unsigned count, uint8_t value)
{
    while (count-- > 0u)
        if (*at++ != value)
            return 0;
    return 1;
}

/* A console whose host holds its CPU (gb_link.h; SameBoy Core/gb.c:1197-
 * 1210, 228 ticks for each GB_run() of a held console): a hold counts
 * 114 clocks for the console that runs next and runs no instruction of
 * either, so the other one catches up by its own steps. */
static void test_a_hold_counts_clocks_and_runs_nothing(gbt_ctx *t)
{
    pair *p = pair_new(nops, sizeof nops, nops, sizeof nops);
    unsigned steps = 0;

    GBT_CHECK(t, GB_LINK_HELD_CLOCKS == 114u);
    GBT_CHECK(t, gb_link_next(&p->link) == 0u);
    GBT_CHECK(t, !gb_link_hold(&p->link));
    GBT_CHECK(t, p->link.lead == -114 && p->link.held[0] == 114u);
    GBT_CHECK(t, p->link.held[1] == 0u);
    GBT_CHECK(t, gb_clock_count(p->s[0].gb) == 0u);
    GBT_CHECK(t, gb_clock_count(p->s[1].gb) == 0u);
    /* Console 1 runs NOPs, 4 clocks each, until it is level: 29 of them
     * pass the 114. */
    while (gb_link_next(&p->link) == 1u) {
        GBT_CHECK(t, gb_link_step(&p->link) == 4u);
        steps++;
    }
    GBT_CHECK(t, steps == 29u && p->link.lead == 2);
    GBT_CHECK(t, gb_clock_count(p->s[0].gb) == 0u);
    GBT_CHECK(t, gb_clock_count(p->s[1].gb) == 116u);

    /* The far side held: the lead moves the other way, to its end. */
    p->link.lead = -1;
    GBT_CHECK(t, !gb_link_hold(&p->link));
    GBT_CHECK(t, p->link.lead == 113 && p->link.held[1] == 114u);
    GBT_CHECK(t, p->link.held[0] == 114u);
    GBT_CHECK(t, gb_clock_count(p->s[1].gb) == 116u);
    pair_free(p);
}

/* A frame of a held console is GB_CLOCKS_PER_FRAME held clocks, 616
 * holds, counted apart for each console: 106 frames are the 7,443,744
 * clocks SameBoy's SGB2 has at its first instruction. */
static void test_a_held_frame_ends_every_616_holds(gbt_ctx *t)
{
    pair *p = pair_new(nops, sizeof nops, nops, sizeof nops);
    unsigned i, frame, frames = 0;

    GBT_CHECK(t, GB_CLOCKS_PER_FRAME / GB_LINK_HELD_CLOCKS == 616u);
    p->link.lead = -1;
    GBT_CHECK(t, !gb_link_hold(&p->link)); /* console 1, once */
    for (frame = 0; frame < 2u; frame++) {
        for (i = 1; i <= 616u; i++) {
            int ended;

            p->link.lead = 0;
            ended = gb_link_hold(&p->link);
            GBT_CHECK(t, ended == (i == 616u));
            GBT_CHECK(t, p->link.held[0] == (i % 616u) * 114u);
            frames += ended ? 1u : 0u;
        }
    }
    GBT_CHECK(t, frames == 2u && p->link.held[1] == 114u);
    GBT_CHECK(t, 106u * 616u * GB_LINK_HELD_CLOCKS == 7443744u);
    pair_free(p);
}

/* A host that resets a held console, or loads another moment of it,
 * starts that console's frame again: its held clocks go, the other
 * console's and the lead stay, so the frame of the new hold lasts its
 * 616 holds and not what was left of the old one (docs/research/
 * phase-14.md, the addendum of D12, A4; the review of step 4b, S2). */
static void test_a_restarted_console_holds_a_whole_frame(gbt_ctx *t)
{
    pair *p = pair_new(nops, sizeof nops, nops, sizeof nops);
    unsigned i;

    for (i = 0; i < 300u; i++) {
        p->link.lead = 0;
        GBT_CHECK(t, !gb_link_hold(&p->link));
        p->link.lead = -1;
        GBT_CHECK(t, !gb_link_hold(&p->link));
    }
    p->link.lead = -7;
    gb_link_restart(&p->link, 0);
    GBT_CHECK(t, p->link.held[0] == 0u);
    GBT_CHECK(t, p->link.held[1] == 300u * GB_LINK_HELD_CLOCKS);
    GBT_CHECK(t, p->link.lead == -7);
    for (i = 1; i <= 616u; i++) {
        p->link.lead = 0;
        GBT_CHECK(t, gb_link_hold(&p->link) == (i == 616u));
    }
    pair_free(p);
}

/* The layout in gb_link.h: a version, the two bits, the lead in two's
 * complement and each console's held clocks, every number low byte
 * first. A save writes no byte past it. */
static void test_the_state_is_the_bits_and_the_lead(gbt_ctx *t)
{
    pair *p = pair_new(nops, sizeof nops, nops, sizeof nops);
    uint8_t state[GB_LINK_STATE_SIZE + 1u];

    memset(state, 0xEE, sizeof state);
    GBT_CHECK(t, gb_link_save_state(&p->link, state, sizeof state));
    GBT_CHECK(t, GB_LINK_STATE_SIZE == 15u);
    GBT_CHECK(t, state[0] == 2u && state[1] == 1u && state[2] == 1u);
    GBT_CHECK(t, all_bytes(state + 3, 12u, 0u));
    GBT_CHECK(t, state[GB_LINK_STATE_SIZE] == 0xEEu);

    gb_link_bit_start(&p->link, 0u, 0);
    p->link.lead = -114;
    p->link.held[0] = 114u;
    p->link.held[1] = 70110u; /* a frame less one hold: $0111DE */
    GBT_CHECK(t, gb_link_save_state(&p->link, state, GB_LINK_STATE_SIZE));
    GBT_CHECK(t, state[1] == 0u && state[2] == 1u);
    GBT_CHECK(t, state[3] == 0x8Eu && all_bytes(state + 4, 3u, 0xFFu));
    GBT_CHECK(t, state[7] == 114u && all_bytes(state + 8, 3u, 0u));
    GBT_CHECK(t, state[11] == 0xDEu && state[12] == 0x11u && state[13] == 1u
                     && state[14] == 0u);
    gb_link_bit_start(&p->link, 0u, 1);
    gb_link_bit_start(&p->link, 1u, 0);
    p->link.lead = 113;
    GBT_CHECK(t, gb_link_save_state(&p->link, state, GB_LINK_STATE_SIZE));
    GBT_CHECK(t, state[1] == 1u && state[2] == 0u);
    GBT_CHECK(t, state[3] == 113u && all_bytes(state + 4, 3u, 0u));

    GBT_CHECK(t, !gb_link_save_state(&p->link, state, GB_LINK_STATE_SIZE - 1u));
    GBT_CHECK(t, !gb_link_save_state(&p->link, NULL, GB_LINK_STATE_SIZE));
    GBT_CHECK(t, !gb_link_save_state(NULL, state, GB_LINK_STATE_SIZE));
    pair_free(p);
}

/* A load brings back every value at each end of its range and keeps the
 * two cores the link joins. */
static void test_a_load_brings_the_link_back(gbt_ctx *t)
{
    static const int32_t leads[] = {-4124, -1, 0, 1, 4123};
    static const uint32_t helds[] = {0u, 114u, 35112u, 70110u, 228u};
    pair *p = pair_new(nops, sizeof nops, nops, sizeof nops);
    uint8_t state[GB_LINK_STATE_SIZE];
    unsigned i, bits;

    for (i = 0; i < GBT_COUNT(leads); i++) {
        for (bits = 0; bits < 4u; bits++) {
            p->link.bit[0] = (uint8_t)(bits & 1u);
            p->link.bit[1] = (uint8_t)(bits >> 1);
            p->link.lead = leads[i];
            p->link.held[0] = helds[i];
            p->link.held[1] = helds[4u - i];
            GBT_CHECK(t, gb_link_save_state(&p->link, state, sizeof state));
            p->link.bit[0] ^= 1u;
            p->link.bit[1] ^= 1u;
            p->link.lead = 5;
            p->link.held[0] = p->link.held[1] = 1140u;
            GBT_CHECK(t, gb_link_load_state(&p->link, state, sizeof state));
            GBT_CHECK(t, p->link.held[0] == helds[i]);
            GBT_CHECK(t, p->link.held[1] == helds[4u - i]);
            GBT_CHECK(t, p->link.bit[0] == (bits & 1u));
            GBT_CHECK(t, p->link.bit[1] == (bits >> 1));
            GBT_CHECK(t, p->link.lead == leads[i]);
            GBT_CHECK(t, p->link.console[0] == p->s[0].gb);
            GBT_CHECK(t, p->link.console[1] == p->s[1].gb);
        }
    }
    pair_free(p);
}

/* A refused load leaves the link untouched: another length or version
 * (step 4's 1 among them), a bit that is not 0 or 1, a lead past one
 * step either way, held clocks that are no whole number of holds or
 * reach a frame ($011250 is 70,224). */
static void test_a_refused_load_changes_nothing(gbt_ctx *t)
{
    static const struct {
        unsigned at;
        uint8_t value;
    } bad[] = {
        {0, 0},   {0, 1},  {0, 3},    {1, 2},    {2, 2},  {1, 0xFF},
        {5, 0},   {4, 1},  {6, 0x80}, {6, 0x7F}, {5, 1},  {7, 113},
        {7, 115}, {11, 1}, {8, 0x13}, {10, 1},   {14, 1}, {12, 0x12},
    };
    pair *p = pair_new(nops, sizeof nops, nops, sizeof nops);
    uint8_t good[GB_LINK_STATE_SIZE + 1u], state[GB_LINK_STATE_SIZE + 1u];
    unsigned i;

    gb_link_bit_start(&p->link, 1u, 0);
    p->link.lead = -7;
    p->link.held[0] = 114u;
    GBT_CHECK(t, gb_link_save_state(&p->link, good, sizeof good));
    good[GB_LINK_STATE_SIZE] = 0;
    p->link.bit[0] = 0u;
    p->link.bit[1] = 1u;
    p->link.lead = 11;
    p->link.held[0] = 228u;
    p->link.held[1] = 342u;
    for (i = 0; i <= GBT_COUNT(bad) + 5u; i++) {
        size_t size = GB_LINK_STATE_SIZE;

        memcpy(state, good, sizeof state);
        if (i < GBT_COUNT(bad))
            state[bad[i].at] = bad[i].value;
        else if (i == GBT_COUNT(bad))
            size--;
        else if (i == GBT_COUNT(bad) + 1u)
            size++;
        else if (i == GBT_COUNT(bad) + 2u) {
            /* a lead of -4,125: $FFFFEFE3 */
            state[3] = 0xE3u;
            state[4] = 0xEFu;
            state[5] = state[6] = 0xFFu;
        } else if (i == GBT_COUNT(bad) + 3u) {
            /* a whole frame held: $011250 */
            state[7] = 0x50u;
            state[8] = 0x12u;
            state[9] = 1u;
        } else if (i == GBT_COUNT(bad) + 4u) {
            /* a lead of 4,124: $0000101C */
            state[3] = 0x1Cu;
            state[4] = 0x10u;
            state[5] = state[6] = 0x00u;
        }
        GBT_CHECK(t,
                  !gb_link_load_state(
                      &p->link, i == GBT_COUNT(bad) + 5u ? NULL : state, size));
        GBT_CHECK(t, p->link.bit[0] == 0u && p->link.bit[1] == 1u);
        GBT_CHECK(t, p->link.lead == 11);
        GBT_CHECK(t, p->link.held[0] == 228u && p->link.held[1] == 342u);
        GBT_CHECK(t, p->link.console[0] == p->s[0].gb);
    }
    GBT_CHECK(t, !gb_link_load_state(NULL, good, GB_LINK_STATE_SIZE));
    GBT_CHECK(t, gb_link_load_state(&p->link, good, GB_LINK_STATE_SIZE));
    GBT_CHECK(t, p->link.bit[0] == 1u && p->link.bit[1] == 0u);
    GBT_CHECK(t, p->link.lead == -7);
    GBT_CHECK(t, p->link.held[0] == 114u && p->link.held[1] == 0u);
    pair_free(p);
}

/* What a run leaves behind, for two runs to be told apart. */
typedef struct outcome {
    uint8_t sb[2], sc[2], b[2];
    uint64_t clock[2];
    gb_link_t link;
} outcome;

static void outcome_of(pair *p, outcome *o)
{
    unsigned c;

    for (c = 0; c < 2u; c++) {
        o->sb[c] = sb(p, c);
        o->sc[c] = sc(p, c);
        o->b[c] = reg_b(p, c);
        o->clock[c] = gb_clock_count(p->s[c].gb);
    }
    o->link = p->link;
}

static int same_outcome(const outcome *a, const outcome *b)
{
    return memcmp(a->sb, b->sb, 2) == 0 && memcmp(a->sc, b->sc, 2) == 0
           && memcmp(a->b, b->b, 2) == 0 && a->clock[0] == b->clock[0]
           && a->clock[1] == b->clock[1] && a->link.bit[0] == b->link.bit[0]
           && a->link.bit[1] == b->link.bit[1] && a->link.lead == b->link.lead;
}

/* A session cut by a state between any two of its instructions, a byte
 * in flight each way included, and loaded into two other cores and
 * another link, runs on as the session that was never cut: both
 * consoles' states and the cable's block are one moment (D9). The
 * consoles run instructions of 4, 8, 12 and 16 clocks, so the cuts find
 * them level and apart, either one ahead. */
static void test_a_session_cut_at_any_instruction_runs_on_the_same(gbt_ctx *t)
{
    /* The master sends $A5 and then, the slave armed again, $3C. */
    static const uint8_t master[] = {ARM(0xA5, 0x81),
                                     0x21,
                                     0x00,
                                     0xC0,
                                     0x34,
                                     0x34,
                                     0xF0,
                                     0x02,
                                     0xCB,
                                     0x7F,
                                     0x20,
                                     0xF8,
                                     ARM(0x3C, 0x81),
                                     MARK};
    static const uint8_t slave[] = {
        ARM(0x5A, 0x80), 0xF0, 0x02, 0xCB, 0x7F, 0x20, 0xFA,
        ARM(0xC3, 0x80), MARK};
    const unsigned steps = 3000u;
    pair *whole = pair_new(master, sizeof master, slave, sizeof slave);
    outcome uncut;
    size_t core = gb_state_size(whole->s[0].gb);
    uint8_t *state = malloc(2u * core + GB_LINK_STATE_SIZE);
    unsigned cut, i, in_flight = 0, apart = 0;

    if (state == NULL)
        abort();
    for (i = 0; i < steps; i++)
        (void)gb_link_step(&whole->link);
    outcome_of(whole, &uncut);
    GBT_CHECK(t, uncut.sb[0] == 0xC3u && uncut.sb[1] == 0x3Cu);
    GBT_CHECK(t, uncut.b[0] == 0x77u && uncut.b[1] == 0x77u);

    for (cut = 1u; cut < steps; cut += 1u) {
        pair *first = pair_new(master, sizeof master, slave, sizeof slave);
        pair *second = pair_new(master, sizeof master, slave, sizeof slave);
        outcome o;

        for (i = 0; i < cut; i++)
            (void)gb_link_step(&first->link);
        in_flight += (sc(first, 0u) & 0x80u) != 0u && sb(first, 0u) != 0xA5u
                     && sb(first, 0u) != 0x3Cu;
        apart += first->link.lead != 0;
        if (gb_save_state(first->s[0].gb, state, core) != GB_OK
            || gb_save_state(first->s[1].gb, state + core, core) != GB_OK
            || !gb_link_save_state(&first->link, state + 2u * core,
                                   GB_LINK_STATE_SIZE)
            || gb_load_state(second->s[0].gb, state, core) != GB_OK
            || gb_load_state(second->s[1].gb, state + core, core) != GB_OK
            || !gb_link_load_state(&second->link, state + 2u * core,
                                   GB_LINK_STATE_SIZE))
            abort();
        pair_free(first);
        for (i = cut; i < steps; i++)
            (void)gb_link_step(&second->link);
        outcome_of(second, &o);
        if (!GBT_CHECK(t, same_outcome(&o, &uncut))) {
            pair_free(second);
            break;
        }
        pair_free(second);
    }
    /* The cuts did fall inside a byte, and with the consoles apart. */
    GBT_CHECK(t, in_flight > 100u);
    GBT_CHECK(t, apart > 100u);
    free(state);
    pair_free(whole);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"only models with the port are linked",
         test_only_models_with_the_port_are_linked},
        {"a byte each way", test_a_byte_each_way},
        {"the cable keeps the bit of the start",
         test_the_cable_keeps_the_bit_of_the_start},
        {"a slave that is not armed", test_a_slave_that_is_not_armed},
        {"two masters", test_two_masters},
        {"two slaves", test_two_slaves},
        {"a slave in STOP takes the byte", test_a_slave_in_stop_takes_the_byte},
        {"a master in STOP waits", test_a_master_in_stop_waits},
        {"the console behind runs next", test_the_console_behind_runs_next},
        {"the consoles stay one instruction apart",
         test_the_consoles_stay_one_instruction_apart},
        {"a hold counts clocks and runs nothing",
         test_a_hold_counts_clocks_and_runs_nothing},
        {"a held frame ends every 616 holds",
         test_a_held_frame_ends_every_616_holds},
        {"a restarted console holds a whole frame",
         test_a_restarted_console_holds_a_whole_frame},
        {"the state is the bits and the lead",
         test_the_state_is_the_bits_and_the_lead},
        {"a general transfer is one long step",
         test_a_general_transfer_is_one_long_step},
        {"a load brings the link back", test_a_load_brings_the_link_back},
        {"a refused load changes nothing", test_a_refused_load_changes_nothing},
        {"a session cut at any instruction runs on the same",
         test_a_session_cut_at_any_instruction_runs_on_the_same},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

/*
 * The CGB's speed switch (docs/research/phase-15.md, M8 and "Step 12 as
 * built"; Pan Docs, "FF4D - KEY1/SPD", "Using the STOP Instruction";
 * SameBoy stop(), sm83_cpu.c:385-453, and GB_advance_cycles(),
 * timing.c:472-561, at ea667ad7).
 *
 * Each case runs code from $0100 on a CGB-E with no boot ROM, the rest
 * of the ROM a sled of NOPs. Times are the core's clocks of 4 MiHz: a
 * T-cycle is one in single speed and half of one in double speed.
 */
#include "core.h"
#include "gbt.h"
#include "scramble.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u
#define KEY1     0xFF4Du
#define STOP_AT  0x0104u /* where SWITCH's STOP is */

/* LD A,1; LDH (KEY1),A; STOP. */
static const uint8_t SWITCH[] = {0x3E, 0x01, 0xE0, 0x4D, 0x10, 0x00};

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

/* SWITCH at $0100 and again at $0150, the CGB flag set. */
static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    memcpy(b->rom + 0x0100u, SWITCH, sizeof SWITCH);
    memcpy(b->rom + 0x0150u, SWITCH, sizeof SWITCH);
    b->rom[0x0143u] = 0x80u;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_CGB_E, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    b->gb->ie = 0x00u;
    b->gb->iflag = 0x00u;
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* Steps until the CPU, not halted, has reached `pc`. Returns the clocks
 * that took, 0 if it never did. The step that ends a pause runs the
 * next instruction too, as the one that ends a HALT does (cpu.c), so
 * after a pause PC is one NOP past `pc`. */
static uint64_t run_to(bench *b, uint16_t pc)
{
    uint64_t start = gb_clock_count(b->gb);
    unsigned n;

    for (n = 0; n < 200000u; n++) {
        if (b->gb->cpu.pc >= pc && !b->gb->cpu.halted)
            return gb_clock_count(b->gb) - start;
        gb_step(b->gb);
    }
    return 0u;
}

/* The LCD off, so that no interrupt comes and no alignment counts. */
static void lcd_off(bench *b)
{
    gb_bus_write(b->gb, 0xFF40u, 0x00u);
    b->gb->iflag = 0x00u;
}

/* KEY1 reads its bit 0, armed, and bit 7, the speed, the rest set; only
 * bit 0 is written (Pan Docs, "FF4D - KEY1/SPD"; SameBoy memory.c:
 * 714-718, 1697-1701). A reset is back in single speed. */
static void test_key1(gbt_ctx *t)
{
    bench *b = bench_new();

    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu);
    gb_bus_write(b->gb, KEY1, 0xFEu);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu);
    gb_bus_write(b->gb, KEY1, 0xFFu);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Fu);
    gb_bus_write(b->gb, KEY1, 0x00u);
    lcd_off(b);
    GBT_CHECK(t, run_to(b, STOP_AT + 2u) != 0u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0xFEu);
    gb_bus_write(b->gb, KEY1, 0x01u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0xFFu);
    gb_reset(b->gb);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu);
    GBT_CHECK(t, !b->gb->cgb.double_speed && !b->gb->cgb.switching);
    GBT_CHECK(t, gb_step(b->gb) == 8u); /* LD A,n: 2 M-cycles of 4 */
    bench_free(b);
}

/* With no request pending STOP is two bytes long and the CPU pauses,
 * halted, for $20008 T-cycles, the first 5 of which give the 8 MiHz
 * side no time (sm83_cpu.c:426-436). To double speed the speed changes
 * 6 T-cycles after STOP (:422-423): STOP's two M-cycles are 8 clocks,
 * the pause's sixth T-cycle a whole clock and the other $20002 half a
 * clock each, 65,546 in all. Back to single speed the change is at
 * once (:419-420): STOP's 4 clocks and $20003 more. */
static void test_pause(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off(b);
    GBT_CHECK(t, run_to(b, STOP_AT) == 5u * 4u);
    gb_step(b->gb);
    GBT_CHECK(t, b->gb->cpu.halted && !b->gb->cpu.stopped);
    GBT_CHECK(t, b->gb->cgb.pause == 0x20008u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu);
    /* The pause's first M-cycle is held whole: no clock passes, so the
     * step runs on to the second, which a step must (gb.h, gb_step). */
    GBT_CHECK(t, gb_step(b->gb) == 2u);
    GBT_CHECK(t, b->gb->cgb.pause == 0x20000u);
    GBT_CHECK(t, run_to(b, STOP_AT + 2u) == 65546u - 8u - 2u + 2u);
    GBT_CHECK(t, b->gb->cpu.pc == STOP_AT + 3u); /* and a NOP */
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0xFEu);
    GBT_CHECK(t, !b->gb->cgb.switching);
    GBT_CHECK(t, gb_step(b->gb) == 2u); /* a NOP */

    GBT_CHECK(t, run_to(b, 0x0154u) != 0u);
    GBT_CHECK(t, run_to(b, 0x0156u) == 4u + 0x20003u + 4u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu);
    GBT_CHECK(t, gb_step(b->gb) == 4u);
    bench_free(b);
}

/* The pause is entered as a HALT is: its first M-cycle notes whether
 * the PPU is in HBlank, for an HBlank transfer to copy a block on the
 * wake or not (allow_hdma_on_wake = STAT & 3, after STOP's second byte
 * is read: sm83_cpu.c:404-405, 444-447). STOP is placed so that mode 3
 * ends during that read: the pause begins in mode 0 and notes it. */
static void test_pause_notes_the_mode(gbt_ctx *t)
{
    bench *b = bench_new();
    gb_core_t *gb = b->gb;
    size_t size = gb_core_size();
    void *last[2];
    unsigned n;

    last[0] = malloc(size);
    last[1] = malloc(size);
    if (last[0] == NULL || last[1] == NULL)
        abort();
    gb->cpu.pc = 0x0200u; /* NOPs */
    memcpy(last[0], gb, size);
    memcpy(last[1], gb, size);
    for (n = 0; n < 40000u; n++) {
        unsigned before = gb_bus_read(gb, 0xFF41u) & 0x03u;

        memcpy(last[1], last[0], size);
        memcpy(last[0], gb, size);
        gb_step(gb);
        if (before == 3u && (gb_bus_read(gb, 0xFF41u) & 0x03u) == 0u)
            break;
    }
    GBT_CHECK(t, n < 40000u);
    memcpy(gb, last[1], size); /* mode 3 ends 2 M-cycles from here */
    gb->cgb.key1 = 1u;
    gb->cpu.pc = STOP_AT;
    gb->dma.hdma.wake = 1u;
    gb_step(gb);
    gb_step(gb);
    GBT_CHECK(t, gb->cpu.halted && gb->cgb.pause != 0u);
    GBT_CHECK(t, (gb_bus_read(gb, 0xFF41u) & 0x03u) == 0u);
    GBT_CHECK(t, gb->dma.hdma.wake == 0u);
    free(last[0]);
    free(last[1]);
    bench_free(b);
}

/* With a request pending and IME clear STOP is one byte long and
 * nothing pauses (sm83_cpu.c:397-405, 447-449). To double speed one
 * T-cycle is held and the speed changes after 6: the next two M-cycles
 * are 3 single-speed T-cycles, then 2 and 2 halves, 3 clocks each. */
static void test_no_pause_with_request(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off(b);
    b->gb->ie = 0x04u;
    GBT_CHECK(t, run_to(b, STOP_AT) != 0u);
    b->gb->iflag = 0x04u;
    GBT_CHECK(t, gb_step(b->gb) == 4u);
    GBT_CHECK(t, b->gb->cpu.pc == STOP_AT + 1u && !b->gb->cpu.halted);
    GBT_CHECK(t, b->gb->cgb.pause == 0u);
    GBT_CHECK(t, gb_step(b->gb) == 3u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu); /* not yet */
    GBT_CHECK(t, gb_step(b->gb) == 3u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0xFEu);
    GBT_CHECK(t, !b->gb->cgb.switching);
    GBT_CHECK(t, gb_step(b->gb) == 2u);

    GBT_CHECK(t, run_to(b, 0x0154u) != 0u);
    GBT_CHECK(t, gb_step(b->gb) == 2u);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Eu); /* at once */
    GBT_CHECK(t, gb_step(b->gb) == 4u);
    bench_free(b);
}

/* A request that comes during the pause ends it, as it ends any HALT
 * (sm83_cpu.c:1642-1650), and what was left of the pause is gone. */
static void test_request_ends_pause(gbt_ctx *t)
{
    bench *b = bench_new();
    uint64_t clocks;

    lcd_off(b);
    b->gb->ie = 0x04u;
    GBT_CHECK(t, run_to(b, STOP_AT) != 0u);
    gb_step(b->gb);
    GBT_CHECK(t, b->gb->cpu.halted);
    for (clocks = 0; clocks < 1000u;)
        clocks += gb_step(b->gb);
    GBT_CHECK(t, b->gb->cpu.halted && b->gb->cgb.pause != 0u);
    b->gb->iflag = 0x04u;
    gb_step(b->gb);
    gb_step(b->gb);
    GBT_CHECK(t, !b->gb->cpu.halted);
    GBT_CHECK(t, b->gb->cgb.pause == 0u && !b->gb->cgb.switching);
    GBT_CHECK(t, b->gb->cgb.double_speed);
    bench_free(b);
}

/* A selected button held: STOP does not switch, and KEY1 stays armed
 * (sm83_cpu.c:392-393, `speed_switch = ... && !exit_by_joyp`). */
static void test_button_held(gbt_ctx *t)
{
    bench *b = bench_new();

    lcd_off(b);
    gb_bus_write(b->gb, 0xFF00u, 0x10u); /* the buttons' row */
    gb_set_joypad(b->gb, GB_BUTTON_A);
    GBT_CHECK(t, run_to(b, STOP_AT) != 0u);
    gb_step(b->gb);
    gb_step(b->gb);
    GBT_CHECK(t, !b->gb->cgb.double_speed && !b->gb->cgb.switching);
    GBT_CHECK(t, gb_bus_read(b->gb, KEY1) == 0x7Fu);
    bench_free(b);
}

/* In double speed everything the CPU clocks keeps its count of
 * M-cycles: DIV, and the OAM DMA's byte per M-cycle; the frame
 * sequencer follows the divider's bit 13, not 12, so it keeps its 512
 * Hz (timing.c:283-285; Pan Docs, "Speed switch"). */
static void test_cpu_clocked_units(gbt_ctx *t)
{
    bench *b = bench_new();
    gb_core_t *gb = b->gb;
    uint16_t counter;
    uint8_t dest, step;
    uint64_t clocks = 0;
    unsigned events = 0;

    lcd_off(b);
    GBT_CHECK(t, run_to(b, STOP_AT + 2u) != 0u);
    counter = gb->timer.counter;
    gb_step(gb);
    GBT_CHECK(t, (uint16_t)(gb->timer.counter - counter) == 4u);

    gb_bus_write(gb, 0xFF46u, 0xC1u);
    gb_step(gb);
    gb_step(gb);
    gb_step(gb);
    gb_bus_sync(gb);
    dest = gb->dma.dest;
    clocks = gb_step(gb) + gb_step(gb) + gb_step(gb);
    gb_bus_sync(gb);
    GBT_CHECK(t, clocks == 6u);
    GBT_CHECK(t, (uint8_t)(gb->dma.dest - dest) == 3u);

    gb_bus_write(gb, 0xFF26u, 0x80u);
    step = gb->apu.div_divider;
    for (clocks = 0; clocks < 4194304u / 8u;) {
        clocks += gb_step(gb);
        if (gb->apu.div_divider != step) {
            step = gb->apu.div_divider;
            events++;
        }
    }
    GBT_CHECK(t, events == 64u);
    bench_free(b);
}

/* What each of the bus's paths takes a T-cycle for (bus.c: run_stretch,
 * run_owed, run_now, m_cycle_rest; ppu.c: dma_sync): in double speed
 * the PPU runs a dot per T-cycle whatever the instruction, a write to
 * one of its registers that lands inside its M-cycle included, with an
 * OAM DMA running and in mode 3, where the PPU catches the DMA up. */
static void test_dots_per_t_cycle(gbt_ctx *t)
{
    /* LD A,$C1; LDH (DMA),A; then LDH (SCX),A; LD (HL),A; LDH A,(STAT);
     * INC (HL) over and over. */
    static const uint8_t loop[] = {0x3E, 0xC1, 0xE0, 0x46, 0xE0, 0x43, 0x77,
                                   0xF0, 0x41, 0x34, 0xC3, 0x14, 0x01};
    bench *b = bench_new();
    gb_core_t *gb = b->gb;
    unsigned n, wrong = 0u, modes = 0u;

    memcpy(b->rom + 0x0110u, loop, sizeof loop);
    gb_load_rom(gb, b->rom, sizeof b->rom);
    gb_reset(gb);
    gb->ie = 0x04u; /* no pause: the LCD stays on */
    gb->iflag = 0x04u;
    GBT_CHECK(t, run_to(b, 0x0110u) != 0u);
    GBT_CHECK(t, gb->cgb.double_speed && !gb->cgb.switching);
    gb->cpu.h = 0xC0u;
    gb->cpu.l = 0x00u;
    for (n = 0; n < 4000u; n++) {
        uint32_t dot, now;
        unsigned clocks;

        if (n % 100u == 0u)
            gb->cpu.pc = 0x0110u; /* the DMA again */
        gb_bus_sync(gb);
        dot = gb_ppu_frame_dot(gb);
        clocks = gb_step(gb);
        gb_bus_sync(gb);
        now = gb_ppu_frame_dot(gb);
        wrong += (now + 70224u - dot) % 70224u != clocks;
        wrong += (gb->ticks & 1u) != 0u || gb->ppu.half_dot != 0u;
        wrong += gb->ppu_owed != 0u || gb->dma_owed != 0u;
        modes |= 1u << gb->ppu.mode;
    }
    GBT_CHECK(t, wrong == 0u);
    GBT_CHECK(t, modes == 0x0Fu);
    bench_free(b);
}

/* The PPU's T-cycles are held, not the CPU's: an OAM DMA keeps its
 * place in the CPU's M-cycle through a switch (timing.c:492 hands the
 * DMA every T-cycle before :508-515 hold the rest), to double speed
 * and back: the time owed before the speed changes is run at the old
 * speed, whose T-cycles the transfer was owed (cgb.c,
 * gb_cgb_switch_run). */
static void test_dma_keeps_cpu_phase(gbt_ctx *t)
{
    unsigned back;

    for (back = 0; back < 2u; back++) {
        bench *b = bench_new();
        gb_core_t *gb = b->gb;
        unsigned n, dest;
        uint8_t phase;

        lcd_off(b);
        gb->ie = 0x04u;
        gb->iflag = 0x04u;
        if (back)
            GBT_CHECK(t, run_to(b, 0x0150u) != 0u);
        GBT_CHECK(t, run_to(b, back ? 0x0154u : STOP_AT) != 0u);
        GBT_CHECK(t, gb->cgb.double_speed == back);
        gb_bus_write(gb, 0xFF46u, 0xC1u);
        gb_step(gb); /* STOP's one M-cycle starts the transfer */
        gb_bus_sync(gb);
        phase = gb->dma.phase;
        dest = gb->dma.dest;
        for (n = 0; n < 8u; n++) {
            gb_step(gb);
            gb_bus_sync(gb);
            GBT_CHECK(t, gb->dma.phase == phase);
        }
        GBT_CHECK(t, gb->cgb.double_speed == !back);
        GBT_CHECK(t, (uint8_t)(gb->dma.dest - dest) == 8u);
        bench_free(b);
    }
}

/* The pause is a HALT, which holds an OAM DMA where it is (GB_dma_run,
 * memory.c:1880): the transfer ends after the pause. */
static void test_pause_holds_dma(gbt_ctx *t)
{
    bench *b = bench_new();
    gb_core_t *gb = b->gb;
    uint8_t dest;
    unsigned n;

    lcd_off(b);
    GBT_CHECK(t, run_to(b, STOP_AT) != 0u);
    gb_bus_write(gb, 0xFF46u, 0xC1u);
    gb_step(gb);
    gb_bus_sync(gb);
    dest = gb->dma.dest;
    for (n = 0; n < 1000u; n++)
        gb_step(gb);
    gb_bus_sync(gb);
    GBT_CHECK(t, gb->cpu.halted && gb->dma.dest == dest);
    GBT_CHECK(t, gb_dma_active(gb));
    GBT_CHECK(t, run_to(b, STOP_AT + 2u) != 0u);
    GBT_CHECK(t, gb_dma_active(gb));
    gb->cpu.pc = 0x0200u; /* NOPs, clear of the second SWITCH */
    for (n = 0; n < 170u; n++)
        gb_step(gb);
    GBT_CHECK(t, !gb_dma_active(gb));
    bench_free(b);
}

/* Runs NOPs in double speed until the PPU's tick is `phase` modulo 8,
 * then the second SWITCH after `nops` more, with a request pending:
 * returns the clocks of the NOP that follows its STOP. */
static unsigned back_after(bench *b, unsigned phase, unsigned nops, int lcd)
{
    gb_core_t *gb = b->gb;
    unsigned n;

    gb->ie = 0x04u;
    gb->iflag = 0x04u;
    run_to(b, STOP_AT + 4u);
    for (n = 0; n < 8u && (gb->ppu_tick & 7u) != phase; n++)
        gb_step(gb);
    if (lcd) { /* off and on again here */
        gb_bus_write(gb, 0xFF40u, 0x00u);
        gb_bus_write(gb, 0xFF40u, 0x91u);
    }
    gb->iflag = 0x04u;
    gb->cpu.pc = (uint16_t)(0x0150u - nops);
    run_to(b, 0x0154u);
    gb_step(gb); /* STOP, one byte */
    return gb_step(gb);
}

/* Back to single speed with the LCD on, the CPU's M-cycles must start
 * where single speed's would, a multiple of 8 ticks from the tick the
 * LCD was turned on at: if they do not, the 8 MiHz side is held 2
 * T-cycles (sm83_cpu.c:412-417, double_speed_alignment, which counts
 * ticks while the LCD is on, timing.c:533-535, from 0 as LCDC turns it
 * on, memory.c:1528). The NOP after STOP is then 2 T-cycles long for
 * the core's clock, not 4. SWITCH's three instructions are 6 M-cycles
 * of 4 ticks, the last one's fetch included: 24 ticks. */
static void test_back_in_step_with_the_lcd(gbt_ctx *t)
{
    static const struct {
        uint8_t phase, nops, lcd, clocks;
    } cases[] = {
        {0u, 0u, 1u, 4u}, /* turned on 24 ticks before */
        {0u, 1u, 1u, 2u}, /* 28 */
        {4u, 0u, 1u, 4u}, /* the phase is the LCD's, not the core's */
        {4u, 1u, 1u, 2u}, {0u, 2u, 1u, 4u},
    };
    unsigned i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        bench *b = bench_new();

        GBT_CHECK(t, back_after(b, cases[i].phase, cases[i].nops, cases[i].lcd)
                         == cases[i].clocks);
        GBT_CHECK(t, !b->gb->cgb.double_speed && !b->gb->cgb.switching);
        bench_free(b);
    }
    {
        bench *b = bench_new(); /* the LCD off: nothing to be in step with */

        lcd_off(b);
        GBT_CHECK(t, back_after(b, 0u, 1u, 0) == 4u);
        bench_free(b);
    }
}

/* A dot runs on the first of its two ticks, and the second adds nothing
 * (ppu.c, gb_ppu_advance): a T-cycle in double speed is one tick. */
static void test_dot_on_its_first_tick(gbt_ctx *t)
{
    bench *b = bench_new();
    gb_core_t *gb = b->gb;
    uint32_t dot;

    gb_bus_sync(gb);
    dot = gb_ppu_frame_dot(gb);
    gb_ppu_advance(gb, 1u);
    GBT_CHECK(t, gb_ppu_frame_dot(gb) == dot + 1u);
    gb_ppu_advance(gb, 1u);
    GBT_CHECK(t, gb_ppu_frame_dot(gb) == dot + 1u);
    gb_ppu_advance(gb, 3u);
    GBT_CHECK(t, gb_ppu_frame_dot(gb) == dot + 3u);
    gb_ppu_advance(gb, 2u);
    GBT_CHECK(t, gb_ppu_frame_dot(gb) == dot + 4u);
    gb_ppu_advance(gb, 1u);
    GBT_CHECK(t, gb_ppu_frame_dot(gb) == dot + 4u);
    bench_free(b);
}

/* A general transfer holds the CPU 4 T-cycles a byte in double speed
 * and nothing after the last one; in single speed 2 a byte and 2 more
 * (GB_hdma_run, memory.c:1921-1979: `cycles = double ? 4 : 2`): a block
 * of 16 bytes is 2 + 32 + 2 clocks in single speed and (4 + 64) / 2 in
 * double speed, added to the instruction whose fetch it follows. */
static void test_general_transfer_time(gbt_ctx *t)
{
    unsigned speed;

    for (speed = 0; speed < 2u; speed++) {
        bench *b = bench_new();
        gb_core_t *gb = b->gb;

        lcd_off(b);
        if (speed)
            GBT_CHECK(t, run_to(b, STOP_AT + 2u) != 0u);
        gb_bus_write(gb, 0xFF51u, 0xC0u);
        gb_bus_write(gb, 0xFF52u, 0x00u);
        gb_bus_write(gb, 0xFF53u, 0x00u);
        gb_bus_write(gb, 0xFF54u, 0x00u);
        gb_bus_write(gb, 0xFF55u, 0x00u);
        /* after a NOP's 2 clocks, or LD A,n's 8 */
        GBT_CHECK(t, gb_step(gb) == (speed ? 2u + 34u : 8u + 36u));
        GBT_CHECK(t, gb_bus_read(gb, 0xFF55u) == 0xFFu);
        bench_free(b);
    }
}

/* Runs to the dot mode 3 draws its last pixel on: `drawing` is 2 for
 * that one dot (ppu.c, mode3_end). */
static void to_last_pixel(gb_core_t *gb)
{
    unsigned n;

    for (n = 0; n < GB_CLOCKS_PER_FRAME && gb->ppu.drawing != 2u; n++) {
        gb_ppu_advance(gb, GB_TICKS_PER_CLOCK);
        gb_ppu_unbatch(gb); /* dot by dot */
    }
}

/* The line as a CPU in double speed reads it (SameBoy display.c, the
 * cgb_double_speed cases): STAT keeps mode 3 and every lock for the dot
 * after the last pixel, where single speed already reads mode 0 with
 * OAM alone locked to reads (:2090-2103); the palettes open 3 dots
 * after that pixel, not 5 (:2113-2121); and OAM writes lock 2 dots into
 * a line, not from its start (:1767-1770). */
static void test_line_in_double_speed(gbt_ctx *t)
{
    const unsigned all = GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE
                         | GB_LOCK_VRAM_READ | GB_LOCK_VRAM_WRITE;
    unsigned speed;

    for (speed = 0; speed < 2u; speed++) {
        bench *b = bench_new();
        gb_core_t *gb = b->gb;
        unsigned n, open = 0u;

        gb_bus_sync(gb);
        gb->cgb.double_speed = (uint8_t)speed;
        gb_bus_write(gb, 0xFF68u, 0x01u); /* BCPS: white's $7F */
        to_last_pixel(gb);
        gb_ppu_advance(gb, 456u * GB_TICKS_PER_CLOCK);
        to_last_pixel(gb);
        GBT_CHECK(t, gb->ppu.drawing == 2u);
        GBT_CHECK(t, (gb_ppu_read(gb, 0x41u) & 3u) == (speed ? 3u : 0u));
        GBT_CHECK(t, gb_ppu_locks(gb) == (speed ? all : GB_LOCK_OAM_READ));
        GBT_CHECK(t, gb_ppu_hdma_starts(gb) == !speed);
        for (n = 0; n < 8u && open == 0u; n++) {
            if (gb_ppu_read(gb, 0x69u) != 0xFFu)
                open = n;
            gb_ppu_advance(gb, GB_TICKS_PER_CLOCK);
            if (n == 0u) {
                GBT_CHECK(t, (gb_ppu_read(gb, 0x41u) & 3u) == 0u);
                GBT_CHECK(t, gb_ppu_locks(gb) == 0u);
            }
        }
        GBT_CHECK(t, open == (speed ? 3u : 5u));
        while (gb->ppu.dot != 0u)
            gb_ppu_advance(gb, GB_TICKS_PER_CLOCK);
        for (n = 0; n < 3u; n++) {
            GBT_CHECK(t, (gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE)
                             == (speed && n < 2u ? 0u : GB_LOCK_OAM_WRITE));
            gb_ppu_advance(gb, GB_TICKS_PER_CLOCK);
        }
        bench_free(b);
    }
}

/* The first line after the LCD is turned on: in double speed its mode
 * 3 locks VRAM from its start, in single speed only once its fetcher
 * runs, 5 dots in (display.c:1698-1711). */
static void test_first_line_in_double_speed(gbt_ctx *t)
{
    unsigned speed;

    for (speed = 0; speed < 2u; speed++) {
        bench *b = bench_new();
        gb_core_t *gb = b->gb;
        unsigned n, vram = 0u;

        lcd_off(b);
        gb->cgb.double_speed = (uint8_t)speed;
        gb_ppu_write(gb, 0x40u, 0x91u);
        for (n = 0; n < 200u && gb->ppu.mode != 3u; n++)
            gb_ppu_advance(gb, GB_TICKS_PER_CLOCK);
        GBT_CHECK(t, gb->ppu.mode == 3u && gb->ppu.first_line);
        for (n = 0; n < 8u && !(gb_ppu_locks(gb) & GB_LOCK_VRAM_READ); n++) {
            gb_ppu_advance(gb, GB_TICKS_PER_CLOCK);
            vram++;
        }
        GBT_CHECK(t, vram == (speed ? 0u : 5u));
        GBT_CHECK(t, (gb_ppu_locks(gb) & GB_LOCK_VRAM_WRITE) != 0u);
        bench_free(b);
    }
}

/* 1 if the two cores hold the same state, as a save tells. */
static int same_state(gb_core_t *a, gb_core_t *b, uint8_t *sa, uint8_t *sb)
{
    size_t size = gb_state_size(a);

    return gb_save_state(a, sa, size) == GB_OK
           && gb_save_state(b, sb, size) == GB_OK && memcmp(sa, sb, size) == 0;
}

/* A state taken at any instruction of a switch, of its pause's start
 * and end, and in double speed, loaded into another core, runs on as
 * the first does: the speed, the T-cycles left to the change, those
 * held and the pause's are state (state_cgb.c). The times a state
 * holds in clocks are whole clocks there: the core's, the external
 * bus's last drive and the joypad's delay, with JOYP's rows switched
 * in double speed (phase-15.md, "Step 2 as built", 2). */
static void test_state_round_trip(gbt_ctx *t)
{
    /* LD A,$10; LDH (JOYP),A; LDH (LYC),A; LD A,$20; LDH (JOYP),A;
     * LD (HL),A; JR -14. */
    static const uint8_t joyp[] = {0x3E, 0x10, 0xE0, 0x00, 0xE0, 0x45, 0x3E,
                                   0x20, 0xE0, 0x00, 0x77, 0x18, 0xF2};
    bench *a = bench_new(), *b = bench_new();
    size_t size = gb_state_size(a->gb);
    uint8_t *sa = malloc(size), *sb = malloc(size);
    unsigned n, k, bad = 0u, odd = 0u, taken = 0u, delays = 0u;

    if (sa == NULL || sb == NULL)
        abort();
    memcpy(a->rom + 0x0110u, joyp, sizeof joyp);
    memcpy(b->rom + 0x0110u, joyp, sizeof joyp);
    gb_load_rom(a->gb, a->rom, sizeof a->rom);
    gb_load_rom(b->gb, b->rom, sizeof b->rom);
    gb_reset(a->gb);
    gb_reset(b->gb);
    a->gb->cpu.h = 0xA0u; /* the cartridge's RAM: the external bus */
    for (n = 0; n < 33100u; n++) {
        gb_step(a->gb);
        odd += (a->gb->joypad.delay | a->gb->ext_bus_tick | a->gb->ticks) & 1u;
        delays += a->gb->joypad.delay != 0u;
        if (n > 40u && n < 32760u && n % 4099u != 0u)
            continue;
        taken++;
        bad += gb_save_state(a->gb, sa, size) != GB_OK
               || gbt_scramble_core(b->gb, 0xA5u) != 1
               || gb_load_state(b->gb, sa, size) != GB_OK;
        bad += !same_state(a->gb, b->gb, sa, sb);
        bad += b->gb->joypad.delay != a->gb->joypad.delay
               || b->gb->cgb.switching != a->gb->cgb.switching;
        for (k = 0; k < 6u; k++)
            bad += gb_step(b->gb) != gb_step(a->gb);
        bad += !same_state(a->gb, b->gb, sa, sb);
        n += 6u;
    }
    GBT_CHECK(t, bad == 0u);
    GBT_CHECK(t, taken > 50u && delays > 0u);
    GBT_CHECK(t, odd == 0u);
    GBT_CHECK(t, a->gb->cgb.double_speed && a->gb->cpu.pc >= 0x0110u);
    free(sa);
    free(sb);
    bench_free(a);
    bench_free(b);
}

/* The switch's fields end a CGB's state but for the repeated frame's 3
 * bytes: the speed, the T-cycles to the
 * change, those held, the pause's 3 bytes and the LCD's phase. Each is
 * refused outside its range, and a change of speed pending in double
 * speed too (state_cgb.c, walk_speed). */
static void test_state_refused(gbt_ctx *t)
{
    static const struct {
        uint8_t at, value;
    } bad[] = {{7u, 2u}, {6u, 7u}, {5u, 6u}, {2u, 3u}, {1u, 8u}};
    bench *b = bench_new();
    size_t size = gb_state_size(b->gb);
    size_t end = size - 3u;
    uint8_t *state = malloc(size);
    unsigned i;

    if (state == NULL)
        abort();
    lcd_off(b);
    GBT_CHECK(t, run_to(b, STOP_AT) != 0u);
    gb_step(b->gb);
    GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK);
    GBT_CHECK(t, state[end - 7u] == 0u && state[end - 6u] == 6u);
    GBT_CHECK(t, state[end - 5u] == 5u && state[end - 4u] == 0x08u);
    GBT_CHECK(t, state[end - 3u] == 0x00u && state[end - 2u] == 0x02u);
    GBT_CHECK(t, gb_load_state(b->gb, state, size) == GB_OK);
    for (i = 0; i < GBT_COUNT(bad); i++) {
        uint8_t was = state[end - bad[i].at];

        state[end - bad[i].at] = bad[i].value;
        GBT_CHECK(t, gb_load_state(b->gb, state, size) != GB_OK);
        state[end - bad[i].at] = was;
    }
    state[end - 4u] = 0x09u; /* a pause of $20009 */
    GBT_CHECK(t, gb_load_state(b->gb, state, size) != GB_OK);
    state[end - 4u] = 0x08u;
    state[end - 7u] = 1u; /* double speed, a change of speed pending */
    GBT_CHECK(t, gb_load_state(b->gb, state, size) != GB_OK);
    state[end - 6u] = 0u;
    GBT_CHECK(t, gb_load_state(b->gb, state, size) == GB_OK);
    GBT_CHECK(t, b->gb->cgb.double_speed && b->gb->cgb.switching);
    free(state);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"key1", test_key1},
        {"pause", test_pause},
        {"pause_notes_the_mode", test_pause_notes_the_mode},
        {"no_pause_with_request", test_no_pause_with_request},
        {"request_ends_pause", test_request_ends_pause},
        {"button_held", test_button_held},
        {"cpu_clocked_units", test_cpu_clocked_units},
        {"dots_per_t_cycle", test_dots_per_t_cycle},
        {"dma_keeps_cpu_phase", test_dma_keeps_cpu_phase},
        {"pause_holds_dma", test_pause_holds_dma},
        {"back_in_step_with_the_lcd", test_back_in_step_with_the_lcd},
        {"dot_on_its_first_tick", test_dot_on_its_first_tick},
        {"general_transfer_time", test_general_transfer_time},
        {"line_in_double_speed", test_line_in_double_speed},
        {"first_line_in_double_speed", test_first_line_in_double_speed},
        {"state_round_trip", test_state_round_trip},
        {"state_refused", test_state_refused},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

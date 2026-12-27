/*
 * The joypad behind JOYP ($FF00): the post-boot value, the 2x4 matrix and
 * the interrupt on the visible lines (docs/research/phase-6.md, M1, M2, M4,
 * D1, D2), and the filter it passes (D16), through the public API.
 *
 * Each case runs a few instructions from $0100 with no boot ROM, sets the
 * buttons between gb_step() calls as a frontend does, and reads JOYP and
 * IF with gb_peek().
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE  0x8000u
#define IF_JOYPAD 0x10u

/* JOYP bits 5-4: 0 selects a row (Pan Docs, "Joypad Input"). */
#define SELECT_BOTH    0x00u
#define SELECT_DPAD    0x20u /* bit 4 clear: Right, Left, Up, Down */
#define SELECT_BUTTONS 0x10u /* bit 5 clear: A, B, Select, Start */
#define SELECT_NONE    0x30u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} bench;

/* code at $0100; $0060, the joypad vector, loops on itself. */
static bench *bench_new_model(gb_model model, const uint8_t *code, size_t len)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    b->rom[0x0060] = 0x18; /* JR -2 */
    b->rom[0x0061] = 0xFE;
    memcpy(b->rom + 0x0100, code, len);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
}

static bench *bench_new(const uint8_t *code, size_t len)
{
    return bench_new_model(GB_MODEL_DMG_B, code, len);
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static uint16_t pc_of(const bench *b)
{
    gb_cpu_regs regs;

    gb_get_cpu_regs(b->gb, &regs);
    return regs.pc;
}

static void steps(bench *b, unsigned n)
{
    while (n-- > 0u)
        gb_step(b->gb);
}

static uint8_t joyp(const bench *b)
{
    return gb_peek(b->gb, 0xFF00u);
}

static int joypad_requested(const bench *b)
{
    return (gb_peek(b->gb, 0xFF0Fu) & IF_JOYPAD) != 0u;
}

/* The instructions run before a request, or 99. */
static unsigned steps_to_request(bench *b)
{
    unsigned n = 0u;

    while (!joypad_requested(b) && n < 99u) {
        gb_step(b->gb);
        n++;
    }
    return n;
}

/* Writes select to JOYP, clears IF, then loops at $0107, past SameBoy's
 * selection switch delay (24 clocks at most; phase-6.md, M3). */
static bench *bench_select(uint8_t select)
{
    const uint8_t code[] = {
        0x3E, select, 0xE0, 0x00, /* LD A,select; LDH (JOYP),A */
        0xAF, 0xE0,   0x0F,       /* XOR A; LDH (IF),A */
        0x18, 0xFE,               /* JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    steps(b, 6u); /* 16 clocks after the write, then 2 JRs of 12 */
    return b;
}

/* The value JOYP reads with select written and pressed held. */
static uint8_t joyp_with(uint8_t select, uint8_t pressed)
{
    bench *b = bench_select(select);
    uint8_t value;

    gb_set_joypad(b->gb, pressed);
    steps(b, 2u);
    value = joyp(b);
    bench_free(b);
    return value;
}

/* --- JOYP ----------------------------------------------------------------- */

/* Both rows selected, nothing pressed, bits 7-6 read 1: $CF, as SameBoy's
 * reset leaves it (gb.c:1725) and the boot ROM never writes it
 * (gbmicrotest poweron_joy_000; docboy boot_regs_joypad; phase-6.md, M1). */
static void test_post_boot_value(gbt_ctx *t)
{
    const uint8_t code[] = {0x18, 0xFE};
    bench *b = bench_new(code, sizeof code);

    GBT_CHECK(t, joyp(b) == 0xCFu);
    steps(b, 4u);
    GBT_CHECK(t, joyp(b) == 0xCFu);
    bench_free(b);
}

/* Bits 3-0 read low where a button of a selected row is pressed: the
 * d-pad row maps Right, Left, Up, Down and the button row A, B, Select,
 * Start onto bits 0-3 (Pan Docs, "Joypad Input"; GBCTR, "Port P1"). Bits
 * 5-4 read back as written (SameBoy GB_update_joyp, joypad.c:85-134). */
static void test_each_row(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_with(SELECT_DPAD, 0u) == 0xEFu);
    GBT_CHECK(t,
              joyp_with(SELECT_DPAD, GB_BUTTON_RIGHT | GB_BUTTON_A) == 0xEEu);
    GBT_CHECK(t, joyp_with(SELECT_DPAD, GB_BUTTON_DOWN) == 0xE7u);
    GBT_CHECK(t,
              joyp_with(SELECT_DPAD, GB_BUTTON_LEFT | GB_BUTTON_UP) == 0xE9u);
    GBT_CHECK(t, joyp_with(SELECT_BUTTONS, 0u) == 0xDFu);
    GBT_CHECK(t, joyp_with(SELECT_BUTTONS, GB_BUTTON_RIGHT | GB_BUTTON_A)
                     == 0xDEu);
    GBT_CHECK(t, joyp_with(SELECT_BUTTONS, GB_BUTTON_START) == 0xD7u);
    GBT_CHECK(t, joyp_with(SELECT_BUTTONS, GB_BUTTON_B | GB_BUTTON_SELECT)
                     == 0xD9u);
}

/* With both rows selected a line is low if either row pulls it low
 * (SameBoy joypad.c:126-130, case 0; docboy read_keys()). */
static void test_both_rows(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_with(SELECT_BOTH, 0u) == 0xCFu);
    GBT_CHECK(t,
              joyp_with(SELECT_BOTH, GB_BUTTON_RIGHT | GB_BUTTON_B) == 0xCCu);
    GBT_CHECK(t,
              joyp_with(SELECT_BOTH, GB_BUTTON_UP | GB_BUTTON_SELECT) == 0xCBu);
    GBT_CHECK(t, joyp_with(SELECT_BOTH, 0xFFu) == 0xC0u);
}

/* With neither row selected nothing is wired: $F (SameBoy joypad.c:93-
 * 101, case 3, with no SGB). */
static void test_no_row(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_with(SELECT_NONE, 0u) == 0xFFu);
    GBT_CHECK(t, joyp_with(SELECT_NONE, 0xFFu) == 0xFFu);
}

/* Bits 3-0 are read-only: a write sets bits 5-4 only (Pan Docs). */
static void test_lines_read_only(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_with(0xC0u | SELECT_DPAD, 0u) == 0xEFu);
    GBT_CHECK(t, joyp_with(0x0Fu | SELECT_BUTTONS, GB_BUTTON_A) == 0xDEu);
}

/* gb_set_joypad() stores the buttons; they reach the lines at the next
 * clock the core runs, as SameBoy's GB_set_key_state() leaves them for
 * GB_joypad_run() (joypad.c:144-152, 200-206; timing.c:553; phase-6.md,
 * M4, D2). */
static void test_input_lands_at_next_clock(gbt_ctx *t)
{
    bench *b = bench_select(SELECT_BUTTONS);

    gb_set_joypad(b->gb, GB_BUTTON_A);
    GBT_CHECK(t, joyp(b) == 0xDFu);
    GBT_CHECK(t, !joypad_requested(b));
    gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xDEu);
    bench_free(b);
}

/* gb_reset() leaves $CF however JOYP was left, and does not drive the
 * lines from a button held across it: SameBoy's reset writes $CF
 * (gb.c:1725) and keeps the keys and inputs_changed, which sit in the
 * state it does not clear (gb.h:684-701, gb.c:1715). The held button
 * shows again when the selection changes, here by the program's own
 * JOYP write after the reset. */
static void test_reset_keeps_buttons_not_lines(gbt_ctx *t)
{
    bench *b = bench_select(SELECT_BUTTONS);

    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 2u);
    GBT_CHECK(t, joyp(b) == 0xDEu);
    gb_reset(b->gb);
    GBT_CHECK(t, joyp(b) == 0xCFu);
    steps(b, 4u); /* LD A,$10; LDH (JOYP),A; ... */
    GBT_CHECK(t, joyp(b) == 0xDEu);
    bench_free(b);
}

/* Neither row selected before the reset: $CF after it all the same. */
static void test_reset_selects_both_rows(gbt_ctx *t)
{
    bench *b = bench_select(SELECT_NONE);

    GBT_CHECK(t, joyp(b) == 0xFFu);
    gb_reset(b->gb);
    GBT_CHECK(t, joyp(b) == 0xCFu);
    bench_free(b);
}

/* --- The interrupt -------------------------------------------------------- */

/* IF bit 4 is set when a visible line goes from high to low (Pan Docs,
 * "INT $60"; SameBoy joypad.c:136-141). */
static void test_press_raises(gbt_ctx *t)
{
    bench *b = bench_select(SELECT_DPAD);

    GBT_CHECK(t, !joypad_requested(b));
    gb_set_joypad(b->gb, GB_BUTTON_LEFT);
    steps(b, 2u);
    GBT_CHECK(t, joyp(b) == 0xEDu);
    GBT_CHECK(t, joypad_requested(b));
    bench_free(b);
}

/* A release raises nothing: the edge is only high to low. */
static void test_release_raises_nothing(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x18, 0x06,       /* JR +6: wait at $0108 for the press */
        0xAF, 0xE0, 0x0F, /* $0102: XOR A; LDH (IF),A */
        0x18, 0xFE,       /* JR -2 */
        0x00, 0x18, 0xF8, /* $0107: NOP; $0108: JR -8, to $0102 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 6u); /* the press lands, then IF is cleared */
    GBT_CHECK(t, pc_of(b) == 0x0105u);
    GBT_CHECK(t, joyp(b) == 0xCEu);
    GBT_CHECK(t, !joypad_requested(b));
    gb_set_joypad(b->gb, 0u);
    steps(b, 2u);
    GBT_CHECK(t, joyp(b) == 0xCFu);
    GBT_CHECK(t, !joypad_requested(b));
    bench_free(b);
}

/* A button of an unselected row moves no visible line, so it raises
 * nothing (docboy joypad_buttons_dpad_interrupt). */
static void test_unselected_row_raises_nothing(gbt_ctx *t)
{
    bench *b = bench_select(SELECT_DPAD);

    gb_set_joypad(b->gb, GB_BUTTON_A | GB_BUTTON_START);
    steps(b, 2u);
    GBT_CHECK(t, joyp(b) == 0xEFu);
    GBT_CHECK(t, !joypad_requested(b));
    bench_free(b);
}

/* A second button on a line already low moves nothing either: the edge
 * is on the line, not on the button (phase-6.md, D1). */
static void test_line_already_low(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x18, 0x06,       /* JR +6 */
        0xAF, 0xE0, 0x0F, /* $0102: XOR A; LDH (IF),A */
        0x18, 0xFE,       /* JR -2 */
        0x00, 0x18, 0xF8, /* $0107: NOP; JR -8 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, GB_BUTTON_A); /* line 0, both rows selected */
    steps(b, 6u);
    GBT_CHECK(t, !joypad_requested(b));
    gb_set_joypad(b->gb, GB_BUTTON_A | GB_BUTTON_RIGHT); /* line 0 too */
    steps(b, 2u);
    GBT_CHECK(t, joyp(b) == 0xCEu);
    GBT_CHECK(t, !joypad_requested(b));
    bench_free(b);
}

/* A JOYP write that selects the row of a held button pulls its line low
 * and so raises the interrupt, with no button changing (SameBoy
 * GB_update_joyp() from the JOYP write, memory.c:1626; phase-6.md, M2). */
static void test_selection_write_raises(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, SELECT_DPAD,    0xE0, 0x00, /* LD A,$20; LDH (JOYP),A */
        0xAF, 0xE0,           0x0F,       /* XOR A; LDH (IF),A */
        0x06, 0x10,                       /* LD B,16 */
        0x05, 0x20,           0xFD,       /* DEC B; JR NZ,-3 */
        0x3E, SELECT_BUTTONS, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
        0x18, 0xFE,                       /* JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    steps(b, 4u);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 4u);
    GBT_CHECK(t, joyp(b) == 0xEFu);
    GBT_CHECK(t, !joypad_requested(b));
    while (pc_of(b) != 0x0110u)
        gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xDEu);
    GBT_CHECK(t, !joypad_requested(b)); /* one sample of four (D16) */
    gb_step(b->gb);
    GBT_CHECK(t, joypad_requested(b));
    bench_free(b);
}

/* A press made between two instructions reaches the lines during the next
 * one (SameBoy, GB_joypad_run; phase-6.md, M4) and is asked for as the
 * fourth M-cycle ends (D16), so the dispatch follows the fourth NOP. */
static void test_dispatch_after_four_m_cycles(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, IF_JOYPAD, 0xE0, 0xFF, /* LD A,$10; LDH (IE),A */
        0xAF, 0xE0,      0x0F,       /* XOR A; LDH (IF),A */
        0xFB,                        /* EI */
        0x00, 0x00,      0x00, 0x00, /* $0108: NOPs */
        0x00, 0x00,      0x18, 0xFE, /* JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    steps(b, 6u); /* through EI and the first NOP: IME is set */
    GBT_CHECK(t, pc_of(b) == 0x0109u);
    gb_set_joypad(b->gb, GB_BUTTON_START);
    steps(b, 3u);
    GBT_CHECK(t, pc_of(b) == 0x010Cu);
    GBT_CHECK(t, !joypad_requested(b));
    gb_step(b->gb);
    GBT_CHECK(t, pc_of(b) == 0x010Du);
    GBT_CHECK(t, joypad_requested(b));
    gb_step(b->gb); /* the dispatch */
    GBT_CHECK(t, pc_of(b) == 0x0060u);
    GBT_CHECK(t, !joypad_requested(b));
    bench_free(b);
}

/* The filter's clock runs in HALT, where the CPU samples IF 2 clocks into
 * the M-cycle (SameBoy GB_cpu_run, sm83_cpu.c:1625-1634): the request made
 * as the fourth halted M-cycle ends wakes it in the fifth. */
static void test_halted_wakes_in_fifth_m_cycle(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, IF_JOYPAD, 0xE0, 0xFF, /* LD A,$10; LDH (IE),A */
        0xAF, 0xE0,      0x0F,       /* XOR A; LDH (IF),A */
        0xFB,                        /* EI */
        0x76,                        /* $0108: HALT */
        0x18, 0xFE,                  /* JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    steps(b, 10u);
    GBT_CHECK(t, pc_of(b) == 0x0109u); /* halted */
    gb_set_joypad(b->gb, GB_BUTTON_DOWN);
    steps(b, 4u);
    GBT_CHECK(t, pc_of(b) == 0x0109u);
    GBT_CHECK(t, joypad_requested(b));
    gb_step(b->gb);
    GBT_CHECK(t, pc_of(b) == 0x0060u);
    bench_free(b);
}

/* With IME clear the request ends the HALT with no dispatch, and the
 * filter's clock has to run for it to come at all. */
static void test_halted_goes_on_with_ime_clear(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_B, GB_MODEL_CGB_E};
    const uint8_t code[] = {
        0xF3,                        /* DI */
        0x3E, IF_JOYPAD, 0xE0, 0xFF, /* LD A,$10; LDH (IE),A */
        0xAF, 0xE0,      0x0F,       /* XOR A; LDH (IF),A */
        0xE0, 0x00,                  /* LDH (JOYP),A: both rows */
        0x76,                        /* $010A: HALT */
        0x00, 0x18,      0xFE,       /* NOP; $010C: JR -2 */
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(models); i++) {
        bench *b = bench_new_model(models[i], code, sizeof code);

        steps(b, 10u);
        GBT_CHECK(t, pc_of(b) == 0x010Bu); /* halted */
        gb_set_joypad(b->gb, GB_BUTTON_DOWN);
        GBT_CHECK(t, steps_to_request(b) == 4u);
        GBT_CHECK(t, pc_of(b) == 0x010Bu);
        steps(b, 2u);
        GBT_CHECK(t, pc_of(b) == 0x010Cu);
        GBT_CHECK(t, joypad_requested(b));
        bench_free(b);
    }
}

/* --- The filter (phase-6.md, D16) ----------------------------------------
 *
 * Four flip-flops in a row sample "some line is low" once an M-cycle, and
 * IF bit 4 is set when the first and the last come to be both high
 * (msinger/dmg-schematics, BATU, ACEF, AGEM, APUG, ASOK). */

/* NOPs after code, run to `at`, the address after its last write. */
static bench *bench_nops(gb_model model, const uint8_t *code, size_t len,
                         uint8_t pressed, uint16_t at)
{
    bench *b = bench_new_model(model, code, len);

    gb_set_joypad(b->gb, pressed);
    while (pc_of(b) != at)
        gb_step(b->gb);
    return b;
}

/* A write that selects a held button's row, then NOPs: the write's own
 * M-cycle takes the first sample, so the third NOP makes the request, on
 * every model with a matrix (the SGB's three: test_icd.c). */
static void test_four_samples_on_every_model(gbt_ctx *t)
{
    static const gb_model models[] = {
        GB_MODEL_DMG_0, GB_MODEL_DMG_B, GB_MODEL_DMG_C, GB_MODEL_MGB,
        GB_MODEL_CGB_0, GB_MODEL_CGB_A, GB_MODEL_CGB_B, GB_MODEL_CGB_C,
        GB_MODEL_CGB_D, GB_MODEL_CGB_E, GB_MODEL_AGB_A,
    };
    const uint8_t code[] = {
        0x3E, SELECT_NONE,    0xE0, 0x00, /* LD A,$30; LDH (JOYP),A */
        0x06, 0x10,                       /* LD B,16 */
        0x05, 0x20,           0xFD,       /* DEC B; JR NZ,-3 */
        0xAF, 0xE0,           0x0F,       /* XOR A; LDH (IF),A */
        0x3E, SELECT_BUTTONS, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(models); i++) {
        bench *b =
            bench_nops(models[i], code, sizeof code, GB_BUTTON_A, 0x0110u);

        GBT_CHECK(t, joyp(b) == 0xDEu);
        GBT_CHECK(t, steps_to_request(b) == 3u);
        bench_free(b);
    }
}

/* In double speed the filter's clock is still the CPU's: as many NOPs. */
static void test_four_samples_in_double_speed(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, SELECT_NONE,    0xE0, 0x00, /* LD A,$30; LDH (JOYP),A */
        0x3E, 0x01,           0xE0, 0x4D, /* LD A,1; LDH (KEY1),A */
        0x10, 0x00,                       /* STOP */
        0xAF, 0xE0,           0x0F,       /* XOR A; LDH (IF),A */
        0x3E, SELECT_BUTTONS, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
    };
    bench *b = bench_new_model(GB_MODEL_CGB_E, code, sizeof code);

    b->rom[0x0143] = 0x80; /* a CGB cartridge */
    if (gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    while (pc_of(b) != 0x0111u)
        gb_step(b->gb);
    GBT_CHECK(t, (gb_peek(b->gb, 0xFF4Du) & 0x80u) != 0u);
    GBT_CHECK(t, joyp(b) == 0xDEu);
    GBT_CHECK(t, steps_to_request(b) == 3u);
    bench_free(b);
}

/* Through the pause of a speed switch, a HALT, the filter samples on: a
 * press inside it is asked for in four M-cycles, and the request ends the
 * pause. */
static void test_samples_during_speed_switch(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, IF_JOYPAD, 0xE0, 0xFF, /* LD A,$10; LDH (IE),A */
        0xAF, 0xE0,      0x0F,       /* XOR A; LDH (IF),A */
        0x3E, 0x01,      0xE0, 0x4D, /* LD A,1; LDH (KEY1),A */
        0x10, 0x00,                  /* STOP */
        0x00, 0x18,      0xFE,       /* $010D: NOP; $010E: JR -2 */
    };
    bench *b = bench_new_model(GB_MODEL_CGB_E, code, sizeof code);

    b->rom[0x0143] = 0x80; /* a CGB cartridge */
    if (gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    while (pc_of(b) != 0x010Du)
        gb_step(b->gb);
    steps(b, 100u);
    GBT_CHECK(t, pc_of(b) == 0x010Du); /* paused */
    GBT_CHECK(t, (gb_peek(b->gb, 0xFF4Du) & 0x80u) != 0u);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    GBT_CHECK(t, steps_to_request(b) == 4u);
    GBT_CHECK(t, pc_of(b) == 0x010Du);
    steps(b, 2u);
    GBT_CHECK(t, pc_of(b) == 0x010Eu);
    bench_free(b);
}

/* A line low for three samples asks for nothing, for four it does. */
static void test_short_pulse_ignored(gbt_ctx *t)
{
    unsigned n;

    for (n = 1u; n <= 5u; n++) {
        const uint8_t code[] = {0x00};
        bench *b = bench_new(code, sizeof code);

        steps(b, 4u);
        gb_set_joypad(b->gb, GB_BUTTON_A);
        steps(b, n);
        gb_set_joypad(b->gb, 0u);
        steps(b, 8u);
        GBT_CHECK(t, joypad_requested(b) == (n >= 4u));
        bench_free(b);
    }
}

/* A line that goes low while another is low asks for nothing: the filter
 * sees one signal, not four lines. */
static void test_second_line_raises_nothing(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x00, 0x00, 0x00, 0x00, /* NOPs: the first press is asked for */
        0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    };
    bench *b =
        bench_nops(GB_MODEL_DMG_B, code, sizeof code, GB_BUTTON_A, 0x0104u);

    GBT_CHECK(t, joypad_requested(b));
    steps(b, 2u);
    GBT_CHECK(t, !joypad_requested(b));
    gb_set_joypad(b->gb, GB_BUTTON_A | GB_BUTTON_B);
    steps(b, 8u);
    GBT_CHECK(t, joyp(b) == 0xCCu);
    GBT_CHECK(t, !joypad_requested(b));
    bench_free(b);
}

/* ASOK looks at the first and the last sample only: with the lines high
 * for one or two samples the last is still the old press's when the next
 * low one comes in, which makes a request at once; with three or more it
 * takes four again. */
static void test_gap_between_presses(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x00, 0x00, 0x00, 0x00, /* NOPs */
        0xAF, 0xE0, 0x0F,       /* XOR A; LDH (IF),A */
    };
    /* APUG to BATU: 1110 -> 1101, 1100 -> 1001, 1000 -> 0001. */
    static const unsigned want[] = {1u, 1u, 4u, 4u};
    unsigned gap;

    for (gap = 1u; gap <= GBT_COUNT(want); gap++) {
        bench *b =
            bench_nops(GB_MODEL_DMG_B, code, sizeof code, GB_BUTTON_A, 0x0107u);

        gb_set_joypad(b->gb, 0u);
        steps(b, gap);
        GBT_CHECK(t, !joypad_requested(b));
        gb_set_joypad(b->gb, GB_BUTTON_A);
        GBT_CHECK(t, steps_to_request(b) == want[gap - 1u]);
        bench_free(b);
    }
}

/* A selection switch that ends in M-cycles with no access is sampled when
 * it ends, not at the next access: 10 -> 30 lets A's line go 3 M-cycles
 * after the write, within ADD SP,0's last two, so three high samples come
 * before the write that selects the buttons again, and that takes four
 * (above). Seen at the next fetch they would be one, and it would take
 * one. */
static void test_switch_ends_between_accesses(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x21, 0x00,           0xFF,       /* LD HL,$FF00 */
        0x16, SELECT_BUTTONS,             /* LD D,$10 */
        0x72,                             /* LD (HL),D */
        0x00, 0x00,           0x00, 0x00, /* NOPs */
        0xAF, 0xE0,           0x0F,       /* XOR A; LDH (IF),A */
        0x3E, SELECT_NONE,    0xE0, 0x00, /* LD A,$30; LDH (JOYP),A */
        0xE8, 0x00,                       /* ADD SP,0 */
        0x72,                             /* LD (HL),D */
    };
    bench *b =
        bench_nops(GB_MODEL_DMG_B, code, sizeof code, GB_BUTTON_A, 0x0114u);

    GBT_CHECK(t, joyp(b) == 0xDEu);
    GBT_CHECK(t, steps_to_request(b) == 3u);
    bench_free(b);
}

/* A switch that ends as an M-cycle does lands after its sample, as a write
 * at the start of the next one would: on the MGB, whose P15 rises in 4
 * clocks, a line pulled low by one write and let go by another three
 * M-cycles later is low for four samples, and two later for three. */
static void test_switch_ends_with_m_cycle(gbt_ctx *t)
{
    unsigned nops;

    for (nops = 0u; nops <= 1u; nops++) {
        /* clang-format off */
        const uint8_t code[] = {
            0x21, 0x00, 0xFF,         /* LD HL,$FF00 */
            0x3E, SELECT_BUTTONS,     /* LD A,$10 */
            0x16, SELECT_NONE,        /* LD D,$30 */
            0x72,                     /* LD (HL),D: no row, */
            0x00, 0x00, 0x00, 0x00,   /* NOPs: once P14 is up */
            0x00, 0x00,
            0x5F, 0xAF, 0xE0, 0x0F,   /* LD E,A; XOR A; LDH (IF),A */
            0x7B, 0x77,               /* LD A,E; LD (HL),A */
            nops ? 0x00 : 0x72, 0x72, /* NOP or LD (HL),D; LD (HL),D */
        };
        /* clang-format on */
        bench *b = bench_nops(GB_MODEL_MGB, code, sizeof code, GB_BUTTON_A,
                              (uint16_t)(0x0100u + sizeof code));

        steps(b, 4u);
        GBT_CHECK(t, joyp(b) == 0xFFu);
        GBT_CHECK(t, joypad_requested(b) == (nops == 1u));
        bench_free(b);
    }
}

/* The filter runs on while a general purpose transfer holds the CPU: the
 * fetch it starts in lasts longer than four M-cycles. */
static void test_samples_during_gdma(gbt_ctx *t)
{
    const uint8_t code[] = {
        0xAF, 0xE0, 0x51, 0xE0, 0x52, /* XOR A; HDMA1, HDMA2: $0000 */
        0xE0, 0x53, 0xE0, 0x54,       /* HDMA3, HDMA4: $8000 */
        0xE0, 0x55,                   /* HDMA5: 16 bytes */
    };
    bench *b = bench_new_model(GB_MODEL_CGB_E, code, sizeof code);

    b->rom[0x0143] = 0x80; /* a CGB cartridge */
    if (gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    while (pc_of(b) != 0x010Bu)
        gb_step(b->gb);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    GBT_CHECK(t, steps_to_request(b) == 1u);
    bench_free(b);
}

/* A reset clears the four flip-flops: a button held across it, sent again,
 * takes four samples, where a full filter would never ask. */
static void test_reset_clears_filter(gbt_ctx *t)
{
    const uint8_t code[] = {0x00};
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 8u);
    GBT_CHECK(t, joypad_requested(b));
    gb_reset(b->gb);
    GBT_CHECK(t, !joypad_requested(b));
    gb_set_joypad(b->gb, GB_BUTTON_A);
    GBT_CHECK(t, steps_to_request(b) == 4u);
    bench_free(b);
}

/* What the filter holds is in a state: saved after n samples, it asks
 * after the other 4 - n. */
static void test_filter_in_state(gbt_ctx *t)
{
    const uint8_t code[] = {0x00};
    unsigned n;

    for (n = 0u; n <= 3u; n++) {
        bench *b = bench_new(code, sizeof code);
        size_t size = gb_state_size(b->gb);
        uint8_t *state = malloc(size);

        if (state == NULL)
            abort();
        steps(b, 4u);
        gb_set_joypad(b->gb, GB_BUTTON_A);
        steps(b, n);
        GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK);
        gb_reset(b->gb);
        GBT_CHECK(t, gb_load_state(b->gb, state, size) == GB_OK);
        GBT_CHECK(t, steps_to_request(b) == 4u - n);
        GBT_CHECK(t, joyp(b) == 0xCEu);
        free(state);
        bench_free(b);
    }
}

/* --- The selection switch delay (phase-6.md, M3, D1) --------------------
 *
 * SameBoy's DMG JOYP write (memory.c:1597-1625, joypad.c:223-231): a
 * write that stops selecting a row does not switch at once. For 24 clocks
 * if it stops selecting the d-pad (bit 4 set), 12 if only the buttons
 * (bit 5), the rows wired are those either selection picks, while bits
 * 5-4 read the new one; then the rows become the new selection. A write
 * that only starts selecting rows switches at once. SameBoy counts 48 and
 * 24 in 8 MiHz units, twice the DMG's clocks (timing.c:518-520). */

/* Holds pressed, settles on from, writes to and stops at the JR after it:
 * the write's own M-cycle has run, 4 clocks after it landed. Each
 * further step is a JR of 12 clocks. */
static bench *bench_switch(uint8_t from, uint8_t to, uint8_t pressed)
{
    const uint8_t code[] = {
        0x3E, from, 0xE0, 0x00, /* LD A,from; LDH (JOYP),A */
        0x06, 0x10,             /* LD B,16 */
        0x05, 0x20, 0xFD,       /* DEC B; JR NZ,-3 */
        0x3E, to,   0xE0, 0x00, /* LD A,to; LDH (JOYP),A */
        0x18, 0xFE,             /* $010D: JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, pressed);
    while (pc_of(b) != 0x010Du)
        gb_step(b->gb);
    return b;
}

/* JOYP read k JRs after the write in bench_switch(), 4 + 12k clocks. */
static uint8_t joyp_after(uint8_t from, uint8_t to, uint8_t pressed, unsigned k)
{
    bench *b = bench_switch(from, to, pressed);
    uint8_t value;

    steps(b, k);
    value = joyp(b);
    bench_free(b);
    return value;
}

/* Left pulls line 1 of the d-pad row and A line 0 of the button row. */
#define LEFT_A (GB_BUTTON_LEFT | GB_BUTTON_A)

/* Stopping the d-pad (00 -> 10): both rows for 24 clocks, lines $C, with
 * bits 5-4 already $10; then the buttons only, $E. */
static void test_switch_delay_dpad(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_BUTTONS, LEFT_A, 0u) == 0xDCu);
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_BUTTONS, LEFT_A, 1u) == 0xDCu);
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_BUTTONS, LEFT_A, 2u) == 0xDEu);
    /* 20 -> 30 stops the d-pad too: 24 clocks of the d-pad row. */
    GBT_CHECK(t, joyp_after(SELECT_DPAD, SELECT_NONE, LEFT_A, 1u) == 0xFDu);
    GBT_CHECK(t, joyp_after(SELECT_DPAD, SELECT_NONE, LEFT_A, 2u) == 0xFFu);
}

/* Stopping the buttons only (00 -> 20, 10 -> 30): 12 clocks. */
static void test_switch_delay_buttons(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_DPAD, LEFT_A, 0u) == 0xECu);
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_DPAD, LEFT_A, 1u) == 0xEDu);
    GBT_CHECK(t, joyp_after(SELECT_BUTTONS, SELECT_NONE, LEFT_A, 0u) == 0xFEu);
    GBT_CHECK(t, joyp_after(SELECT_BUTTONS, SELECT_NONE, LEFT_A, 1u) == 0xFFu);
}

/* The buttons' 12 clocks exactly: read with NOPs 4, 8 and 12 clocks after
 * 00 -> 20, the switch has landed at 12 and not at 8. */
static void test_switch_delay_buttons_end(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x06, 0x10,                    /* LD B,16: the post-boot 00 settles */
        0x05, 0x20,        0xFD,       /* DEC B; JR NZ,-3 */
        0x3E, SELECT_DPAD, 0xE0, 0x00, /* LD A,$20; LDH (JOYP),A */
        0x00, 0x00,                    /* $0109: NOPs */
        0x18, 0xFE,                    /* $010B: JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, LEFT_A);
    while (pc_of(b) != 0x0109u)
        gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xECu); /* 4 clocks */
    gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xECu); /* 8 */
    gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xEDu); /* 12 */
    bench_free(b);
}

/* Stopping both rows (00 -> 30) takes the d-pad's 24 clocks. */
static void test_switch_delay_both(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_NONE, LEFT_A, 1u) == 0xFCu);
    GBT_CHECK(t, joyp_after(SELECT_BOTH, SELECT_NONE, LEFT_A, 2u) == 0xFFu);
}

/* Only starting to select rows (30 -> 00, 30 -> 10) switches at once. */
static void test_switch_select_at_once(gbt_ctx *t)
{
    GBT_CHECK(t, joyp_after(SELECT_NONE, SELECT_BOTH, LEFT_A, 0u) == 0xCCu);
    GBT_CHECK(t, joyp_after(SELECT_NONE, SELECT_BUTTONS, LEFT_A, 0u) == 0xDEu);
}

/* Swapping rows (20 -> 10) stops the d-pad and starts the buttons: for 24
 * clocks both rows, so A's line goes low while Left's still is, and the
 * end of the delay only lets Left's go. Some line is low throughout, so
 * the filter sees no change and the write asks for nothing (D16), where
 * SameBoy, which looks at each line, makes a request. */
static void test_switch_swap_rows(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, SELECT_DPAD,    0xE0, 0x00, /* LD A,$20; LDH (JOYP),A */
        0x06, 0x10,                       /* LD B,16 */
        0x05, 0x20,           0xFD,       /* DEC B; JR NZ,-3 */
        0xAF, 0xE0,           0x0F,       /* XOR A; LDH (IF),A */
        0x3E, SELECT_BUTTONS, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
        0x18, 0xFE,                       /* $0110: JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, LEFT_A);
    while (pc_of(b) != 0x0110u)
        gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xDCu);
    steps(b, 1u);
    GBT_CHECK(t, joyp(b) == 0xDCu);
    steps(b, 1u);
    GBT_CHECK(t, joyp(b) == 0xDEu);
    steps(b, 4u);
    GBT_CHECK(t, !joypad_requested(b));
    bench_free(b);
}

/* The MGB's select lines rise sooner (docs/research/phase-12.md, M3, f;
 * SameBoy memory.c:1607-1616): 16 of SameBoy's 8 MiHz units, 8 clocks,
 * come off every delay, after the swap 20 -> 10 (its case $6) takes 56
 * instead of 48. So the d-pad's P14 rises in 16 clocks, in 20 when the
 * same write pulls P15 low, and the buttons' P15 in 4. JOYP is read
 * 4 + 4n clocks after the write landed, after n NOPs. */
static uint8_t joyp_mgb(uint8_t from, uint8_t to, unsigned nops)
{
    const uint8_t code[] = {
        0x3E, from, 0xE0, 0x00, /* LD A,from; LDH (JOYP),A */
        0x06, 0x10,             /* LD B,16 */
        0x05, 0x20, 0xFD,       /* DEC B; JR NZ,-3 */
        0x3E, to,   0xE0, 0x00, /* LD A,to; LDH (JOYP),A */
        0x00, 0x00, 0x00, 0x00, /* $010D: NOPs */
        0x00, 0x00, 0x18, 0xFE, /* JR -2 */
    };
    bench *b = bench_new_model(GB_MODEL_MGB, code, sizeof code);
    uint8_t value;

    gb_set_joypad(b->gb, LEFT_A);
    while (pc_of(b) != 0x010Du)
        gb_step(b->gb);
    steps(b, nops);
    value = joyp(b);
    bench_free(b);
    return value;
}

static void test_switch_delay_mgb(gbt_ctx *t)
{
    /* 00 -> 10, the d-pad's 16 clocks: both rows at 12, the buttons at
     * 16, where the DMG still has both (24). */
    GBT_CHECK(t, joyp_mgb(SELECT_BOTH, SELECT_BUTTONS, 2u) == 0xDCu);
    GBT_CHECK(t, joyp_mgb(SELECT_BOTH, SELECT_BUTTONS, 3u) == 0xDEu);
    /* 20 -> 30 and 00 -> 30: the same 16. */
    GBT_CHECK(t, joyp_mgb(SELECT_DPAD, SELECT_NONE, 2u) == 0xFDu);
    GBT_CHECK(t, joyp_mgb(SELECT_DPAD, SELECT_NONE, 3u) == 0xFFu);
    GBT_CHECK(t, joyp_mgb(SELECT_BOTH, SELECT_NONE, 2u) == 0xFCu);
    GBT_CHECK(t, joyp_mgb(SELECT_BOTH, SELECT_NONE, 3u) == 0xFFu);
    /* 20 -> 10, the swap: 20 clocks. */
    GBT_CHECK(t, joyp_mgb(SELECT_DPAD, SELECT_BUTTONS, 3u) == 0xDCu);
    GBT_CHECK(t, joyp_mgb(SELECT_DPAD, SELECT_BUTTONS, 4u) == 0xDEu);
    /* 00 -> 20 and 10 -> 30, the buttons' 4 clocks: landed by the first
     * read a program can make, where the DMG takes 12. 10 -> 20, the
     * other swap, is the buttons' too. */
    GBT_CHECK(t, joyp_mgb(SELECT_BOTH, SELECT_DPAD, 0u) == 0xEDu);
    GBT_CHECK(t, joyp_mgb(SELECT_BUTTONS, SELECT_NONE, 0u) == 0xFFu);
    GBT_CHECK(t, joyp_mgb(SELECT_BUTTONS, SELECT_DPAD, 0u) == 0xEDu);
    /* Only starting to select rows switches at once, as on the DMG. */
    GBT_CHECK(t, joyp_mgb(SELECT_NONE, SELECT_BUTTONS, 0u) == 0xDEu);
}

/* A write during the delay first lands the pending switch, then switches
 * from it (memory.c:1599-1601): 00 -> 30 -> 10 wires the buttons at once,
 * $E, where switching from the rows wired meanwhile (00) would read $C. */
static void test_switch_write_during_delay(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, SELECT_NONE,    0xE0, 0x00, /* LD A,$30; LDH (JOYP),A */
        0x3E, SELECT_BUTTONS, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A */
        0x18, 0xFE,                       /* $0108: JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, LEFT_A);
    while (pc_of(b) != 0x0108u)
        gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xDEu);
    bench_free(b);
}

/* A switch started during a longer one keeps what is left of the longer
 * (memory.c:1617, MAX): 00 -> 10 waits 24 clocks for P14; 10 -> 30, 8
 * clocks later, would wait 12 for P15 but keeps the 16 left, so 12 clocks
 * on the buttons are still wired, $E, and 16 clocks on none is, $F. */
static void test_switch_keeps_longer(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x21, 0x00,           0xFF, /* LD HL,$FF00 */
        0x3E, SELECT_BUTTONS,       /* LD A,$10 */
        0x16, SELECT_NONE,          /* LD D,$30 */
        0xE0, 0x00,                 /* LDH (JOYP),A */
        0x72,                       /* LD (HL),D: 8 clocks later */
        0x00, 0x00,           0x00, /* $010A: NOPs */
        0x18, 0xFE,                 /* JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, LEFT_A);
    while (pc_of(b) != 0x010Au)
        gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xFEu); /* 4 clocks after the second write */
    steps(b, 2u);
    GBT_CHECK(t, joyp(b) == 0xFEu); /* 12 */
    gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xFFu); /* 16 */
    bench_free(b);
}

/* A write compares with the rows wired, not with what bits 5-4 read
 * (memory.c:1597): during 00 -> 30, writing 00, the rows wired meanwhile,
 * does nothing, so the switch to 30 still lands. */
static void test_switch_write_wired_ignored(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, SELECT_NONE, 0xE0, 0x00, /* LD A,$30; LDH (JOYP),A */
        0x3E, SELECT_BOTH, 0xE0, 0x00, /* LD A,$00; LDH (JOYP),A */
        0x18, 0xFE,                    /* $0108: JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, LEFT_A);
    while (pc_of(b) != 0x0108u)
        gb_step(b->gb);
    gb_step(b->gb);
    GBT_CHECK(t, joyp(b) == 0xFFu);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"post_boot_value", test_post_boot_value},
        {"each_row", test_each_row},
        {"both_rows", test_both_rows},
        {"no_row", test_no_row},
        {"lines_read_only", test_lines_read_only},
        {"input_lands_at_next_clock", test_input_lands_at_next_clock},
        {"reset_keeps_buttons_not_lines", test_reset_keeps_buttons_not_lines},
        {"reset_selects_both_rows", test_reset_selects_both_rows},
        {"press_raises", test_press_raises},
        {"release_raises_nothing", test_release_raises_nothing},
        {"unselected_row_raises_nothing", test_unselected_row_raises_nothing},
        {"line_already_low", test_line_already_low},
        {"selection_write_raises", test_selection_write_raises},
        {"dispatch_after_four_m_cycles", test_dispatch_after_four_m_cycles},
        {"halted_wakes_in_fifth_m_cycle", test_halted_wakes_in_fifth_m_cycle},
        {"halted_goes_on_with_ime_clear", test_halted_goes_on_with_ime_clear},
        {"four_samples_on_every_model", test_four_samples_on_every_model},
        {"four_samples_in_double_speed", test_four_samples_in_double_speed},
        {"samples_during_speed_switch", test_samples_during_speed_switch},
        {"short_pulse_ignored", test_short_pulse_ignored},
        {"second_line_raises_nothing", test_second_line_raises_nothing},
        {"gap_between_presses", test_gap_between_presses},
        {"switch_ends_between_accesses", test_switch_ends_between_accesses},
        {"switch_ends_with_m_cycle", test_switch_ends_with_m_cycle},
        {"samples_during_gdma", test_samples_during_gdma},
        {"reset_clears_filter", test_reset_clears_filter},
        {"filter_in_state", test_filter_in_state},
        {"switch_delay_dpad", test_switch_delay_dpad},
        {"switch_delay_buttons", test_switch_delay_buttons},
        {"switch_delay_buttons_end", test_switch_delay_buttons_end},
        {"switch_delay_both", test_switch_delay_both},
        {"switch_select_at_once", test_switch_select_at_once},
        {"switch_swap_rows", test_switch_swap_rows},
        {"switch_delay_mgb", test_switch_delay_mgb},
        {"switch_write_during_delay", test_switch_write_during_delay},
        {"switch_keeps_longer", test_switch_keeps_longer},
        {"switch_write_wired_ignored", test_switch_write_wired_ignored},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}

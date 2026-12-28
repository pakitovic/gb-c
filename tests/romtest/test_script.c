/*
 * Unit tests for the benches' input script (tools/common/script.c;
 * docs/research/phase-6.md, D7 and D12): parsing, the handoff origin, clock
 * inputs at the first boundary at or after their time, and opcode inputs
 * at the boundary right after the LD B,B or LD C,C that fires them, as
 * docboy's runner places them (tests/config/dmg.json, "inputs").
 */
#include "gbt.h"
#include "script.h"

#include "gb/gb.h"

#include <string.h>

static void test_parse(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "65536:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "ld-b-b:up:press"));
    GBT_CHECK(t, rt_script_add(&s, "ld-c-c:start:release"));
    GBT_CHECK(t, s.count == 3u);
    GBT_CHECK(t, s.inputs[0].trigger == RT_TRIGGER_CLOCK);
    GBT_CHECK(t, s.inputs[0].clock == 65536u);
    GBT_CHECK(t, s.inputs[0].button == 4u && s.inputs[0].press == 1u);
    GBT_CHECK(t, s.inputs[1].trigger == RT_TRIGGER_LD_B_B);
    GBT_CHECK(t, s.inputs[1].button == 2u);
    GBT_CHECK(t, s.inputs[2].trigger == RT_TRIGGER_LD_C_C);
    GBT_CHECK(t, s.inputs[2].button == 7u && s.inputs[2].press == 0u);

    /* Malformed inputs are refused and leave the script alone. */
    GBT_CHECK(t, !rt_script_add(&s, ""));
    GBT_CHECK(t, !rt_script_add(&s, "0:a"));
    GBT_CHECK(t, !rt_script_add(&s, "0:a:press:"));
    GBT_CHECK(t, !rt_script_add(&s, ":a:press"));
    GBT_CHECK(t, !rt_script_add(&s, "-4:a:press"));
    GBT_CHECK(t, !rt_script_add(&s, "4x:a:press"));
    GBT_CHECK(t, !rt_script_add(&s, "ld-d-d:a:press"));
    GBT_CHECK(t, !rt_script_add(&s, "0:x:press"));
    GBT_CHECK(t, !rt_script_add(&s, "0:A:press"));
    GBT_CHECK(t, !rt_script_add(&s, "0:a:pressed"));
    GBT_CHECK(t, !rt_script_add(&s, "0:a:pressedx"));
    GBT_CHECK(t, !rt_script_add(&s, "0:selectxx:press"));
    GBT_CHECK(t, !rt_script_add(&s, "99999999999999999999999:a:press"));
    GBT_CHECK(t, s.count == 3u);

    /* The longest fields that fit: a 7-letter action, a 6-letter button,
     * the largest clock. */
    GBT_CHECK(t, rt_script_add(&s, "18446744073709551615:select:release"));
    GBT_CHECK(t, s.inputs[3].clock == UINT64_MAX);
    GBT_CHECK(t, s.inputs[3].button == 6u && s.inputs[3].press == 0u);
}

static void test_full(gbt_ctx *t)
{
    static rt_script s;
    unsigned i;

    rt_script_init(&s);
    for (i = 0; i < RT_SCRIPT_MAX; i++)
        GBT_CHECK(t, rt_script_add(&s, "0:a:press"));
    GBT_CHECK(t, !rt_script_add(&s, "0:a:press"));
}

/* The buttons are GB_BUTTON_* bits. */
static void test_button_bits(gbt_ctx *t)
{
    static const char *const specs[8] = {
        "0:right:press", "0:left:press", "0:up:press",     "0:down:press",
        "0:a:press",     "0:b:press",    "0:select:press", "0:start:press"};
    static const uint8_t bits[8] = {
        GB_BUTTON_RIGHT, GB_BUTTON_LEFT, GB_BUTTON_UP,     GB_BUTTON_DOWN,
        GB_BUTTON_A,     GB_BUTTON_B,    GB_BUTTON_SELECT, GB_BUTTON_START};
    static rt_script s;
    unsigned i;

    for (i = 0; i < 8u; i++) {
        rt_script_init(&s);
        GBT_CHECK(t, rt_script_add(&s, specs[i]));
        GBT_CHECK(t, rt_script_boundary(&s, 0x0100u, 0u));
        GBT_CHECK(t, s.pressed == bits[i]);
    }
}

/* Clock inputs count from the handoff boundary and land at the first
 * boundary at or after their time, in script order. */
static void test_clock_inputs(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "0:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "4:a:release"));
    GBT_CHECK(t, rt_script_add(&s, "100:right:press"));
    GBT_CHECK(t, rt_script_add(&s, "100:b:press"));

    /* The boot ROM: no boundary has PC at $0100, nothing lands. */
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0000u, 0u));
    GBT_CHECK(t, !rt_script_boundary(&s, 0x00FEu, 5000u));
    GBT_CHECK(t, !s.handed_off && s.pressed == 0u);

    /* The handoff, at clock 1000: the input at 0 lands there. */
    GBT_CHECK(t, rt_script_boundary(&s, 0x0100u, 1000u));
    GBT_CHECK(t, s.handed_off && s.origin == 1000u);
    GBT_CHECK(t, s.pressed == GB_BUTTON_A);

    /* Clock 1003 is 3 after the handoff: the release at 4 waits. */
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0101u, 1003u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_A);
    /* The next boundary is 12 clocks later: past 4, the release lands. */
    GBT_CHECK(t, rt_script_boundary(&s, 0x0102u, 1012u));
    GBT_CHECK(t, s.pressed == 0u);

    /* Two inputs due at the same boundary land together. PC back at
     * $0100 later is not a second handoff. */
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0100u, 1099u));
    GBT_CHECK(t, rt_script_boundary(&s, 0x0103u, 1100u));
    GBT_CHECK(t, s.pressed == (GB_BUTTON_RIGHT | GB_BUTTON_B));
    GBT_CHECK(t, s.origin == 1000u);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0104u, 2000u));
}

/* An input lands once: out of time order, an earlier release is not undone
 * by a press already landed. */
static void test_out_of_order(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "100:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "4:a:release"));
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0100u, 0u));
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0101u, 8u)); /* release: no-op */
    GBT_CHECK(t, rt_script_boundary(&s, 0x0102u, 100u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_A);
    /* Later boundaries leave A held: the release at 4 does not land again. */
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0103u, 104u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_A);
}

/* A press and a release of one button due at the same boundary land in
 * script order: the last one wins. */
static void test_same_boundary_order(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "4:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "4:a:release"));
    GBT_CHECK(t, rt_script_add(&s, "4:b:release"));
    GBT_CHECK(t, rt_script_add(&s, "4:b:press"));
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0100u, 0u));
    GBT_CHECK(t, rt_script_boundary(&s, 0x0101u, 8u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_B);
    GBT_CHECK(t, s.inputs[0].state == RT_INPUT_DONE);
    GBT_CHECK(t, s.inputs[1].state == RT_INPUT_DONE);
}

/* Opcode inputs land at the boundary after the LD B,B or LD C,C that
 * fires them, one input per executed opcode, never before the handoff. */
static void test_opcode_inputs(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "ld-b-b:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "ld-c-c:a:release"));
    GBT_CHECK(t, rt_script_add(&s, "ld-b-b:up:press"));

    /* An LD B,B in the boot ROM fires nothing. */
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0100u, 0u));
    GBT_CHECK(t, s.inputs[0].state == RT_INPUT_WAITING);

    /* Other opcodes, and time passing, fire nothing. */
    rt_script_fetched(&s, 0x00u);
    rt_script_fetched(&s, 0x41u);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0101u, 1000000u));

    /* LD C,C first: only the release waits on it; A is not held. */
    rt_script_fetched(&s, RT_OPCODE_LD_C_C);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0102u, 1000004u));
    GBT_CHECK(t, s.inputs[1].state == RT_INPUT_DONE);

    /* The first LD B,B fires the first input waiting on it, at the next
     * boundary only. */
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, s.pressed == 0u);
    GBT_CHECK(t, rt_script_boundary(&s, 0x0103u, 1000008u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_A);
    GBT_CHECK(t, s.inputs[2].state == RT_INPUT_WAITING);

    /* The second LD B,B fires the next one. */
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, rt_script_boundary(&s, 0x0104u, 1000012u));
    GBT_CHECK(t, s.pressed == (GB_BUTTON_A | GB_BUTTON_UP));

    /* Nothing left to fire. */
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0105u, 1000016u));
}

/* A boundary between inputs skips the scan, but an input added late, an
 * input due earlier than the others, or one an opcode fired while a clock
 * input still waits all land at the boundary they are due at. */
static void test_pending_bookkeeping(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "1000:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "ld-b-b:up:press"));
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0100u, 0u));
    GBT_CHECK(t, s.next_due == 1000u);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0101u, 40u));

    /* Added after a scan, due before the input at 1000. */
    GBT_CHECK(t, rt_script_add(&s, "60:b:press"));
    GBT_CHECK(t, rt_script_boundary(&s, 0x0102u, 64u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_B);
    GBT_CHECK(t, s.next_due == 1000u);

    /* An LD B,B fires its input with the clock input still waiting. */
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, rt_script_boundary(&s, 0x0103u, 68u));
    GBT_CHECK(t, s.pressed == (GB_BUTTON_B | GB_BUTTON_UP));

    GBT_CHECK(t, !rt_script_boundary(&s, 0x0104u, 996u));
    GBT_CHECK(t, rt_script_boundary(&s, 0x0105u, 1000u));
    GBT_CHECK(t, s.pressed == (GB_BUTTON_A | GB_BUTTON_B | GB_BUTTON_UP));
    GBT_CHECK(t, s.next_due == UINT64_MAX);
}

/* An empty script never changes the buttons. */
/* The bench's host for the SGB models (script.h): the lines of the rows
 * JOYP selects, low where a button is held; all high with no row, the
 * first player's answer. Right is bit 0 of the d-pad's row and A of the
 * buttons'. */
static void test_host_lines(gbt_ctx *t)
{
    const uint8_t held = 0x01u | 0x80u | 0x20u; /* Right, Start, B */

    GBT_CHECK(t, rt_script_host_lines(held, 0xEFu) == 0x0Eu); /* d-pad */
    GBT_CHECK(t, rt_script_host_lines(held, 0xDFu) == 0x05u); /* buttons */
    GBT_CHECK(t, rt_script_host_lines(held, 0xCFu) == 0x04u); /* both */
    GBT_CHECK(t, rt_script_host_lines(held, 0xFFu) == 0x0Fu); /* none */
    GBT_CHECK(t, rt_script_host_lines(0x00u, 0xC0u) == 0x0Fu);
    GBT_CHECK(t, rt_script_host_lines(0xFFu, 0x00u) == 0x00u);
}

static void test_empty(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0100u, 0u));
    rt_script_fetched(&s, RT_OPCODE_LD_B_B);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0101u, 4u));
    GBT_CHECK(t, s.pressed == 0u);
}

/* A run from a save state (rt_script_resume()): the inputs due by the
 * state's clock all land at its first boundary, in order, so the buttons
 * end as in the run the state came from; the later ones land on time. */
static void test_resume(gbt_ctx *t)
{
    static rt_script s;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add(&s, "10:a:press"));
    GBT_CHECK(t, rt_script_add(&s, "20:b:press"));
    GBT_CHECK(t, rt_script_add(&s, "30:a:release"));
    GBT_CHECK(t, rt_script_add(&s, "500:b:release"));
    rt_script_resume(&s, 0u);
    GBT_CHECK(t, rt_script_boundary(&s, 0x0150u, 400u));
    GBT_CHECK(t, s.pressed == GB_BUTTON_B);
    GBT_CHECK(t, !rt_script_boundary(&s, 0x0151u, 499u));
    GBT_CHECK(t, rt_script_boundary(&s, 0x0152u, 500u));
    GBT_CHECK(t, s.pressed == 0u);
}

/* The lines of a plan (rt_script_add_presses()): frames of 70,224 clocks,
 * the last one included, and a release HOLD frames after each press. */
static void test_presses(gbt_ctx *t)
{
    static rt_script s;
    unsigned i;

    rt_script_init(&s);
    GBT_CHECK(t, rt_script_add_presses(&s, "100 220 60 a 5\n"));
    GBT_CHECK(t, s.count == 6u);
    for (i = 0; i < 3u; i++) {
        const rt_input *in = &s.inputs[2u * i];

        GBT_CHECK(t, in[0].button == 4u && in[0].press == 1u);
        GBT_CHECK(t, in[0].clock == (100u + 60u * i) * UINT64_C(70224));
        GBT_CHECK(t, in[1].button == 4u && in[1].press == 0u);
        GBT_CHECK(t, in[1].clock == (105u + 60u * i) * UINT64_C(70224));
    }
    GBT_CHECK(t, rt_script_add_presses(&s, "7 7 1 start 1"));
    GBT_CHECK(t, s.count == 8u && s.inputs[6].button == 7u);

    GBT_CHECK(t, !rt_script_add_presses(&s, ""));
    GBT_CHECK(t, !rt_script_add_presses(&s, "1 1 1 a"));
    GBT_CHECK(t, !rt_script_add_presses(&s, "1 1 1 a 1 1"));
    GBT_CHECK(t, !rt_script_add_presses(&s, "2 1 1 a 1"));
    GBT_CHECK(t, !rt_script_add_presses(&s, "1 1 0 a 1"));
    GBT_CHECK(t, !rt_script_add_presses(&s, "1 1 1 a 0"));
    GBT_CHECK(t, !rt_script_add_presses(&s, "1 1 1 x 1"));
    GBT_CHECK(t, s.count == 8u);
    GBT_CHECK(t, !rt_script_add_presses(&s, "1 999 1 a 1")); /* full */
}

int main(void)
{
    static const gbt_case cases[] = {
        {"parse", test_parse},
        {"full", test_full},
        {"button_bits", test_button_bits},
        {"clock_inputs", test_clock_inputs},
        {"same_boundary_order", test_same_boundary_order},
        {"out_of_order", test_out_of_order},
        {"opcode_inputs", test_opcode_inputs},
        {"pending_bookkeeping", test_pending_bookkeeping},
        {"host_lines", test_host_lines},
        {"empty", test_empty},
        {"resume", test_resume},
        {"presses", test_presses},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}

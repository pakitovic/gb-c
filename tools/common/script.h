/*
 * script.h - the input script of the test benches (docs/research/phase-6.md,
 * D7 and D12): button presses and releases fed to a core at instruction
 * boundaries, the same way to gb-c (gb-romtest, tools/sameboy-compare) and
 * to SameBoy (tools/sameboy-compare).
 *
 * An input is written WHEN:BUTTON:ACTION, with the fields of docboy's
 * test runner (tests/config/dmg.json, "inputs"):
 *
 *   WHEN    a clock count from the $0100 handoff (docboy's trigger_at_tick
 *           with no boot ROM), or ld-b-b / ld-c-c: right after the next
 *           LD B,B ($40) or LD C,C ($49) executed after the handoff
 *           (docboy's trigger_at_instruction)
 *   BUTTON  right, left, up, down, a, b, select or start
 *   ACTION  press or release
 *
 * A clock input lands at the first instruction boundary at or after its
 * time, the granularity of gb_step() on gb-c and of GB_run() on SameBoy,
 * so both cores get the same script (D7). An opcode input lands at the
 * boundary right after the instruction that fired it; each executed
 * trigger opcode fires the first input still waiting on it, so a script
 * can wait for the next LD B,B more than once. Inputs due at the same
 * boundary are applied together, in script order, where docboy's runner
 * applies one per M-cycle (tests/testutils/testutils/runners.h): no listed
 * test reads JOYP between two such inputs.
 *
 * The handoff is the first boundary where the CPU is about to fetch from
 * $0100: the boot ROM's code lies in $0000-$00FF and ends by unmapping
 * itself from $00FE, so no earlier boundary has PC at $0100; without a
 * boot ROM it is the first boundary. Before it no input lands.
 *
 * Pure code: no core, no file. The script lives in the bench, never in
 * the core, so the core does not see what the bench watches (anti-hack
 * rule 3; D12). Buttons are numbered as GB_BUTTON_* bits (gb/gb.h) and as
 * SameBoy's GB_key_t (Core/joypad.h): right, left, up, down, A, B, select,
 * start.
 */
#ifndef GB_BENCH_SCRIPT_H
#define GB_BENCH_SCRIPT_H

#include <stddef.h>
#include <stdint.h>

/* Inputs in one script: docboy's longest is tellinglys' 16; playing a
 * commercial ROM past its title screen takes a few hundred
 * (docs/research/phase-7.md, D25). */
#define RT_SCRIPT_MAX 512u

#define RT_SCRIPT_HANDOFF_PC 0x0100u

/* The clocks a frame of rt_script_add_presses() lasts: those of a screen. */
#define RT_SCRIPT_FRAME 70224u

/* The trigger opcodes. RT_OPCODE_LD_B_B repeats detect.h's definition
 * token for token (C17 6.10.3p2 allows it): this header must not include
 * detect.h, which includes gb/gb.h, whose names clash with SameBoy's in
 * tools/sameboy-compare. */
#define RT_OPCODE_LD_B_B 0x40u
#define RT_OPCODE_LD_C_C 0x49u

typedef enum rt_trigger {
    RT_TRIGGER_CLOCK,
    RT_TRIGGER_LD_B_B,
    RT_TRIGGER_LD_C_C
} rt_trigger;

typedef enum rt_input_state {
    RT_INPUT_WAITING,
    RT_INPUT_FIRED, /* its opcode executed: lands at the next boundary */
    RT_INPUT_DONE
} rt_input_state;

typedef struct rt_input {
    uint64_t clock; /* RT_TRIGGER_CLOCK: clocks from the handoff */
    rt_trigger trigger;
    uint8_t button; /* 0-7, the bit of GB_BUTTON_* */
    uint8_t press;  /* 1 press, 0 release */
    rt_input_state state;
} rt_input;

typedef struct rt_script {
    rt_input inputs[RT_SCRIPT_MAX];
    size_t count;
    int handed_off;
    uint64_t origin; /* the core's clock count at the handoff boundary */
    uint8_t pressed; /* buttons held, one GB_BUTTON_* bit each */
    /* Bookkeeping that keeps a boundary O(1) between inputs: the earliest
     * clock a waiting clock input is due at (from the handoff), and
     * whether the inputs must be scanned anyway (one was added or fired
     * since the last scan). */
    uint64_t next_due;
    int rescan;
} rt_script;

void rt_script_init(rt_script *s);

/* Parses one WHEN:BUTTON:ACTION input and appends it. Returns 1, or 0 if
 * the text is malformed or the script is full. */
int rt_script_add(rt_script *s, const char *text);

/* Appends the inputs of one line of a plan, what a player presses in a game
 * (tests/dmg07/game.c, tests/printer/game.c):
 *
 *   FIRST LAST EVERY BUTTON HOLD
 *
 * "100 400 60 a 5" is A at frames 100, 160 and on up to 400, held for 5
 * frames. Returns 1, or 0 if the line is malformed or the script is full,
 * and then some of its inputs may be in. */
int rt_script_add_presses(rt_script *s, const char *line);

/* The SGB models' lines (docs/research/phase-13.md, D7, "Step 4 as
 * built"): an SGB has no matrix, its host drives P10-P13, and the bench is
 * a host with one controller. The lines a JOYP of joyp (its bits 5-4, the
 * rows selected) reads with the buttons of pressed held: those of the rows
 * selected, low where pressed, and all high with none selected, where the
 * Super Game Boy answers with the player's number, $F for the first (Pan
 * Docs, "MLT_REQ"; SameBoy GB_update_joyp, Core/joypad.c:93-134). The
 * bench gives them to gb-c (gb_icd_set_joyp) and to SameBoy
 * (GB_icd_set_joyp) at every instruction boundary of a run with a script,
 * so both cores see a selection answered one instruction late, the same
 * way. */
uint8_t rt_script_host_lines(uint8_t pressed, uint8_t joyp);

/* At an instruction boundary, before the core runs the next instruction:
 * pc is the address the CPU fetches next and clock the core's clock count
 * (any origin: the script counts from the handoff). Lands every input due
 * there. Returns 1 if the buttons held changed (s->pressed), else 0. */
int rt_script_boundary(rt_script *s, uint16_t pc, uint64_t clock);

/* A run that starts from a save state taken in a run of the same script
 * (gb-headless --state; docs/research/phase-11.md, D22): the handoff is
 * taken as done at origin, the clock it had in that run, and every input
 * waits as at the start. At the first boundary every clock input due by
 * then lands in script order: those that landed before the state was
 * taken land again, over the buttons the state already holds (D12), so
 * the buttons end as they were in that run and the core sees the same
 * lines. An opcode input waits for a trigger executed after the state. */
void rt_script_resume(rt_script *s, uint64_t origin);

/* The core fetched opcode (its instruction callback): an LD B,B or LD C,C
 * after the handoff fires the first input waiting on it. */
void rt_script_fetched(rt_script *s, uint8_t opcode);

#endif /* GB_BENCH_SCRIPT_H */

# Phase 6 research dossier — Joypad and STOP

This is the phase 6 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 6 code and reviewed by the maintainer first. It
lists the hardware mechanisms in scope, how SameBoy and docboy model them and
where they differ, the pitfalls gb-cycle hit, what SameBoy does on the gate
tests (measured, not assumed), the test lists, and the decisions proposed to
the maintainer (D-numbers, decision log at the end). It absorbs and replaces
the pre-research notes `docs/research/phase-6-notes.md` (2026-12-03), which
this change deletes; every note was checked against its source and is
either confirmed below or corrected.

**Status: reviewed, 2026-12-05.** D1–D8 were accepted at the review; Q1–Q6
were put to the maintainer one at a time and are decided (D9–D14).
Development can start with D6's first step. Closing (D6, fifth step,
2026-12-06): the held-out run, D15 and the closing review are recorded
below. **Phase 6 closed by the maintainer, 2026-12-06.** Amended on
2026-12-27: the interrupt's filter (D16).

Phase 6 adds the joypad behind `JOYP` (`$FF00`) and completes `STOP`: the
branches with a button held, the `DIV` reset, the counter frozen while
stopped and the wake-up. DMG only; gb-c is a DMG-B (`AGENTS.md`).

Metaphor: the joypad is a doorbell panel with two rows of four buttons and
one shared set of four wires to the CPU. `JOYP`'s bits 5–4 choose which rows
are wired up; the four wires read low where a wired button is pressed. The
interrupt is a chime on the wires, not on the buttons: it sounds when a wire
goes from high to low, whether a finger or a change of rows caused it. `STOP`
puts the house to sleep with the clocks stopped; a wire going low wakes it.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| Pan Docs | `gbdev/pandocs` `190746a8` (2026-12-03) | `Joypad_Input.md`, `Interrupt_Sources.md` ("INT $60"), `Reducing_Power_Consumption.md` ("Using the STOP Instruction", `stop_diagram`), `Timer_and_Divider_Registers.md`, `Timer_Obscure_Behaviour.md` |
| GBCTR | `8a7a0128` (as the notes) | `peripherals/p1.typ`; `STOP` is still `TODO` in `cpu/instruction-set.typ` |
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/joypad.c`, `Core/memory.c` (`JOYP` read `:647-653`, write `:1592-1626`, `GB_dma_run` `:1880-1882`), `Core/sm83_cpu.c` (`enter_stop_mode` `:357`, `leave_stop_mode` `:370`, `stop` `:385`, `GB_cpu_run` `:1606-1619`), `Core/timing.c` (`timers_run` `:297-303`, `GB_advance_cycles` `:553-558`), `Core/display.c` (`:221-232`, `:1593-1599`), `Core/gb.c` (`:1725`) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `src/docboy/docboy/joypad/joypad.cpp`, `stop/stopcontroller.cpp`, `cpu/cpu.cpp` (`stop_m0`), `tests/config/dmg.json`, `tests/testutils/testutils/runners.h` |
| docboy-test-suite | commit `e417e4e7cf1bf9f978b028a8f72204c7e1bfc5dd` | sources of the docboy ROMs (`source/dmg/...`, `inc/test.inc`) |
| little-things-gb | `pinobatch/little-things-gb`, `master` of 2026-12-05 | `tellinglys/src/main.z80` (pass rule); ROM and `tellinglys-dmg.png` from c-sp v7.0 |
| gbmicrotest | c-sp v7.0 | `poweron_joy_000.gb` (`$FF82` = `$01` pass) |
| gb-cycle | `fca4fb1f` | `docs/hardware/JOYPAD.md`, `INTERRUPTS.md`: lessons only (`AGENTS.md`, oracles) |

## Mechanisms in scope

### M1. `JOYP` and the matrix

- Bits 7–6 unused, read 1. Bits 5–4 select the buttons (bit 5) and the
  d-pad (bit 4), 0 = selected, read/write. Bits 3–0 read-only, active low
  (Pan Docs, GBCTR). With both rows selected a line reads low if either row
  pulls it low (SameBoy `GB_update_joyp()`, `joypad.c:126-130`, case 0;
  docboy `read_keys()`); with neither, `$F`.
- Power-on and post-boot value `$CF`: both rows selected, nothing pressed.
  SameBoy sets `$CF` at reset (`gb.c:1725`) and the boot ROM does not write
  `JOYP`; gbmicrotest `poweron_joy_000` and docboy `boot_regs_joypad` check
  it. gb-c reads `$FF` today (`docs/research/phase-3.md`, D5) and
  `gb_set_joypad()` is a no-op (`gb.c`).
- **Opposing directions.** SameBoy releases Right when Left is pressed and
  Down when Up is (`joypad.c:108-117`) unless `illegal_inputs_allowed`: a
  frontend policy against games that break, not hardware (its comment:
  "somewhat possible"). It stays out of the core (D3).

### M2. The joypad interrupt

- Pan Docs ("INT $60"): requested when any of bits 3–0 goes from high to
  low. SameBoy compares the visible nibble before and after every update and
  sets `IF` bit 4 on any 1→0 bit (`joypad.c:136-141`), so a `JOYP` write that
  exposes a held button raises it too. gb-cycle's notes say the same.
- **docboy disagrees:** it raises the interrupt on any change of a selected
  button, press or release, and never on a selection write
  (`joypad.cpp`, `set_key_state()`); its comment justifies the release by
  switch bounce. The roadmap already chose SameBoy's edge and kept bounce out
  of the core (phase 6 deliverables).
- **Amended by D16 (2026-12-27):** the request is not the edge itself but
  what a filter of four samples makes of it, which neither emulator has.
- **Switch bounce** is in SameBoy, on by default on DMG: a change opens a
  window of up to `$FFF` clocks (`$1FFF` for Start and Select) in which the
  line flips by a pseudo-random function of `DIV` and the PPU position
  (`joypad.c:5-78`); `GB_set_emulate_joypad_bouncing()` turns it off. It
  belongs to the mechanical switch, not the chip. See Q2 for the one gate test
  it touches.

### M3. The selection switch delay (SameBoy, DMG only)

A `JOYP` write that changes bits 5–4 does not switch the rows at once
(`memory.c:1597-1625`, `joypad.c:223-231`). With `old` and `new` the two-bit
selections:

| `old` → `new` (bits 5–4) | Delay (clocks) |
|---|---|
| `00` → `01`, `10` → `01`, `00` → `11`, `10` → `11` | 24 |
| `00` → `10`, `01` → `10`, `01` → `11` | 12 |
| any → `00`, `11` → `01`, `11` → `10` | 0 |

SameBoy writes these as 48 and 24, in its 8 MiHz units: `GB_advance_cycles`
doubles the clocks of a single-speed DMG before `GB_joypad_run` counts them
(`timing.c:518-520`, `553`). The first draft of this table copied SameBoy's
numbers as clocks; the synthetic comparison (D1) showed the rows switching
after 24 clocks, not 48 (D6's third step). The rule behind the table: a
change that stops selecting the d-pad (bit 4 set) waits 24 clocks, one that
stops selecting only the buttons (bit 5) 12, and one that only starts
selecting rows none; gb-c reads it as a select line let go of rising back
slowly while one pulled low switches at once (no hardware source found).

During the delay the rows wired are `old AND new` (each row selected by
either), reads show `new` in bits 5–4, and when it ends the rows become
`new` (`joyp_switch_value`); each change re-evaluates the lines and so can
raise the interrupt. A second write during the delay first completes the
pending switch, and keeps what is left of the delay if that is longer than
its own (`MAX`). A write is compared with the rows wired, not with what bits
5–4 read, so writing the rows wired meanwhile does nothing, and writing the
pending selection again wires it at once (`memory.c:1597`). MGB has its own
values (phase 12); SGB and CGB have none.
A write that leaves bits 5–4 alone does nothing. Pan Docs only says programs
read `JOYP` several times "allowing the inputs to stabilize". No ROM test
needs it (measured below); it is the delay of the matrix lines settling, so
it stays, as the roadmap asks, with a unit test and a synthetic
`sameboy-compare` ROM (D1).

### M4. When an input lands

The frontend changes buttons between `gb_step` calls (the public API has no
other input point). SameBoy does the same (`GB_set_key_state()` between
`GB_run()` calls) and applies the change at the next clock advance, in
`GB_joypad_run()` from `GB_advance_cycles()` (`timing.c:553`), not at the
call. The difference is observable: SameBoy samples `IE & IF` at the start of
`GB_cpu_run()`, before any advance, so a press made before an instruction
raises `IF` during it and is dispatched one instruction later than if `IF`
were set at the call. A halted DMG CPU advances 2 clocks before sampling
(`sm83_cpu.c:1625-1634`, what gb-c's `gb_cpu_cycle_halted()` models), so it
sees the press in the same step. gb-c follows SameBoy (D2).

### M5. `STOP`: the four DMG branches and the entry

Pan Docs' chart (Lior Halphon), DMG branches, equal to SameBoy's `stop()`
(`sm83_cpu.c:385-452`) and docboy's `stop_m0()` table:

| Selected line low | `IE & IF` | Result |
|---|---|---|
| no | no | STOP mode, `DIV` reset, 2 bytes |
| no | yes | STOP mode, `DIV` reset, 1 byte |
| yes | no | HALT mode, `DIV` not reset, 2 bytes |
| yes | yes | nothing (a 1-byte NOP), `DIV` not reset |

"Selected line low" is `JOYP`'s visible nibble `!= $F` (SameBoy
`exit_by_joyp`; docboy `read_keys() != $F`), so it follows the selection and,
during M3's delay, the rows wired. Phase 2 built the first two rows without
the reset (`docs/research/phase-2.md`, D7). SameBoy's order on entry, each
step needed by a gate test (see "What SameBoy does on the gate tests"):

1. the OAM DMA is caught up (`GB_dma_run`);
2. `DIV` is written through the ordinary `DIV` write (`GB_write_memory`),
   so a falling edge of the timer's selected bit increments `TIMA`, as any
   `DIV` write does (Pan Docs, "Timer Obscure Behaviour");
3. with IME clear, the counter stays held 4 more clocks (`div_cycles = -4`,
   "Emulate the CPU-side DIV-reset signal being held", "TODO: I don't trust
   this if", `sm83_cpu.c:360-362`); see Q3;
4. `stopped` is set, and only then is the second byte read (no request
   pending), so its M-cycle already runs frozen (M6).

In the HALT branch the CPU is halted with `just_halted`, as `HALT` leaves it.
SameBoy also reads `[PC]` untimed on entry, which only matters for the OAM
bug with `PC` in OAM; gb-c keeps it not emitted (`docs/research/phase-5.md`,
D3, M6). CGB's speed-switch branches are phase 15.

### M6. While stopped

- **Counter frozen:** `timers_run()` returns at once (`timing.c:299-304`), so
  `DIV`, `TIMA` and every edge of the 16-bit counter stop (Pan Docs: `DIV`
  "only begins ticking again once `stop` mode ends"). gb-c's serial clock is
  an edge of that counter (`gb_serial_counter_edge()`, phase 3, D3), so it
  stops with it, as in SameBoy. The APU's frame sequencer is phase 8; the
  RTC (docboy keeps it running) is phase 7.
- **OAM DMA frozen:** `GB_dma_run()` returns while stopped (`memory.c:1882`)
  and is not called (`timing.c:556`, "TODO: Verify what happens in STOP
  mode"); gb-c's DMA already stops while `cpu.stopped` (`bus.c`). docboy's
  `dma_stop_during_transfer_timing_round1/2` are held-out.
- **PPU frozen (DMG):** "The PPU does not advance while in STOP mode on the
  DMG" (`display.c:1593-1599`): it keeps its state, and at every
  `LCDC_PERIOD` with the LCD on SameBoy hands over an artificial frame
  filled with its DMG palette's entry 0, the raw shade 0, which BGP does
  not reach (`display.c:221-232`, `13-28`; BGP is applied per pixel,
  `:1243`; corrected at the PR #83 review, the first draft read "BGP's
  colour 0"). docboy instead runs the
  PPU 60,852 more clocks, then clears the LCD and keeps the PPU state
  (`stopcontroller.cpp`, "TODO: understand what really happens"). See Q1.
- **The joypad keeps running:** SameBoy calls `GB_joypad_run()` on every
  advance, stopped or not, so M3's delay ends and inputs land (M4) while
  stopped.
- gb-c today advances everything during a stopped M-cycle
  (`gb_cpu_cycle_no_access()`): the timer and the PPU run on.

### M7. Wake-up

SameBoy, each `GB_cpu_run()` while stopped (`sm83_cpu.c:1608-1619`): advance
4 clocks (frozen), then if the visible nibble is not `$F`, leave STOP mode and
advance 8 more clocks, now unfrozen; the next instruction follows. Leaving
gives the OAM DMA 4 clocks at once (`leave_stop_mode`, `dma_cycles = 4`,
"TODO: verify this"). No interrupt is needed: `IE` and `IME` play no part in
the wake; a joypad interrupt raised by the same edge is dispatched afterwards
by the ordinary path. docboy checks once per M-cycle and ticks the timer on
the waking M-cycle. Pan Docs: "STOP is terminated by one of the P10 to P13
lines going low."

gb-cycle's notes describe a "STOP wake glitch" dispatching to `$0000` with
`IME` set (`INTERRUPTS.md`). Pan Docs, SameBoy and docboy have nothing of the
kind for DMG; it has no source and is not modelled (see pitfalls).

### M8. `STOP` with the LCD on (open, outside the gate)

Pan Docs: on DMG, `STOP` with the LCD on draws a black line and can damage
the hardware; on CGB the screen goes black. SameBoy freezes the PPU (M6);
docboy runs it 60,852 clocks then clears the LCD; daid `stop_instr` expects
white with an emulator-made reference. SameBoy fails all ten of docboy's
LCD-on `STOP` tests (`ppu/interactive/stop_read_ly*`, `stop_read_stat*`,
`stop_trigger_interrupt`; measured below). No hardware capture was found. The
roadmap keeps this out of the gate; Q1 is only about which model gb-c runs
meanwhile.

## How SameBoy and docboy are built

- **SameBoy:** `joypad.c` holds the keys and computes `JOYP`'s nibble
  (`GB_update_joyp()`) whenever an advance finds the inputs changed or a
  delay or bounce running (`GB_joypad_run()`); the `JOYP` write in
  `memory.c` starts the delay. `stop()` and `GB_cpu_run()` in `sm83_cpu.c`
  own STOP; the timer, PPU and DMA check `gb->stopped`. About 150 lines for
  the DMG part, faux analog and bounce excluded.
- **docboy:** lockstep; a `Joypad` object with the selection and keys, and a
  `StopController` ticked instead of the system while stopped.
- **gb-c** fits SameBoy's shape (D1): a joypad unit with its own state in
  `gb_core_t`, advanced in the same block calls as the timer, the bus routing
  `$FF00` to it, and the CPU asking it for the visible nibble on `STOP`.

## Pitfalls gb-cycle hit (lessons only)

- It made the selection write take effect "on the access T-cycle"
  (`JOYPAD.md`, "Timing / accuracy requirements"), with no source, against
  SameBoy's delay (M3).
- It modelled a "STOP wake glitch" that dispatches to `$0000` with `IME`
  set, with no source (M7). A claim from its notes in CPU timing needs Pan
  Docs, GBCTR, SameBoy or docboy behind it (`AGENTS.md`, oracles); none has it.
- It routed input through a lockstep scheduler phase ("ExternalEventIngress"),
  which gb-c does not have and does not need: M4 gives the same ordering from
  the block advance.
- `tellinglys` failed for it when the presses landed at nearly the same `LY`
  (`docs/TODO.md`, `TELLINGLYS-IRQ-ENTROPY`). The ROM passes when the bits
  that differ between the bitwise AND and OR of the eight `LY` values are 5
  or more (`main.z80`, "Fewer than 5 bits of entropy"), so the input script
  must spread the presses over the frame (D7).
- What holds from its notes, all confirmed above by Pan Docs or SameBoy: the
  edge is on the visible nibble, a selection write can raise it, the
  frontend sets a button state and never writes `JOYP`.

## What SameBoy does on the gate tests

Measured on 2026-12-05 with SameBoy `ea667ad7` (`GB_MODEL_DMG_B`, official
boot ROM, power-on seed 0 as `tools/sameboy-compare` sets it, bouncing off
unless stated) through a scratch harness kept outside the repository, which
runs to the `$0100` handoff, clears `$FFF0`, then applies docboy's input
script from `tests/config/dmg.json` with times counted in clocks from
`$0100` (docboy's runner counts from `$0100` too when it runs with no boot
ROM, its default). The held-out ROMs were not run on either core.

| Test | Input (clocks from `$0100`, or after an opcode) | SameBoy |
|---|---|---|
| docboy `boot/boot_regs_joypad` | — | pass |
| gbmicrotest `poweron_joy_000` | — | pass (`$FF82` = `$01`, `JOYP` `$CF`) |
| docboy `joypad/interactive/*`, the six without `_release` | press after `LD B,B` | pass |
| docboy `joypad_buttons_interrupt_release`, `joypad_dpad_interrupt_release` | press after `LD B,B`, release after `LD C,C` | fail (`$02`); pass with bouncing on |
| docboy `joypad/interactive_visual/*` (4 ROMs, 24 input cases) | at 0 and 4 | all 24 match docboy's PNGs |
| docboy `cpu/interactive/stop_joypad{0,1}_interrupt{0,1}` | up at 8,192 or at 0 | pass |
| docboy `cpu/interactive_visual/stop_immediate_exit` | A at 0, release at 131,072, A at 262,144 | matches docboy's PNG |
| docboy `cpu/interactive_visual/stop_immediate_exit_joypad_interrupt` | A at 0, release at 131,072 | never finishes; passes with bouncing on (Q2) |
| docboy `timers/interactive/stop_read_tima_round1/2`, `stop_tima_falling_edge` | A at 65,536 | pass |
| little-things-gb `tellinglys` | docboy's eight presses, 2,621,440 to 24,903,680 | matches `tellinglys-dmg.png` at 50,000,000 |
| docboy `ppu/interactive/stop_*` (10, LCD on; not listed) | A at 65,536 | all fail |

**Which of SameBoy's details the gate needs.** SameBoy rebuilt with one
detail removed at a time, against the STOP and timer tests above:

| Removed | Turns red |
|---|---|
| the `DIV` reset on entry (M5, step 2) | `stop_tima_falling_edge`, `stop_read_tima_round2`, `stop_joypad0_interrupt0`, `stop_joypad0_interrupt1` |
| the 4-clock hold with IME clear (M5, step 3) | `stop_read_tima_round1` |
| the 8 clocks after waking (M7) | `stop_read_tima_round2` |
| the selection switch delay (M3) | none |

Every listed STOP and timer test runs with IME clear, so none of them tells
SameBoy's `if (!ime)` from an unconditional hold (Q3).

**The docboy STOP and timer tests keep the LCD on.** They are run from the
post-boot state with the LCD on, and their success path waits for VBlank
(`TestPrepareEnd`, `inc/test.inc`), so the number of instructions after the
wake depends on where the PPU stands. `tools/sameboy-compare` on them (gate
criterion 7) therefore agrees only if gb-c's PPU does during STOP what
SameBoy's does (Q1).

**`stop_immediate_exit_joypad_interrupt` needs bounce.** Its source
(`source/dmg/cpu/interactive_visual/`) presses A before `STOP` with the
joypad interrupt enabled and IME clear: `STOP` takes the HALT branch, and
only an interrupt request can end the HALT. With A held and no other input,
the visible nibble never goes from high to low again until A is released and
pressed again, and the script only releases it. docboy raises the interrupt
on the release (M2); SameBoy raises it only with bouncing on, where the
press's own bounce ends the HALT at clock 9,264, before the release. It is
the same case as the two `_release` tests (Q2).

## Decisions

### D1. A joypad unit, routed by the bus

The joypad owns the button state set by `gb_set_joypad()`, the selection
bits, M3's delay and the visible nibble; it raises `IF` bit 4 on a 1→0 bit of
the nibble, whatever changed it (a button, a selection write, the end of a
delay), never on a "button changed" event (roadmap; SameBoy
`GB_update_joyp()`). It is advanced in the block calls with the timer, and
only does work while an input change or a delay is pending. The bus routes
`$FF00` reads and writes to it (a read catches it up first, as SameBoy's
`GB_timing_sync`). The CPU asks it for the nibble on `STOP` and while
stopped. Unit tests: each row, both, none; the edge from a button and from a
selection write; no interrupt from an unselected row; the delay for every
transition in M3's table with a read in it, at its end and after; post-boot
`$CF`. The delay is also guarded by a synthetic `sameboy-compare` ROM that
holds a button and reads `JOYP` at every M-cycle after each selection change,
folding the reads into registers, as phase 5's sweep ROMs do, because no ROM
test turns red without it (measured).

### D2. Inputs land at the next clock, as SameBoy's

`gb_set_joypad()` stores the buttons; the joypad applies them at the first
clock the core advances after the call (M4), so the interrupt is taken at the
instruction SameBoy takes it. No new API: the frontend's granularity is the
`gb_step` it already has.

### D3. No bounce, no opposing-direction mask in the core

Bounce is the switch's, not the chip's (roadmap). The opposing-direction mask
is SameBoy's frontend policy (M1); a frontend can apply it before
`gb_set_joypad()` (phase 9). `tools/sameboy-compare` turns both off on
SameBoy (`GB_set_emulate_joypad_bouncing(false)`,
`GB_set_allow_illegal_inputs(true)`).

### D4. `STOP` as SameBoy's, step by step

The four branches of M5 from the visible nibble and `IE & IF`; on entry to
STOP mode the order of M5 (DMA caught up, `DIV` reset through the timer's
`DIV` write path, the 4-clock hold with IME clear (D11), `stopped` set before
the second byte's M-cycle); the HALT branch leaves the CPU as `HALT` does.
The `[PC]` entry read stays not emitted. Each step cites its SameBoy line and
has the gate test that turns red without it (table above) plus a unit test.

### D5. While stopped and on waking, as SameBoy's

The counter (`DIV`, `TIMA`, the serial clock) and the OAM DMA are frozen; the
joypad runs. Each stopped step is one M-cycle; when the visible nibble is not
`$F` after it, the CPU leaves STOP mode, the OAM DMA gets its 4 clocks, and 8
unfrozen clocks pass before the next instruction (M7). The PPU is frozen
(D9).
Unit tests: the `DIV` reset, the frozen counter over a long STOP, no serial
bit while stopped, the wake by a selected line only, the wake with IME clear.

### D6. Order of the work

1. Lists and bench: the input script in `gb-romtest` and `sameboy-compare`
   (D7), every list registered `PHASE 6` pending, the held-out ROMs fetched
   and disabled.
2. The joypad (D1, D2): post-boot `$CF`, the matrix, the edge; gate criteria
   1, 2 and 5, and Blargg `oam_bug/7-timing_effect`'s comparison back to
   10,000,000 instructions (D8).
3. The selection switch delay (D1) with its unit test and sweep ROM.
4. `STOP` (D4, D5): criteria 3, 4 and 7.
5. Alleyway (D13), the remaining unit tests, the dossier review and the
   held-out run.

### D7. The bench: an input script

- **Times:** a press or release at a clock count from the `$0100` handoff
  (docboy's `trigger_at_tick` with no boot ROM), applied at the first
  instruction boundary at or after it: the granularity of `gb_step` on gb-c
  and of `GB_run()` on SameBoy, so both cores get the same script.
- **Opcode trigger:** docboy's eight `joypad/interactive` tests press "at
  instruction" `LD B,B` (and release at `LD C,C`); see Q4.
- **Scripts:** docboy's from `tests/config/dmg.json`; `tellinglys` with
  docboy's eight presses (2,621,440 clocks, then every 1,310,720 to
  24,903,680, each released 1,310,720 later), which give `LY`s with enough
  differing bits, and a budget of 800 frames (SameBoy matches at
  50,000,000 clocks, ~712 frames).
- **Judging:** docboy's `$FFF0` byte (`$01` pass, `$02` fail, as phase 5),
  and `framebuffer` on the last complete frame (phase 4, D3) for the visual
  ones, against docboy's PNGs with docboy's palette declared per suite
  (phase 4, D2); each of the 26 input cases of `joypad/interactive_visual`
  is one test (the first draft counted 24; `dmg.json` lists 26). Budgets: docboy's 1,424 frames.

### D8. Blargg `oam_bug/7-timing_effect` gets its 10,000,000 instructions back

Its `sameboy-compare` run stops at 6,600,000 instructions because its runaway
code reads `JOYP` at instruction 6,657,764, where SameBoy reads `$CF` and gb-c
`$FF` (`docs/research/phase-5.md`, D5; `gb_sc_oam_bug_7_instructions`,
`tests/sameboy-compare/CMakeLists.txt`). Once `JOYP` reads as SameBoy's (D6,
step 2) the limit goes and the run takes the other singles' 10,000,000. It
joins gate criterion 7 (proposed amendment below).

**Amended at D6's second step (2026-12-05).** With `JOYP` reading `$CF` the
run goes past instruction 6,657,764 and diverges at entry 6,657,828, on an
`LD A,[HL+]` from `$FF10` (`NR10`), where SameBoy reads `$80` and gb-c,
which has no APU yet, `$FF` (measured on the maintainer's Mac, SameBoy
`ea667ad7` and the official boot ROM). The runaway code walks up through
I/O, so every APU register follows. The limit becomes 6,657,800: past the
`JOYP` read the joypad answers for, before the first APU read; the
10,000,000 instructions move to phase 8, the DMG APU.

### D9. The DMG PPU is frozen while stopped, as SameBoy's

Maintainer's decision (Q1, 2026-12-05). While the CPU is stopped the PPU
does not advance and keeps its state (SameBoy `display.c:1593-1599`); with
the LCD on, the core hands over a frame of shade 0 every frame period, as it
hands over blank frames with the LCD off (phase 4, rung 4): SameBoy's
artificial frame is its DMG palette's entry 0, the raw shade, which BGP does
not reach (`display.c:221-232`, `13-28`). The decision as first written said
"BGP's colour 0", a misreading the PR #83 review found by comparing frames
with SameBoy. The docboy STOP and timer tests keep the LCD on and wait for
VBlank after waking; the criterion 7 comparisons on them do not see the
PPU's position, but `stop-wake`, which reads `LY` and `STAT` right after
the wake, does (D6, fourth step). It is recorded
as unverified on hardware; the picture during STOP stays the open question
the roadmap keeps outside the gate (M8), and docboy's 60,852-clock run-on is
the alternative a hardware capture could bring back. Unit tests: the PPU
position and `STAT`/`LY` unchanged across a STOP with the LCD on, and the
frame handed over while stopped.

### D10. `stop_immediate_exit_joypad_interrupt` leaves gate criterion 3

Maintainer's decision (Q2, 2026-12-05). The test needs a joypad interrupt
while A stays held (see "What SameBoy does on the gate tests"), which only
switch bounce or docboy's release rule gives; bounce stays out of the core
(roadmap, D3). It leaves gate criterion 3, as the two `_release` tests left
criterion 2, and is registered `EXPECT timeout`, so a change of behaviour
shows. The roadmap's criterion 3 is amended to match.

### D11. SameBoy's 4-clock `DIV` hold, with IME clear only

Maintainer's decision (Q3, 2026-12-05). On entry to STOP mode with IME
clear the counter stays held 4 clocks more than the `DIV` write alone holds
it, as SameBoy's `enter_stop_mode()` does (`div_cycles = -4`,
`sm83_cpu.c:360-362`, "Emulate the CPU-side DIV-reset signal being held").
The hold is needed by `stop_read_tima_round1` (measured); its condition is
the one SameBoy's author marks "I don't trust this if", and no listed test
runs `STOP` with IME set, so the IME-set branch is recorded as untested. A
unit test pins both branches; a hardware test with IME set would reopen it.

### D12. The input script takes docboy's opcode trigger

Maintainer's decision (Q4, 2026-12-05). Besides a clock count from `$0100`,
a script entry can fire right after the next `LD B,B` or `LD C,C` executed,
as docboy's `trigger_at_instruction` does for its eight `joypad/interactive`
tests. It lives in the bench (`gb-romtest`, `tools/sameboy-compare`), which
watches the opcode through the hook it already has; the core never sees it,
so anti-hack rule 3 (no detection of code patterns to change behaviour) is
untouched. A clock time measured on SameBoy per test was the alternative,
rejected because it ties the script to one emulator. The roadmap's bench
deliverable is amended to match.

### D13. Alleyway in the gate, run locally

Maintainer's decision (Q5, 2026-12-05). `tools/sameboy-compare frames`
runs Alleyway from power-on with the official boot ROM on both cores and
finds no differing frame in 4,000 frames, past its OAM corruption at frame
3,245 (`docs/research/phase-5.md`, D10; anti-hack rule 6). The ROM is local
(`GB_LOCAL_ROMS`, verified by SHA-256, never committed), so CI reports it
`skipped` and the criterion is checked on the maintainer's machine. It is a
new gate criterion in the roadmap.

### D14. `src/core/joypad.c`, 250 lines

Maintainer's decision (Q6, 2026-12-05). The joypad lives in its own file,
`src/core/joypad.c`, with a budget of 250 lines, a new row in `AGENTS.md`'s
line budgets (SameBoy's DMG part is ~150 lines; the rest is the delay and
its comments). The bus only routes `$FF00` to it, a few of the 23 lines it
has left before phase 7's mappers; STOP's changes count in the CPU (1,149 of
2,000) and the timer (170 of 500).

### D15. The OAM DMA stays frozen through the 8 wake clocks

Held-out run (2026-12-06). docboy's hardware-verified
`dma_stop_during_transfer_timing_round1` and `_round2` start an OAM DMA
from WRAM, execute `STOP` in the next instruction, wake on a press and,
after a fixed wait, read `$FE00`: still locked (`$FF`) in `round1`, done
(`$24`) one M-cycle later in `round2`. SameBoy, and gb-c with SameBoy's
wake (M7, D5), finish the transfer two M-cycles earlier: they pass
`round2` and fail `round1`, agreeing at every instruction. Sweeping the
wait one M-cycle at a time on ROMs patched from `round1` puts the first
unlocked read two M-cycles before `round2`'s on both cores, where the
hardware puts it at `round2`'s.

SameBoy runs the DMA through the whole wake: `leave_stop_mode` sets
`dma_cycles` to 4 ("TODO: verify this", `sm83_cpu.c:376-378`) and the 8
clocks that follow (`GB_cpu_run`, `:1614-1617`) run it like any others.
gb-c keeps the 4-clock step and freezes the DMA through the 8 clocks
(`cpu->waking`, read by the bus beside `halted`, `stopped` and `locked`),
while the timer and the PPU run them as before. The pair of ROMs pins the
total, two M-cycles fewer than SameBoy's, not how it splits between the
step and the 8 clocks; this split keeps SameBoy's step, which the HALT
branch also takes (`stop-halt-dma`), and changes nothing else: every
`sameboy-compare` run of the gate still agrees, and only the two held-out
ROMs, run under `sameboy-compare`, now diverge from SameBoy, at `round1`'s
read of `$FE00` (entry 1,376: SameBoy `$24`, gb-c `$FF`). The source is
the hardware test (`AGENTS.md`, anti-hack rule 4). Unit test:
`dma_frozen_and_woken` (`tests/unit/test_stop.c`), 1 byte copied by the
step that wakes instead of 3, red before the change.

**Classified at the PR #86 review (maintainer's decision, 2026-12-06):**
D15 is an adopted mechanism, as phase 4's D8 was, not a rule 8 hack: it
is state the core holds (`cpu->waking`) that reacts only to the end of
STOP mode, detects nothing, and is settled by a hardware test. docboy
reaches the same total by another model (where STOP mode is entered and
left), and the review found an equivalent split no test separates
(dropping `leave_stop_mode`'s 4-clock step and freezing 4 of the 8
clocks); either would be revisited by a test that separates them.

### D16. The interrupt's filter

Added on 2026-12-27, after the phase closed (maintainer's decision). It
replaces M2's "any 1→0 line" as what sets `IF` bit 4, and D2's instruction
at which the interrupt is taken. `JOYP`'s lines do not change.

**The test.** gbc-hw-tests' `joy_interrupt_manual_delay` writes `$00` to
`P1` with a button held, then runs `LD A,$30`, `LDH (P1),A` and a row of
`INC A`, and its handler keeps `A`. The author's dumps of a GB, a GBP, a
GBC and an SP all hold `$30`. SameBoy, gb-cycle and gb-c without the filter
give `$00`: they take the interrupt right after the write.

**The mechanism.** The DMG-CPU B's netlist (msinger/dmg-schematics
`28f66ae`, `netlist/`; `right-col/`, `top-center-row/b.nl`,
`top-center-col/`):

| Cell | What it does |
|---|---|
| `KERY` (`or4`) | high while any of P10 to P13 is low |
| `BATU`, `ACEF`, `AGEM`, `APUG` (`dffr`) | shift `KERY` along on `clk_1mhz` (`BOGA`), the clock the CPU runs on; cleared by reset |
| `ASOK` (`and2`) | `BATU` AND `APUG` |
| `ULAK` (`dffsr`) | `IF` bit 4: its D is tied high and `ASOK` clocks it |
| `AWOB` (`dlatch`) | `KERY` to the CPU's wake from `STOP`, past the filter |

So the request comes with the fourth sample in a row that finds some line
low, one sample an M-cycle. SameBoy has it as a TODO ("anti-debouncing
mechanism as seen on the DMG schematics", `Core/joypad.c:135`).

In the ROM, the write's own M-cycle takes the first sample, `LD A,$30` two
and the fetch of `LDH (P1),A` the fourth, so the interrupt follows that
instruction, with `A` at `$30`.

**What follows from the cells,** each with a unit test in
`tests/unit/test_joypad.c` or `test_stop.c`:

- A line low for less than four samples asks for nothing.
- One more line going low while another is low asks for nothing: `KERY` is
  one signal. Swapping the rows with a button held in each is such a case.
- `ASOK` sees the first and the last sample only. With the lines high for
  one or two samples, `APUG` still holds an old low one when `BATU` takes
  the next, and that one makes the request.
- The clock is the CPU's, so the filter runs in `HALT`, with IME set or
  clear, and through a general purpose transfer.
- It runs through the pause of a CGB's speed switch too, which the core
  models as a `HALT` (SameBoy's, phase 15): a press inside it is asked for
  in four M-cycles and ends the pause (**inferred**: that the CPU's clock
  runs there has no hardware test).
- In STOP mode it has no clock (`BOGA` stops with the oscillator). On the
  way out the CPU waits for `TABA` (`UNUT`, `UPOF`: `DIV`'s bit 15), with
  `BOGA` running, so the filter has long filled when the first instruction
  runs. The core's wait is SameBoy's 8 clocks (M7), so the filter fills
  within them, and the request is there as in SameBoy (`stop-wake` agrees).

**What is evidence and what is not.**

- The number four is the schematic's. The ROM alone allows two to six (a
  sweep: 0 and 1 give `$00`, 7 gives `$31`).
- GateBoy (metroboy `36797ad`) reads two of the gates otherwise, which
  makes the request at the first sample; that gives `$00`, against the
  dumps.
- The netlist is of the DMG-CPU B. That the other models have the same
  cells is **inferred**: the MGB's, the CGB's and the AGB's from their
  dumps, which only bound the number; the SGB's and the SGB2's from their
  being the same design, with no dump.
- In double speed the clock is taken to be the CPU's doubled one, as the
  timer's is (**inferred**; no test).
- The three rules above on short pulses, second lines and gaps have no
  hardware test.

**In the code.** `gb_joypad.filter` holds the four samples.
`gb_joypad_m_cycle()` takes one as each M-cycle ends, beside the timer's
step, and the bus skips the call while nothing would change. A selection
switch that ends in M-cycles with no access is seen when it ends, not at
the next access. The save state holds them in the high half of the lines'
byte, zero until now, as the samples that differ from what a filter that
has caught up with the lines holds. So a state outside those few M-cycles
is the same byte for byte: its size, format version and digests stay, and
an older state loads with the filter caught up.

The version stays at 1 although the byte's meaning changed, an exception to
phase 11's D8 (maintainer's decision, 2026-12-27): raising it would refuse
every state saved until now. The price is in the other direction only. A
core from before the filter accepts a state cut in the few M-cycles after a
line moved, may read `JOYP`'s bits 5-4 wrong until its lines are driven
again, and does not make the request that was on its way.

**The difference from SameBoy** is of neither kind (a) nor (b)
(`docs/AGENT_WORKFLOW.md`): the hardware's dumps are on gb-c's side.
`sameboy_compare_gbc-hw-joy-interrupt-manual-delay` is held to the
instruction where the two part. The synthetic ROMs `joypad-dispatch`,
`joypad-select` and `joypad-dispatch-select` no longer look at when the
interrupt comes: they compare which changes ask for it and when the lines
move, and still agree on the DMG, the SGB and the SGB2.

## ROM test lists

| Test | Source | Detector | Label |
|---|---|---|---|
| gbmicrotest `poweron_joy_000` | c-sp v7.0 | `$FF82` (`gb_gbmicrotest`) | gate (criterion 1) |
| docboy `boot/boot_regs_joypad` | docboy `63fba7b`, file by file, SHA-256 each | `memory-byte` `$FFF0` | gate (1) |
| docboy `joypad/interactive/*` except the two `_release` | docboy | `$FFF0`, opcode-triggered script (D12) | gate (2) |
| docboy `joypad_buttons_interrupt_release`, `joypad_dpad_interrupt_release` | docboy | `$FFF0` | `EXPECT fail` (bounce; roadmap) |
| docboy `joypad/interactive_visual/*`, 26 cases | docboy, ROMs and PNGs | `framebuffer` | gate (2) |
| docboy `cpu/interactive/stop_joypad{0,1}_interrupt{0,1}`, `cpu/interactive_visual/stop_immediate_exit` | docboy | `$FFF0`, `framebuffer` | gate (3) |
| docboy `cpu/interactive_visual/stop_immediate_exit_joypad_interrupt` | docboy | `$FFF0` | `EXPECT timeout` (D10) |
| docboy `timers/interactive/stop_read_tima_round1/2`, `stop_tima_falling_edge` | docboy | `$FFF0` | gate (4) |
| little-things-gb `tellinglys` | c-sp v7.0 | `framebuffer`, `tellinglys-dmg.png` | gate (5) |
| `sameboy-compare` on the STOP and timer tests above, same script | — | no divergence from `$0100` | gate (7) |
| `sameboy-compare` on Blargg `oam_bug/7-timing_effect` | c-sp v7.0 | no divergence, 6,657,800 instructions (10,000,000 in phase 8) | gate (7, D8) |
| `sameboy-compare --synthetic` `JOYP` switch sweep (D1) | generated by the tool | no divergence | gate (6, beside the unit tests) |
| Alleyway, `sameboy-compare frames` from power-on (`sameboy_frames_alleyway`) | local (`GB_LOCAL_ROMS`), SHA-256 | no frame differs in 4,000 frames | gate, local (D13) |
| docboy `interrupts/joypad_interrupt_timing_manual_round1`, `_round2`, `_ei_round1`, `_ei_round2`; `dma/interactive/dma_stop_during_transfer_timing_round1`, `_round2` | docboy | `$FFF0` | held-out (all six pass at closing; D15) |

Not listed: docboy's LCD-on `ppu/*/stop_*` (M8, outside the gate), daid
`stop_instr` (an emulator-made reference), docboy's `mbc3_rtc_*stopped*`
(phase 7). Mooneye, Blargg, wilbertpol, SameSuite and AGE have no DMG joypad
or `STOP` test (the notes; confirmed).

## Proposed amendments to the roadmap

- Gate criterion 7 also covers Blargg `oam_bug/7-timing_effect` for
  10,000,000 instructions (D8, written into the roadmap with this draft);
  6,657,800 since D6's second step, the 10,000,000 in phase 8 (D8,
  amended).
- A gate criterion for Alleyway frame by frame (D13, done).
- The bench deliverable's script takes an opcode trigger besides clock times
  (D12, done).
- Gate criterion 3 without `stop_immediate_exit_joypad_interrupt` (D10, done).

## Open questions (one at a time)

1. ~~**Q1 — The PPU while stopped with the LCD on.**~~ Decided (D9).
   **Q1 as asked:** The picture is an open
   question the roadmap keeps outside the gate (M8), but gb-c has to run some
   model meanwhile, and gate criterion 7 needs it: the docboy STOP and timer
   tests stop with the LCD on and wait for VBlank afterwards, so
   `sameboy-compare` agrees only if gb-c's PPU stands where SameBoy's does.
   Recommended: SameBoy's model, the PPU frozen with its state and a frame
   of BGP's colour 0 handed over every frame period while stopped, recorded
   as unverified on hardware; docboy's 60,852-clock run-on stays the
   alternative until a capture settles it.
2. ~~**Q2 — `stop_immediate_exit_joypad_interrupt`.**~~ Decided (D10).
   **Q2 as asked:** It needs an interrupt
   while A stays held, which only bounce or docboy's release rule gives;
   SameBoy without bounce never finishes it. Recommended: take it out of gate
   criterion 3 like the two `_release` tests (bounce stays out of the core),
   registered `EXPECT timeout` so a change shows.
3. ~~**Q3 — SameBoy's 4-clock hold "if IME is clear".**~~ Decided (D11).
   **Q3 as asked:** The hold is needed
   (`stop_read_tima_round1`), but its condition is marked "I don't trust this
   if" by its author and no listed test runs `STOP` with IME set.
   Recommended: SameBoy's condition as written (the default oracle),
   recorded as untested with IME set.
4. ~~**Q4 — docboy's opcode trigger.**~~ Decided (D12).
   **Q4 as asked:** Eight gate tests press "after `LD
   B,B`", not at a time. Recommended: the bench's script accepts "after the
   next `LD B,B`/`LD C,C`" besides clock times, through the opcode hook the
   bench already has; it lives in the bench, never in the core (anti-hack
   rule 3 is about the core changing behaviour). The alternative, a clock
   time measured on SameBoy per test, ties the script to one emulator.
5. ~~**Q5 — Alleyway in the gate.**~~ Decided (D13).
   **Q5 as asked:** Phase 5 moved it here (D10 there): frame by
   frame against SameBoy from power-on, through the OAM corruption at frame
   3,245, local only (`skipped` in CI). Recommended: a gate criterion run on
   the maintainer's machine, 4,000 frames.
6. ~~**Q6 — Where the joypad lives and its budget.**~~ Decided (D14).
   **Q6 as asked:** The bus has 23 lines left
   (977 of 1,000, `docs/research/phase-5.md`, "Line budget"), and phase 7's
   mappers will need them. Recommended: `src/core/joypad.c` with a budget of
   250 lines (SameBoy's DMG part is ~150), the bus only routing `$FF00` (a
   few lines); STOP's changes count in the CPU (964 of 2,000) and the timer
   (170 of 500).

## Held-out run

Run on 2026-12-06, at closing, with `GB_RUN_HELD_OUT=ON` (`asan-ubsan`,
GCC, SameBoy `ea667ad7` on, official boot ROM). SameBoy (`GB_MODEL_DMG_B`,
bounce off, docboy's script from the `$0100` handoff, `$FFF0` cleared
there) was run on the same ROMs through the dossier's scratch harness,
outside the repository.

| ROM | gb-c, first run | SameBoy | gb-c with D15 |
|---|---|---|---|
| `joypad_interrupt_timing_manual_round1`, `_round2` | pass | pass | pass |
| `joypad_interrupt_timing_manual_ei_round1`, `_ei_round2` | pass | pass | pass |
| `dma_stop_during_transfer_timing_round1` | fail | fail | pass |
| `dma_stop_during_transfer_timing_round2` | pass | pass | pass |

The four joypad interrupt timing ROMs write `IF` directly, with no script:
what they time is the dispatch, not the edge on the lines (corrected on
2026-12-27; this said that they select a row with a button held). They
pass on the first run, and say nothing of D16. The one failure, shared with
SameBoy and agreeing with it at every instruction, is D15's: the DMA's
clocks around the wake from STOP mode. Debugged, it becomes a gate test
(`AGENTS.md`, phase cycle); the six stay registered `held-out` and run as
gate tests once the phase closes (`cmake/GbRomTest.cmake`).

The synthetic case left open at D6's fourth step (an OAM DMA from VRAM
with `STOP` in the next instruction, where SameBoy reads `$FC` from
`$FE00` after the wake and gb-c `$00`) is not what these ROMs run: their
source is WRAM, and on them gb-c agreed with SameBoy before D15. It stays
open, unobserved by any listed test, with SameBoy's own "TODO: Verify" on
DMA in STOP (`timing.c:556`). D15 does not settle it: a ROM rebuilt from
its description (DMA from `$8000`, `STOP` in the next instruction, then
0 to 160 NOPs before reading `$FE00`) agrees with SameBoy with and without
D15, so the divergence depends on something that description leaves out
(the wake time, or the code around it), and it is deferred until a test
reproduces it, a hardware one settling it.

D15 has one visible consequence beyond the two ROMs: the same ROM with
the DMA from `$C000` (WRAM, on the external bus the CPU fetches ROM from,
so every fetch during the transfer conflicts) diverges from SameBoy at
the first instruction after the wake, whose opcode is the DMA's byte at
that moment, two bytes further on in SameBoy. It is the bus conflict of
phase 4 (M10) applied to D15's DMA position, not a new mechanism.

## Closing review

Every mechanism in this dossier against the code, 2026-12-06:

| Mechanism | Where | State |
|---|---|---|
| M1, `JOYP` and the matrix | `src/core/joypad.c` | lines from the buttons and the selection on every read, post-boot `$CF` (D1) |
| M2, the interrupt | `joypad.c`, from the visible lines | any 1→0 line, from a button or a selection write; never a "button changed" event; since 2026-12-27 through D16's filter |
| M3, the selection switch delay | `joypad.c` | SameBoy's, 24/12 clocks, running in STOP too |
| M4, when an input lands | `run_stretch` (`bus.c`) | at the next clock, as SameBoy's `GB_joypad_run` (D2) |
| M5, STOP's branches and entry | `stop()` (`cpu.c`), `gb_cpu_div_reset()` (`timer.c`) | Pan Docs' four DMG branches, the DIV reset with the 4-clock hold with IME clear (D4, D11) |
| M6, while stopped | `timer.c`, `ppu.c`, `bus.c` | timer, serial clock and DMA frozen, the PPU frozen handing over shade 0 (D9), the joypad running |
| M7, the wake | `gb_cpu_run()` (`cpu.c`) | a selected line low, 4 DMA clocks and 8 clocks with the DMA frozen (D15) |
| M8, STOP with the LCD on | — | outside the gate; SameBoy's model meanwhile (D9) |

Open questions and loose ends, each resolved or deferred:

- Q1–Q6: decided (D9–D14).
- M8, the picture and the PPU in STOP with the LCD on: deferred until a
  hardware capture; docboy's 60,852-clock run-on is the alternative (D9).
- D11's hold with IME set: no listed test runs `STOP` with IME set; a
  hardware test would reopen it.
- How D15's two M-cycles split between `leave_stop_mode`'s step and the
  8 clocks: not separated by any test; kept as SameBoy's step.
- The VRAM-source DMA with `STOP` in the next instruction (above):
  deferred, unobserved.
- Switch bounce (the two `_release` tests, `stop_immediate_exit_joypad_
  interrupt`): out of the core by the roadmap (D3, D10).
- `7-timing_effect`'s 10,000,000 instructions: phase 8 (D8, amended).

Alleyway (D13): `sameboy_frames_alleyway` runs `sameboy-compare frames`
on the maintainer's local ROM (`Alleyway (W) [!].gb` under
`GB_LOCAL_ROMS`, SHA-256 `ed8070e0…1bb2`, refused with any other hash;
`skipped` in CI). On the maintainer's Mac, at `2e95168` and again with
D15, no frame differs from SameBoy in 4,000 frames from power-on, past
the OAM corruption at frame 3,245 that phase 4's held-out run found and
phase 5 modelled.

## Line budget

`AGENTS.md` has no joypad row. At `3a36d00` (phase 6 start): CPU 1,149
(`cpu.c` 964, `cpu.h` 185) of 2,000; timer 170 of 500; bus 977 of 1,000;
PPU 1,541 of 4,000. Joypad: 250 (D14, new row in `AGENTS.md`).
After D6's second step: joypad 99 (`joypad.c`) of 250; bus 985 (`bus.c`
825, `cart.c` 160) of 1,000. After the third: joypad 149 of 250; bus 986
(`bus.c` 826) of 1,000. After the fourth: CPU 1,202 (`cpu.c` 992, `cpu.h`
210) of 2,000; timer 196 of 500; joypad 161 of 250; PPU 1,547 of 4,000; bus
unchanged, 986 of 1,000 (the STOP owner functions live in `joypad.c` and
`timer.c`, not in `bus.c`). At closing, with D15 (2026-12-06): CPU 1,212
(`cpu.c` 996, `cpu.h` 214) of 2,000; timer 196 of 500; joypad 161 of 250;
PPU 1,545 of 4,000; bus 836 (`bus.c`, the cartridge now counted apart) of
1,000. All within budget. With D16 (2026-12-27): joypad 314 of 320
(maintainer's decision; it was 250 of 250 before).

## Decision log

| Date | Change |
|---|---|
| 2026-12-05 | First draft: M1–M8, D1–D8 proposed, Q1–Q6 open. Absorbs `docs/research/phase-6-notes.md` (deleted). Findings, measured on SameBoy: it passes every gate test but the three that need bounce (the two `_release` and `stop_immediate_exit_joypad_interrupt`); the `DIV` reset, the 4-clock hold with IME clear and the 8 wake clocks are each needed by a gate test; the selection switch delay by none; the docboy STOP and timer tests keep the LCD on, so `sameboy-compare` on them needs SameBoy's PPU freeze; `tellinglys` passes with docboy's script; SameBoy fails all ten of docboy's LCD-on STOP tests. |
| 2026-12-05 | D9 (Q1, maintainer's decision): the DMG PPU is frozen while stopped, as SameBoy's, with frames of BGP's colour 0 handed over; unverified on hardware, the picture stays outside the gate. |
| 2026-12-05 | D10 (Q2, maintainer's decision): `stop_immediate_exit_joypad_interrupt` leaves gate criterion 3 (it needs bounce) and is registered `EXPECT timeout`; roadmap amended. |
| 2026-12-05 | D11 (Q3, maintainer's decision): SameBoy's 4-clock `DIV` hold on STOP entry, with IME clear only; the IME-set branch recorded as untested by any listed test. |
| 2026-12-05 | D12 (Q4, maintainer's decision): the bench's input script also fires after the next `LD B,B`/`LD C,C`, docboy's trigger, in the bench only; roadmap's bench deliverable amended. |
| 2026-12-05 | D13 (Q5, maintainer's decision): Alleyway frame by frame against SameBoy, 4,000 frames from power-on, as a gate criterion checked locally; D8's 10,000,000 instructions for `7-timing_effect` written into gate criterion 7. |
| 2026-12-05 | D14 (Q6, maintainer's decision): the joypad in `src/core/joypad.c`, budget 250 lines (new row in `AGENTS.md`); the bus only routes `$FF00`. No question open. |
| 2026-12-05 | D1–D8 accepted at the review (maintainer's decision). Dossier reviewed: development can start with D6's first step. |
| 2026-12-05 | D6, first step: lists and bench. `gb-romtest --input` and `sameboy-compare compare --input` take the D7 script (`tools/gb-romtest/script.h`, unit-tested): clock inputs from the `$0100` handoff at the first instruction boundary at or after them, `ld-b-b`/`ld-c-c` inputs at the boundary after the opcode (D12). `gb-romtest` now steps the core with `gb_step` and ends its frames at the vblank callback, where `gb_run_frame` returned (every earlier ROM test unchanged); the empty core signals its LCD-off frames. `sameboy-compare` turns SameBoy's bounce off and allows opposing directions (D3). Lists: docboy's phase 6 ROMs and the visual tests' PNGs (a second source, `docboy-results`) file by file at `63fba7b`; gbmicrotest `poweron_joy_000`; c-sp's `little-things-gb` folder for `tellinglys`. 36 gate tests pending; 10 pass already and stay gate tests (`joypad_buttons_dpad_interrupt`, `joypad_dpad_buttons_interrupt`, the four `joypad_none` cases, `stop_immediate_exit`, and the two `_release` and `stop_immediate_exit_joypad_interrupt` with their `EXPECT`); the six held-out ROMs fetched and disabled; seven of the eight criterion 7 comparisons registered pending (they pass only on a divergence); `stop_immediate_exit` ends asleep by design (STOP with A held takes the HALT branch, its interrupt disabled), so both cores stop giving entries at the same one and it agrees already, gb-c's minimal STOP never waking either. With a script, gb-c's side of `sameboy-compare` waits up to 600 frames for an entry, about SameBoy's side's 10 s, so a core woken by a later input is seen. docboy's palette: its `DEFAULT_APPEARANCE` greens. `joypad/interactive_visual` has 26 cases, not 24. |
| 2026-12-05 | D6, first step, independent review: the eight criterion 7 comparisons can never print a divergence-free run to their instruction bound, since every docboy STOP and timer ROM ends asleep about 49,600 entries in (`stop_immediate_exit` at 1,150), so those that are not pending pass on `no divergence in N instructions`; `gb-romtest` also stops one frame past its budget when the core ends no frame (a PPU frozen in STOP); three empty-core tests turn red if the script's inputs do not reach `gb_set_joypad()` at their clock (the empty core reads the buttons back at `$FF00`); the parser rejects out-of-range clocks and trailing text. `stop_immediate_exit` and the four `joypad_none` cases pass with or without a working joypad, so they are not evidence for criteria 2 and 3 on their own: those criteria rest on the tests that press. |
| 2026-12-05 | D6, second step: the joypad (D1 without M3's delay, D2). `src/core/joypad.c` keeps the buttons, the selection and the visible lines as SameBoy's `GB_update_joyp()` computes them; a JOYP write that changes bits 5–4 drives the lines again at once, and buttons set by `gb_set_joypad()` reach them when the bus next runs clocks (`run_stretch`, where SameBoy's `GB_advance_cycles` calls `GB_joypad_run` first), so a halted CPU sees a press within its 2 clocks before sampling `IF`; any 1→0 line sets `IF` bit 4. Post-boot and power-on `$CF`; the buttons survive `gb_reset()` as SameBoy's keys do. `tests/unit/test_joypad.c` (13 cases, 12 red before the change) pins the rows, both, none, the read-only lines, the edge from a button and from a selection write, no edge from an unselected row or a line already low, and when a press is dispatched (one instruction later when running, the same step when halted). Criteria 1, 2 and 5 pass and leave the pending list (29 tests). |
| 2026-12-05 | D8 amended (maintainer's decision): with `JOYP` as SameBoy's, `7-timing_effect`'s comparison passes the `JOYP` read and diverges at entry 6,657,828 on a read of `NR10` (`$FF10`), the APU's; its limit becomes 6,657,800 and the 10,000,000 instructions move to phase 8 (roadmap criterion 7 and phase 8 amended). |
| 2026-12-05 | D6, second step, independent review: no blocker. Applied: `gb_reset()` and the joypad pinned by two unit tests (`$CF` from any selection; a held button kept but not driven onto the lines until the selection changes), which three reset mutants survived; and `sameboy_compare_joypad-dispatch`, a synthetic ROM (`tools/sameboy-compare/joypad_rom.c`) compared with SameBoy under a script, so a press landing at once instead of at the next clock, or a selection write that raises nothing, diverges from the oracle and not only from the unit tests. The review also found `JOYP` read inside SameBoy's selection switch delay diverging (5 of 24 transitions): D6's third step. |
| 2026-12-05 | D6, third step: the selection switch delay (M3). `src/core/joypad.c` keeps the selection as written, which reads return, apart from the rows wired: a write that stops selecting a row wires the rows of both selections until the select line it let go of has risen, 24 clocks for P14 and 12 for P15, as SameBoy's `memory.c:1597-1625` and `joypad.c:223-231`, whose 48 and 24 are 8 MiHz units (M3 corrected: the first draft read them as clocks). `run_stretch` passes its clocks to the joypad. Red first: `sameboy_compare_joypad-select`, a synthetic ROM that holds A and Left and reads `JOYP` at every M-cycle after every selection change and nine chained ones (`tools/sameboy-compare/joypad_rom.c`), diverged at its first read inside a delay; with the change, none in 3,000 instructions (substitute boot ROM in the cloud, where the official one does not download). Eight unit cases in `tests/unit/test_joypad.c` (six red before): each delay and its end, selecting at once, a swap whose end raises nothing, a write completing the pending switch, the longer delay kept, a write of the rows wired ignored. Each of ten mutants of the delay turns the comparison red. No gate ROM test depends on it (measured at the dossier). |
| 2026-12-05 | D6, third step, independent review: no blocker. Applied: a unit read 12 clocks after a button-row switch (`switch_delay_buttons_end`), since a P15 delay of 14 or 16 clocks passed every unit case and only the SameBoy comparison, skipped without the official boot ROM, caught it; and four `joypad-select` cases that press or release a button inside the delay (Start while `00 -> 30` lets both rows go, Left while `00 -> 10` lets the d-pad go), where the switch landing and the buttons reaching the lines meet. A delay of 22 or 10 clocks stays indistinguishable from 24 or 12, both cores landing the switch at the start of the stretch of clocks it runs out in. For the fourth step: SameBoy's `GB_joypad_run` keeps running while stopped (`timing.c:553`, before its `!gb->stopped` check), so the delay runs out during `STOP` too; gb-c's stopped clocks must reach `gb_joypad_advance()`. |
| 2026-12-05 | D6, fourth step: `STOP` (D4, D5, D9, D11). The CPU asks its owner for JOYP's lines (`gb_cpu_joypad_lines()`, `joypad.c`, after syncing the clocks run so far, as SameBoy flushes before reading `JOYP`) and takes Pan Docs' four DMG branches; entering STOP mode drives the DIV reset (`gb_cpu_div_reset()`, `timer.c`: the ordinary `DIV` write, so a falling edge increments `TIMA`, held 4 clocks more with IME clear) before the second byte, whose M-cycle already runs frozen. With a line low SameBoy calls `leave_stop_mode` too, so both line-low branches give the OAM DMA its 4 clocks (`gb_cpu_woken()`); the HALT branch halts the CPU before its second byte, whose clocks SameBoy flushes halted, so they run no DMA. Stopped, each step is a frozen M-cycle; a line low then ends STOP mode, the DMA gets 4 clocks and 8 unfrozen clocks follow. While stopped the timer (and with it the serial clock) and the DMA do not move, the PPU keeps its state and hands over a frame of shade 0 every frame's clocks, and the joypad keeps running, so a selection switch runs out during `STOP` (the PR #82 review's note). Red first: five `test_cpu_control` cases (the branches, the hold, the wake) and nine in the new `tests/unit/test_stop.c`. Criteria 3 and 4: docboy's seven STOP and timer ROMs leave the pending list, and the eight criterion 7 comparisons agree with SameBoy (official boot ROM, asan-ubsan), none pending. Each SameBoy detail turns tests red when removed: the DIV reset (four ROMs, four comparisons), the hold (`stop_read_tima_round1` and its comparison), the 8 wake clocks (`stop_read_tima_round2`, five comparisons), the frozen timer (all seven ROMs), the joypad frozen in STOP (all seven). **Finding:** freezing the PPU turns no docboy comparison red, since `sameboy-compare` sees registers and each instruction's clocks, and those ROMs read nothing of the PPU after the wake; `stop-wake` does (below). **Open (for the held-out run):** a synthetic ROM that starts an OAM DMA from VRAM and executes `STOP` in the next instruction, during the DMA's warm-up, diverges from SameBoy after the wake: SameBoy then reads `$FC` from `$FE00` where gb-c reads `$00`. One or more instructions between the DMA write and `STOP` agree (five cases, four wake times each). SameBoy marks DMA in STOP "TODO: Verify" (`timing.c:556`, `sm83_cpu.c:376`); docboy's held-out `dma_stop_during_transfer_timing_round1/2` cover DMA in STOP, so it is left for that run rather than debugged now. |
| 2026-12-05 | D6, fourth step, independent review. Blocker applied: with the LCD on in STOP, SameBoy hands over its DMG palette's entry 0, the raw shade 0, not BGP's colour 0 (`GB_update_dmg_palette`, `display.c:13-28`; BGP applied per pixel, `:1243`); the frames now match from frame 334 with BGP `$1B` (`sameboy_frames_stop-frames`), D9 and M6 are corrected, and `test_ppu_frozen` uses BGP `$1B` over a pre-filled frame. Suggestions applied: three synthetic ROMs in `tools/sameboy-compare/stop_rom.c` (designs from the review), compared with SameBoy: `stop-wake` reads `LY`, `STAT`, `DIV`, `TIMA`, `IF` and `JOYP` right after three wakes (IME clear, set, set by the `EI` before `STOP`), which a PPU running in STOP, the hold with IME set and the frozen counter each turn red; `stop-halt-dma` reads `$FE00` at every NOP from 144 to 163 after an OAM DMA that STOP's HALT branch interrupts, which the missing line-low DMA step and halting after the second byte each turn red. The DMA step of the wake from STOP mode is still pinned only by the unit tests: DMA in STOP is the open item above, for the held-out run. |
| 2026-12-06 | D6, fifth step: closing. `sameboy-compare` takes `--rom-sha256`, as `gb-romtest` does, so Alleyway is named by its hash (rule 10); `sameboy_frames_alleyway` finds no differing frame in 4,000 on the maintainer's Mac. Held-out run: five of six pass on the first run; `dma_stop_during_transfer_timing_round1` fails as SameBoy does. D15 (maintainer's decision): the OAM DMA stays frozen through the 8 wake clocks, which docboy's two hardware-verified ROMs need and no `sameboy-compare` run of the gate sees; all six pass. Dossier review done (above). |
| 2026-12-06 | PR #86 independent review: no blocker. D15 classified as an adopted mechanism, not a hack (maintainer's decision, S1); `dma_frozen_and_woken`'s comment says its split is a choice (S2). Alleyway confirmed on the maintainer's Mac with D15. |
| 2026-12-06 | Phase 6 closed by the maintainer: every gate criterion met (PR #86); phase 7 active. docboy's six held-out ROMs now run as gate tests. Blargg `oam_bug/7-timing_effect`'s `sameboy-compare` run returns to 10,000,000 instructions in phase 8 (D8, amended). |
| 2026-12-27 | D16 (maintainer's decision): the interrupt's filter, four samples of "some line is low", from the DMG-CPU B's netlist. gbc-hw-tests' `joy_interrupt_manual_delay`, `EXPECT fail` since phase 16, passes. Outside phase 17, in a thread of its own. Corrected with it: what docboy's four `joypad_interrupt_timing_manual` ROMs do ("Held-out run"). |

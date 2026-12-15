# Phase 14 research dossier — Game Link

This is the phase 14 dossier required by the phase cycle in `AGENTS.md`. It
is written before any phase 14 code and reviewed by the maintainer first.
It describes the link port and the cable between two consoles, how SameBoy,
docboy, GBE+ and gb-cycle model them, the measurements taken for this
dossier (the speed of one core and of several run together among them),
the decisions proposed to the maintainer (D-numbers) and the questions put
to the maintainer one at a time (Q-numbers).

**Status: reviewed by the maintainer, 2026-12-14; the addendum of D12 decided 2026-12-15.** Q1–Q8 are decided
(decision log). D1–D3 come from the roadmap and from the maintainer's
instructions. D4, D10, D13 and D14 are proposals, confirmed one at a time
when the code starts.

It absorbs `docs/research/link-performance-notes.md` for what concerns
phase 14: every claim that note marked *unverified* about the Game Link is
checked here ("Measurements", "How the others link two consoles"). The
note stays for phases 15, 17 and 20.

Metaphor: two people on a seesaw. One of them pushes (the console with the
internal clock), and at each push both move at once: one bit goes each
way. The other can only wait to be pushed. The cable is the plank, and it
holds nothing. The emulator's question is not the seesaw but the two
clocks on the wall: each console lives in its own time, and the host must
keep the two times close enough that a push arrives when it should.

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| SameBoy | `ea667ad79aa28409f034b1fd6da7304e1844750d` | `GB_serial_master_edge()`, `GB_set_internal_div_counter()` (`Core/timing.c`); the `SC` write (`Core/memory.c`); `GB_serial_get_data_bit()`, `GB_serial_set_data_bit()`, `GB_disconnect_serial()` (`Core/gb.c`); how its frontends link two consoles: `libretro/libretro.c` (`serial_start1`, `serial_end1`, `retro_run()`), `Cocoa/Document.m` (`run`, `_linkCableBitStart`, `_linkCableBitEnd`) |
| docboy | `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `src/docboy/docboy/serial/serial.cpp`, `endpoint.h`; its 78 DMG serial ROMs and 8 serial interrupt ROMs (`tests/roms/dmg/docboy/serial/`, `interrupts/`), `tests/config/dmg.json`, and its two-player runner (`tests/testutils/testutils/runners.h`, `TwoPlayersFramebufferRunner`) |
| Pan Docs | "Serial Data Transfer (Link Cable)", "External Connectors", "INT $58" | Prose specification |
| GBE+ | `4db249feade51e827d9690b28106b1273f2feebe` | `src/dmg/sio.cpp` (`send_byte()`, `receive_byte()`), the hard sync in `src/dmg/core.cpp` |
| gb-cycle | `docs/hardware/SERIAL.md`, `docs/hardware/LINK.md`, `crates/gb-core/src/link/session.rs` on the maintainer's machine | An oracle for peripherals, read and never copied; its link session also as a lesson on speed (`AGENTS.md`, oracles) |
| c-sp game-boy-test-roms | v7.0 | Mooneye `acceptance/serial/boot_sclk_align-dmgABCmgb`, already in the gate of phase 3 |

## Where gb-c stands

Measured on `main` at `78b447e`, preset `release`.

- **The port has an internal clock only.** `src/core/serial.c` (130 lines
  with its header, of 500) shifts one bit for every two falling edges of
  counter bit 7, as SameBoy and docboy do (`docs/research/phase-3.md`, M6,
  D3). A transfer that selects the external clock never ends. The bits
  shifted in are 1.
- **The clock is already a divider of the system counter.**
  `gb_timer_set_counter()` (`src/core/timer.c`) calls
  `gb_serial_counter_edge()` on a falling edge of one bit of the 16-bit
  counter, so a `DIV` write moves the serial clock too. This is what the
  roadmap asks for phase 15, which only has to choose bit 2 instead of bit
  7 when `SC` bit 1 is set (SameBoy `serial_mask`, `Core/memory.c`).
- **The frontend sees bytes, not bits.** `gb_callbacks.serial_byte` is
  called at the eighth bit and its return value replaces `SB`. Its only
  user is `gb-romtest` (the `serial` detector and Blargg's ROMs) and one
  unit test.
- **docboy's serial ROMs, never registered, almost all pass.** Run on
  today's core with `gb-romtest` (result byte `$FFF0`, no boot ROM): 81 of
  the 83 single-console ROMs (75 in `serial/`, 8 in `interrupts/`) pass.
  SameBoy passes 82, run with a probe built outside the repository. The
  two that gb-c fails:
  - `serial_abort_to_81_sc_round1` fails on SameBoy too. docboy's model
    differs on what an `SC` write does to a running transfer (M7).
  - `serial_timing_change_sb_during_transfer_sb_round2` fails only under
    `gb-romtest`: `tools/sameboy-compare compare` finds no divergence on it
    in 2,255,349 instructions from `$0000`. The cause is the byte
    callback, whose `$FF` replaces an `SB` that the ROM wrote in the
    middle of the transfer. It is the artefact D3 of phase 3 recorded, now
    seen by a test (D5).
- **Room in the core's files:** `serial.c` 130 of 500, `state.c` 579 of
  600. `state.c` is the tight one (D9).

## Measurements: the speed of one core and of several

The roadmap asks to measure one core against real time before the phase
starts, on a commercial ROM. A throwaway probe outside the repository
(`linkbench.c`, kept in the project's shared files) links `libgb_core.a`
of the `release` preset (`-O3`), runs with the DMG boot ROM, no audio
callback and a lent framebuffer, and times five ways of running:

1. one core with `gb_run_frame()`;
2. one core with `gb_step()`, one instruction a call;
3. N cores, a whole frame each in turn (the cores never meet);
4. N cores, a line (456 clocks) each in turn;
5. N cores, the one that is behind runs one instruction: the rule of
   SameBoy's frontends (below).

**Cloud container** (Intel Xeon at 2.30 GHz, GCC), times real time, per
core:

| Way of running | `dmg-acid2`, 6,000 frames | Blargg `cpu_instrs`, 3,000 frames |
|---|---|---|
| 1 core, `gb_run_frame()` | 24.4× | 33.5× |
| 1 core, `gb_step()` | 20.4× | 29.2× |
| 2 cores, a frame in turn | 12.5× | 16.4× |
| 2 cores, a line in turn | 10.2× | 14.6× |
| 2 cores, an instruction in turn | 9.8× | 13.8× |
| 4 cores, a frame in turn | 6.2× | 8.4× |
| 4 cores, a line in turn | 5.2× | 7.4× |
| 4 cores, an instruction in turn | 5.0× | 7.3× |

SameBoy at its pin, on the same machine and ROMs, with a second probe:
one core 21.2× and 29.1×; two cores under its own rule 11.3× and 15.0×
each.

**The maintainer's machine** (Apple M4, Apple Clang 21, `main` at
`78b447e`), three commercial ROMs from power-on with no input, 6,000
frames each, times real time, per core:

| Way of running | Zelda: Link's Awakening | Pokémon Azul | Tetris |
|---|---|---|---|
| 1 core, `gb_run_frame()` | 18.3× | 17.9× | 19.0× |
| 1 core, `gb_step()` | 15.3× | 14.3× | 16.5× |
| 2 cores, a frame in turn | 9.2× | 8.7× | 9.9× |
| 2 cores, a line in turn | 7.7× | 7.1× | 8.4× |
| 2 cores, an instruction in turn | 7.6× | 6.9× | 8.3× |
| 4 cores, a frame in turn | 4.7× | 4.4× | 4.9× |
| 4 cores, a line in turn | 3.9× | 3.6× | 4.1× |
| 4 cores, an instruction in turn | 3.8× | 3.4× | 4.2× |

One pass for each ROM, on a machine that was not idle (other builds were
running), so the figures are a floor, not a best case.

What the figures say:

- **A second console costs what a console costs.** Two cores run at half
  the speed of one, four at a quarter. Nothing else is lost.
- **Meeting at every instruction costs about a fifth**, not an order of
  magnitude: 7.6× against 9.2× on Zelda, 9.8× against 12.5× on
  `dmg-acid2`. Most of it is `gb_step()` itself (15.3× against 18.3× with
  one core on Zelda), not the switching between cores. Meeting once a line
  gains almost nothing over meeting at every instruction.
- **A commercial game is heavier than a test ROM.** One core runs a game
  at 18× to 19× on the maintainer's machine, below what the test ROMs gave
  in the cloud.
- **Phase 14's target is met with the simplest rule.** Two linked DMGs run
  at 6.9× to 8.3× each on the maintainer's machine, above the comfortable
  5×, and gb-c is on par with SameBoy, which links two consoles at full
  speed with this rule.
- **Phase 17's target is not met yet.** Four cores run at 3.4× to 4.2×
  each, around the bare minimum of 4× and far from the comfortable 10×.
  The cost is the cores themselves (4.4× to 4.9× with whole frames in
  turn), not the rule that joins them, so the answer is a profile of one
  core, which the note asks for before any adapter code. It is recorded
  for phase 17's dossier and is outside this phase.

## Mechanisms in scope

### M1. The port and the cable

The port has three signals: the clock (SCK), data out (SOUT) and data in
(SIN) (Pan Docs, "External Connectors"). `SB` (`$FF01`) is the shift
register. `SC` (`$FF02`) bit 7 starts a transfer and reads 1 while it
runs; bit 0 chooses the clock: 1 internal, 0 external. The DMG-04 cable
crosses the data lines (each SOUT to the other SIN) and joins the clocks.
It is passive: it holds no state and has no protocol.

### M2. The internal clock (built in phase 3)

A divide-by-two stage toggles on each falling edge of counter bit 7; its
falling edge shifts a bit, so a bit takes 512 clocks (8,192 Hz) and a byte
4,096. The counter runs freely, so the bits fall on fixed counter values
and a `DIV` write moves them. An `SC` write drives the stage low, and if it
was high that is a falling edge taken with the old `SC` (SameBoy
`Core/memory.c`, `GB_IO_SC`; `src/core/serial.c`).

### M3. The external clock

With `SC` bit 0 clear the port does not clock itself: each pulse on SCK
from the other side shifts one bit. With nothing connected no pulse ever
arrives and the transfer never ends (docboy
`serial_transfer_slave_clock_never_ends`, which passes today). After the
eighth pulse `SC` bit 7 clears and `IF` bit 3 is set, as with the internal
clock.

**SameBoy and docboy disagree on a pulse that arrives with `SC` bit 7
clear.** SameBoy drops it: `GB_serial_set_data_bit()` returns at once
("Serial disabled"), and `GB_serial_get_data_bit()` answers 0. docboy
shifts `SB`, counts the bit and raises the interrupt at the eighth,
whatever `SC` holds (`Serial::serial_write_bit()`). docboy has a ROM pair
for each reading, and they were run for this dossier on two linked
SameBoys under libretro's rule:

| Pair | docboy | Two linked SameBoys |
|---|---|---|
| `serial_two_players_basic_transfer_master` + `..._slave` (the slave writes `SC` = `$80`) | both screens OK | both screens OK |
| `serial_two_players_basic_transfer_master` + `..._slave_sc_00` (the slave writes `SC` = `$00`) | both screens OK | neither finishes |

docboy's source says of its own link model "Need second GameBoy to test
it" in three places, so its pairs are not known to be verified on two
consoles. Pan Docs says the slave sets bit 7 and waits. gb-cycle follows
Pan Docs and lists docboy's `sc_00` row as an open conflict in its
`docs/TODO.md`. This was Q2.

Maintainer's decision, 2026-12-14: SameBoy's reading. A pulse that arrives
with `SC` bit 7 clear is dropped, and docboy's `sc_00` pair is registered
`EXPECT fail`, with this section as its analysis.

### M4. When a bit goes out and when it comes in

SameBoy gives the master two moments for each bit:

- **start**: the bit the master puts on SOUT, `SB` bit 7. It is called at
  the `SC` write that starts a transfer on the internal clock, and after
  each shift but the eighth.
- **end**: the falling edge of the divide-by-two stage. `SB` shifts left
  and the bit read on SIN enters at bit 0.

The slave has no moments of its own. At the master's **end** the host
reads the slave's `SB` bit 7 (`GB_serial_get_data_bit()`), which is the
master's incoming bit, and then gives the slave one pulse with the bit the
master latched at **start** (`GB_serial_set_data_bit()`). So the master's
outgoing bit is fixed at start, and an `SB` write by the master in the
middle of a bit does not change it; the slave's is read at the end.

docboy reads both bits at the end, from each side's `SB` bit 7 at that
moment, and its source marks the choice as untested. The two models differ
only when the master writes `SB` in the middle of a bit.

Both exchange the bit in an instant. Neither models the two edges of the
real clock (SOUT changes on the falling edge and SIN is read on the rising
one, half a bit later).

### M5. Nothing connected

The bits shifted in are 1 on the master; the slave never shifts. SameBoy
(no callback), docboy (no endpoint) and gb-c today agree.

### M6. Two masters, or two slaves

Two slaves wait for ever. With two masters each console clocks its own
transfer. In SameBoy each master's **end** asks the other side for a bit
and gives it a pulse; both calls find the other on its internal clock, log
it, answer 1 and change nothing. So each master reads `$FF` and the cable
carries nothing, but for the last bit of the console that ends second,
which step 1's bench measured ("Step 1 as built", Q9). gb-cycle has the same policy (`LINK.md`: "unsupported /
undefined"). On hardware two outputs drive the clock line against each
other; no source read describes the result.

Maintainer's decision, 2026-12-14 (Q9): SameBoy's result is copied, the
`$FE` of the console that ends second with it. It needs no case of its
own: it is what the cable gives when it is written as SameBoy's ("Step 3
as built").

### M7. `SC` and `SB` written in the middle of a transfer

docboy's ROMs cover the single-console cases: aborts (`serial_abort_*`),
restarts, a change from master to slave and back, `SB` written during the
transfer, `DIV` reset before and during it. gb-c passes all of them but
`serial_abort_to_81_sc_round1`, which SameBoy fails too: SameBoy's
divide-by-two stage runs freely and an `SC` write is an edge of it, while
docboy's stage counts only while a master transfer runs and an `SC` write
restarts it (`Serial::write_sc()`). SameBoy marks two cases as unknown in
its own source: "What happens when starting a transfer during external
clock?" and the other side's clock affecting what it calls zombie serial
clocking.

### M8. `STOP`

The counter freezes in `STOP` (phase 6), so a master's clock stops and its
transfer waits. A slave in `STOP` still takes pulses in SameBoy:
`GB_serial_set_data_bit()` does not look at the CPU. The eighth sets `IF`
bit 3, which does not wake a stopped CPU (only a selected joypad line
does; phase 6). gb-cycle drops pulses that arrive in `STOP`.

### M9. Which models have the port

The DMG, the Pocket and the Light have it, and so does the SGB2. The SGB
has no connector. Every model with the port runs at 4,194,304 Hz, so two
linked consoles of this phase always count the same clocks a second.
SameBoy's Cocoa frontend links any two documents and weighs each one's
clocks by the other's rate (`multiplication_table_for_frequency()`), which
matters only for an SGB or, later, for a CGB in double speed.

### M10. Keeping two consoles in step

Each core has its own count of clocks. A pulse from the master must reach
the slave when the slave's count is the master's, or close to it. Three
ways were found (next section): every clock (gb-cycle, docboy's test
runner), every instruction (SameBoy), and a network message for every byte
(GBE+).

SameBoy's rule, in `libretro.c` and in `Document.m`:

```c
if (delta >= 0) delta -= GB_run(&gameboy[0]);
else            delta += GB_run(&gameboy[1]);
```

`GB_run()` runs one instruction and returns its clocks. The console that
is behind runs next, so the two counts never differ by more than one
instruction, 24 clocks at most. The bit moves inside the master's call,
at once, into a slave that stands between two instructions.

### M11. Save states and rewind with two consoles

A session's state is the state of both cores at the same moment, plus
whatever the host holds for the cable. In SameBoy the cable's only state
is the bit latched at **start**, kept by the frontend (`bit_to_send1`,
`_linkCableBit`), outside any save state.

## How the others link two consoles

- **SameBoy.** One process, two cores, the rule of M10. The note's
  *unverified* claim, that SameBoy "runs each core ahead and aligns them at
  serial events", is **rejected**: it meets at every instruction. That
  costs little because switching cores is two function calls, and the
  measurements above put it at about a fifth.
- **docboy.** Its emulator links two instances through `ISerialEndpoint`
  (`serial_read_bit()`, `serial_write_bit()`); its two-player test runner
  runs the second core one M-cycle for every M-cycle of the first
  (`on_cycle()`).
- **GBE+.** Two processes joined by a network socket. A whole byte travels
  at once (`send_byte()` blocks until the other side answers with its
  `SB`), and a "hard sync" stops each instance every so many cycles until
  the other reports. It is a model for play over a network, not for
  timing.
- **gb-cycle.** The note's *unverified* suspicion is **confirmed by
  reading**, not by a profile: its linked session advances every machine
  through every scheduler phase on every T-cycle
  (`LinkedMachines::advance_t_cycle_with_observer()`, "shared T-cycle
  timeline" in `LINK.md`). That is lockstep between consoles, on top of
  the lockstep inside each one.

## Pitfalls gb-cycle hit (lessons only)

- **Lockstep between consoles**, above. gb-c's cores advance in blocks and
  meet between instructions.
- **A serial divider of its own**, which a `DIV` write does not move
  (`SERIAL.md`). Pan Docs, SameBoy and docboy derive the clock from the
  system counter, as gb-c does (`docs/research/phase-3.md`, D3).
- **A staged outgoing byte apart from `SB`**, sent again when the game does
  not rewrite `SB` (`SERIAL.md`, `LINK.md`). In SameBoy and docboy `SB` is
  the shift register and nothing else: after a transfer it holds what came
  in, and that is what the next transfer sends. Not adopted.
- **Layers worth keeping**: serial hardware, endpoint, attachment (cable,
  printer, adapter), linked session. D3 of phase 3 already points at them.

## Decisions

### D1. Scope (maintainer, roadmap)

The serial port with an external clock, and two `gb_core_t` instances
linked through the public API with a bit-level endpoint, an SGB2 linked
to a DMG among the cases. The Four Player Adapter is phase 17, the Printer
phase 18, the CGB's fast clock phase 15.

### D2. SameBoy is the default (maintainer)

Where a choice is open, gb-c does what SameBoy does. Every difference from
SameBoy noted in this dossier says which kind it is: (a) internal to how
SameBoy works, or (b) one that takes gb-c away from SameBoy and from the
hardware (maintainer's rule, 2026-12-13).

### D3. The serial clock is a divider of the system clock (maintainer, 2026-12-12)

Already so (above). Phase 14 adds no clock of its own, and writes the bit
the divider watches as one named place, so phase 15 changes that place
alone.

### D4. The endpoint is SameBoy's, bit by bit (confirmed)

In `gb_callbacks`:

- `serial_bit_start(user, bit)`: the port, on its internal clock, puts
  `bit` on SOUT (M4, start).
- `serial_bit_end(user)`: the internal clock's edge; returns the bit on
  SIN (M4, end). With no callback the bit is 1.

In the API, for whoever stands on the far side:

- `gb_serial_out(gb)`: the bit the port would give to an external clock
  (`GB_serial_get_data_bit()`).
- `gb_serial_clock(gb, bit)`: one external clock pulse with `bit` on SIN
  (`GB_serial_set_data_bit()`).

The two calls may be made on a core from inside another core's callback:
that core is between two instructions, not running. Names are settled
when the code starts. Confirmed as written by the maintainer, 2026-12-14.

### D5. The byte callback goes (Q4, decided)

`serial_byte` is removed. Its return value replacing `SB` is not hardware
and makes a docboy ROM fail (above). `gb-romtest`'s `serial` detector
gathers the bytes from `serial_bit_start`, in the benches' shared code.
The API is 0.x. Maintainer's decision, 2026-12-14.

### D6. The cable and the session are a library outside the core (Q3, decided)

`src/link/` with `include/gb/gb_link.h`, in portable C with no allocation,
as `src/audio/` and `src/sgb/` are. It holds the cable (the bit latched at
start for each side, M4) and the session: the rule that says which core
runs next (D7). The core knows nothing of a second core. The player, the
headless mode and the benches all use the same library, so what the tests
measure is what the player runs. Phase 17's adapter and phase 18's printer
attach at the same seam. Maintainer's decision, 2026-12-14.

### D7. The cores meet at every instruction, as SameBoy's (Q1, decided)

The session runs one instruction of the core that is behind (M10). The
roadmap says the cores meet "only at serial events, never at every cycle".
The measurements show that meeting at every instruction costs about a
fifth and meets the targets, and it is the only rule that can be compared
with SameBoy bit for bit. Meeting only at serial events cannot be exact
without knowing the future: a slave that has run ahead cannot take a pulse
in its past, and a console may start a transfer at any instruction.
Maintainer's decision, 2026-12-14: the rule is SameBoy's, and the roadmap's
sentence is amended to say "at every instruction, never at every cycle".

### D8. Only models with the port are linked (Q7, decided)

The library links the DMG-0, DMG-B (and A), DMG-C, MGB (and MGL) and SGB2.
It refuses an SGB on the NTSC or PAL clock, which has no connector. Kind
(a): SameBoy's frontends link any two consoles, a freedom of its
frontend, not a behaviour of its core. Every model linked runs at
4,194,304 Hz, so the session compares plain clock counts, as libretro's
rule does. The gate has an SGB2 linked to a DMG. Maintainer's decision,
2026-12-14.

### D9. Save states (Q8, decided)

The core gains no state: the port's state is `SB`, `SC`, the stage and the
bit count, all saved since phase 11. The cable's two latched bits are the
library's state, a block of its own in the envelope that only a linked
session's state has, as the SGB library's is (`docs/research/phase-13.md`,
D15). A single console's state keeps its bytes, its version and its
committed digests. A session's state is both cores' states and the cable's
block, taken between two instructions of the session. The rewind and the
slots of a session in the player belong to the addendum of D12.
Maintainer's decision, 2026-12-14.

### D10. The bench

- `gb-romtest` takes a second ROM (`--rom2`) with its own model, detector
  and input script, and runs both through the library.
- `tools/sameboy-compare link`: two gb-c cores against two SameBoys under
  the same rule, comparing both traces, or both pictures frame by frame.
- Synthetic ROM pairs, as earlier phases made theirs: a transfer at every
  phase of the slave's instruction; `SB` written in the middle of a bit by
  each side; a slave that arms late; `SC` rewritten by each side in the
  middle; two masters; two slaves; either side in `STOP`. Each case of
  M3, M4, M6 and M8 has a pair that turns red without it.
- A small speed bench kept in the repository (`tools/`), not a CI test:
  CI machines vary, so the figure is read on the maintainer's machine at
  closing.

Confirmed as written by the maintainer, 2026-12-14, the speed bench
outside CI's tests.

### D11. Test lists

Gate: docboy `serial/` (75 single-console ROMs) and `interrupts/serial_*`
(8), with `serial_abort_to_81_sc_round1` registered `EXPECT fail` as
SameBoy fails it; docboy's two-player pair with `SC` = `$80`; the pair
with `SC` = `$00` registered `EXPECT fail` (Q2). Mooneye `boot_sclk_align` stays. Commercial ROMs (Q6; maintainer's decision, 2026-12-14), local, `skipped`
in CI, both pictures compared frame by frame with two linked SameBoys
under the same rule, each side with its own input script and a frame count
fixed when measured:

- Gate: Tetris and Dr. Mario in their two-player modes, and a trade
  between Pokémon Roja and Pokémon Azul, the case the maintainer saw fail
  in gb-cycle. The trade starts from two `.sav` files the maintainer
  provides, since the Cable Club cannot be reached from a new game.
- Held-out: Tennis, F-1 Race (its two-player mode by cable), Street
  Fighter II, Wario Blast and Faceball 2000.

### D12. The SDL3 player: two windows, in a second part (Q5, decided)

Maintainer's decision, 2026-12-14. Each linked console has a window of its
own, as SameBoy's Cocoa frontend gives each a document, and each opens its
own ROM: the two games often differ (two Pokémon versions). One window
with both pictures was tried in gb-cycle and was confusing. The window
that has the focus takes the usual controls (the keyboard or the first
gamepad), so a trade is played by switching windows, and a setting assigns
a control (keyboard, gamepad 1 to 4) to each player for games both play at
once; phase 13's players 2 to 4 of the SGB move to the same setting.
Phase 17 chooses again between one window and several, since its four
consoles always run the same ROM.

This is a large change to a player built around one core and one window,
so the phase has two parts with one gate. The first is the link itself,
judged by the benches and the headless mode (steps 1 to 4 of D14). The
second is the player (step 5). Its details (the windows, the focus, the
sound of two consoles, pause, rewind and the slots of a session, the
controls setting) are written as an addendum to this dossier, with its own
questions, once the first part is merged and the library can be read.

### D13. Budgets

`serial.c` stays within its 500 lines. A new strict row for the link
library, 400 lines. `state.c` is not touched (D9). Confirmed as written
by the maintainer, 2026-12-14.

### D14. Order of the work

1. Lists and bench: docboy's ROMs registered and pending, `--rom2`,
   `sameboy-compare link`, the synthetic pairs.
2. The core: the bit endpoint, the external clock, the byte callback
   removed.
3. The library: cable and session.
4. Save states of a session, and the headless mode with two consoles.
   Here the first part ends. Step 4b, a change of its own after it
   (maintainer's decision, 2026-12-14): the session's call that counts
   clocks a console did not run, and the comparison of an SGB2 with its
   host linked to a DMG ("Step 3 as built"); until then the headless mode
   and the benches' states refuse a linked SGB2.
5. Second part: the addendum of D12, then the SDL3 player with its two
   windows and the controls setting.
6. Closing: commercial ROMs, the speed read on the maintainer's machine,
   dossier review, held-out.

Confirmed by the maintainer, 2026-12-14, with the bench landing in parts,
since step 1 asks for a bench of two linked gb-c cores before the
endpoint (step 2) and the library (step 3) exist. Step 1 lands the lists,
the second console of `gb-romtest`, the synthetic pairs and the SameBoy
side of `sameboy-compare link`, two linked SameBoys, with the tool's own
tests of it; the comparisons that need gb-c's cable are registered
pending. No stand-in cable is written into the bench: the two gb-c cores
run with nothing plugged in until step 3 joins them with the library
itself, so what the tests measure is never a cable the player does not
run (D6).

## Open questions (put to the maintainer one at a time)

- **Q1.** How the two cores are kept in step (D7). Decided: at every
  instruction, as SameBoy's.
- **Q2.** A pulse that arrives with `SC` bit 7 clear: SameBoy or docboy
  (M3). Decided: dropped, as SameBoy's.
- **Q3.** Where the cable and the session live (D6). Decided: a library
  of its own, `src/link/`.
- **Q4.** The byte callback (D5). Decided: removed.
- **Q5.** The SDL3 player's link session (D12). Decided: two windows, in
  a second part of the phase.
- **Q6.** The commercial ROMs and the held-out tests. Decided (D11).
- **Q7.** The SGB2 and the models that may be linked (D8). Decided: only
  the models with the port.
- **Q8.** Save states and rewind in a linked session (D9). Decided: the
  cable's state is a block of its own in the envelope.
- **Q9.** Two masters: the console that ends its byte second reads `$FE`
  on two linked SameBoys ("Step 1 as built"). Decided: copied, so that
  the pair agrees with SameBoy bit for bit (M6).

## Decision log

| Date | Decision | By |
|---|---|---|
| 2026-12-02 | The byte callback is replaced by a bit-level endpoint in the Game Link phase (`phase-3.md`, D3) | Maintainer |
| 2026-12-10 | One core's speed is measured before the phase starts (`link-performance-notes.md`) | Maintainer |
| 2026-12-12 | The serial clock is a divider of the system clock (D3) | Maintainer |
| 2026-12-14 | Q1: the cores meet at every instruction, as SameBoy's (D7) | Maintainer |
| 2026-12-14 | Q2: an external pulse with `SC` bit 7 clear is dropped, as SameBoy's (M3) | Maintainer |
| 2026-12-14 | Q3: the cable and the session are a library outside the core, `src/link/` (D6) | Maintainer |
| 2026-12-14 | Q4: the byte callback `serial_byte` is removed (D5) | Maintainer |
| 2026-12-14 | Q7: only the models with the port are linked; an SGB on the NTSC or PAL clock is refused (D8) | Maintainer |
| 2026-12-14 | Q6: gate Tetris, Dr. Mario and a Pokémon Roja with Azul trade; held-out Tennis, F-1 Race, Street Fighter II, Wario Blast, Faceball 2000 (D11) | Maintainer |
| 2026-12-14 | Q5: two windows, the focused one takes the usual controls, a setting assigns controls to players; the phase in two parts, the player second (D12) | Maintainer |
| 2026-12-14 | Q8: the cable's state is a block of its own in the envelope; the core's state, its version and its digests do not change (D9) | Maintainer |
| 2026-12-14 | D4 confirmed as written: the bit endpoint, SameBoy's two moments and the two calls for the far side | Maintainer |
| 2026-12-14 | D10 confirmed as written: the bench, the speed bench outside CI's tests | Maintainer |
| 2026-12-14 | D13 confirmed as written: `serial.c` 500, the link library 400, `state.c` untouched | Maintainer |
| 2026-12-14 | D14 confirmed, the bench landing in parts: step 1 the lists, the pairs and the SameBoy side; gb-c's side joins in steps 2 and 3, with no stand-in cable | Maintainer |
| 2026-12-14 | Q9: with two masters the console that ends second reads `$FE`, as on two linked SameBoys (M6, "Step 3 as built") | Maintainer |
| 2026-12-14 | The SGB2 with its host in a session (the call for clocks not run, and its comparison) is step 4b, a change apart; step 4 refuses a linked SGB2 in the headless mode and in the benches' states (D14, "Step 4 as built") | Maintainer |
| 2026-12-15 | The clocks a held console has run of its frame are kept in the link library and saved in the cable's block, version 2, not in the Super Game Boy library nor outside any state ("Step 4b as built") | Maintainer |
| 2026-12-14 | The field `sent` stays in `gb_serial` and in the state though nothing reads it since the byte callback went, so a state keeps its format and its digests ("Step 2 as built") | Maintainer |
| 2026-12-15 | Addendum of D12, A1: the SDL3 frontend's budget is split by what the code is for before its figure is raised: the headless mode a row of 1,200 lines, the linked pair a file and a row of 500, the player stays at 7,000 | Maintainer |
| 2026-12-15 | A2: the second console is opened from the menu ("Link cable", with the dialog for its ROM) and from the command line (`--link ROM2`) | Maintainer |
| 2026-12-15 | A3: both consoles sound, each window with its own audio stream and its own mute, as SameBoy's; console 1 paces the session | Maintainer |
| 2026-12-15 | A3, amended after the maintainer's first trial: the second window starts muted and says so, the mute hotkey turns its sound on | Maintainer |
| 2026-12-15 | A4: pause and fast forward are the session's; a reset is the focused console's alone, the cable stays plugged, and an SGB2's held clocks are cleared | Maintainer |
| 2026-12-15 | A5: no rewind while the cable is plugged, as SameBoy's | Maintainer |
| 2026-12-15 | A6: the slots are each console's own, as SameBoy's: a window saves and loads its console alone | Maintainer |
| 2026-12-15 | A7: a setting per player, "Auto", the keyboard or a gamepad; with "Auto" the keyboard and the first gamepad play the focused window and the second gamepad plays console 2, as it plays an SGB's second controller | Maintainer |
| 2026-12-15 | A8: when both consoles open the same ROM file, console 2 keeps its game in `rom.sa2`, mGBA's name, and its slots in `rom.sa2.s0` to `rom.sa2.s9` | Maintainer |
| 2026-12-15 | The second part's checklist passed on the maintainer's machine, every line ("The maintainer's checklist for the second part") | Maintainer |
| 2026-12-15 | The held-out five are run at closing; five of five match on their first run and are gate tests from then on ("Held-out run") | Maintainer |
| 2026-12-15 | The thirteen differences from SameBoy not yet decided, all of kind (a), are each left as they are and documented; the lead in plain clocks is looked at again in phase 15 ("The differences from SameBoy, one at a time") | Maintainer |
| 2026-12-15 | Phase 14 is closed: every criterion of its gate is met ("Closing review") | Maintainer |

## Step 1 as built: lists and bench

No file of the core changes in this step.

**Lists.** docboy's 75 single-console `serial/` ROMs and its eight
`interrupts/serial_*` are registered (`tests/roms/docboy.cmake`), fetched
by SHA-256 from the pinned commit, with a budget of 60 frames: each
writes its result within two frames of the handoff. 81 pass on the core
as phase 13 left it and are gate tests at once.
`serial_abort_to_81_sc_round1` is `EXPECT fail` (M7).
`serial_timing_change_sb_during_transfer_sb_round2` is pending until the
byte callback goes (D5; step 2). The two pairs are registered with two
consoles: the one with `SC` = `$80` pending, the one with `SC` = `$00`
`EXPECT fail` (M3). Two linked SameBoys show `ok.png` on both screens of
the first within ten frames of the handoff, and on neither screen of the
second 860 frames after it.

**`gb-romtest --rom2`.** The options after `--rom2 FILE` are the second
console's: its model, boot ROM, detector, stop condition, reference and
input script. Each console is judged by its own detector and the run
passes only when both do. `gb_rom_test()` takes the same as `SECOND_*`
keywords. Until the library lands the two consoles run one after the
other, each alone. The hashes and the state round trip take one console
until step 4.

**`sameboy-compare link`.** The left side is two SameBoys joined by the
cable of SameBoy's own frontend for two consoles (`libretro/libretro.c`,
lines 336-359) and run by its rule, the console that is behind runs one
instruction (lines 1484-1492). The right side is two gb-c cores, each
alone until steps 2 and 3. It compares the trace of each console with the
same console's on the other side, from the handoff, or the two pictures
frame by frame from power-on. `--right sameboy` and `--right
sameboy-unlinked` put two more SameBoys on the right, with and without a
cable, for the tool's own tests. One of them pins the SameBoy side to a
result that is not its own: docboy's pair on two linked SameBoys must
show `ok.png` on both screens, which a cable that carries the wrong bit
does not. A pair of two models traces from power-on (`--from 0000`), so
that `CY` counts from the same instant on both consoles. The tool refuses
an SGB on the NTSC or PAL clock, as the library will (D8).

One difference from SameBoy's frontend, kind (a), internal to how SameBoy
works: libretro starts its count of how far one console is ahead anew at
every frame, and the bench compares the two clocks since power-on. What
one console has run past the other at a frame's end is forgotten there
and kept here. The order is observable: the review of this step ran the
pairs under other rules, and ten of the twelve diverge when the second
console runs first on level clocks, seven to ten when a console keeps
running until it leads by 8 to 1,024 ticks. So the pairs pin the rule,
and the variant gb-c's library copies in step 3 is this bench's.

**Synthetic pairs** (`tools/sameboy-compare/link_rom.h`). Both consoles
run the same code with other constants, in rounds of the same length, and
read `SB`, `SC` and `IF` into registers again and again, so the traces
show each bit as it lands:

| Pair | Case |
|---|---|
| `link-basic` | eight transfers, the slave one NOP later each round: a pulse at every phase of the slave's instruction (M3, M4) |
| `link-dropped` | the slave leaves `SC` bit 7 clear: its pulses are dropped and the master reads zeros (M3) |
| `link-late` | the slave arms in the middle of the byte (M3) |
| `link-sb-master`, `link-sb-slave` | `SB` written in the middle of a bit by each side (M4) |
| `link-sc-master`, `link-sc-slave` | `SC` rewritten in the middle by each side (M7) |
| `link-masters`, `link-slaves` | two masters, two slaves (M6) |
| `link-halt` | the slave halts until `IF` bit 3, as a game waits for its byte; also with an SGB2 as the slave and a DMG-B as the master (M9) |
| `link-stop-master`, `link-stop-slave` | either side in `STOP`, woken by its script (M8) |

Each is registered three times (`tests/sameboy-compare/link.cmake`): two
linked SameBoys against two more, which must agree; against two SameBoys
with no cable, which must diverge, so the pair is one the cable changes
(`link-slaves` alone agrees, having nothing to carry); and against gb-c,
the gate's comparison, pending but for `link-slaves`. A pending
comparison passes only on a reported divergence, so it turns red the day
it agrees and the change that lands the cable takes it off the list.

**A finding on two masters (M6, Q9).** With two masters on two linked
SameBoys the first console reads `$FF` and the second `$FE`. Both clock
their last bit in the same instant; the first console runs first, ends
its byte and clears `SC` bit 7, and the second one's last edge then asks
a console whose `SC` bit 7 is clear, which answers 0
(`GB_serial_get_data_bit()`, `Core/gb.c`, lines 1350-1362). With no
cable both read `$FF`. It comes from the order SameBoy's frontend runs
two consoles in, not from a mechanism of the port, and no source read
says what two masters do on hardware. gb-c does nothing about it yet;
whether the library copies it is Q9, for step 3, and it will be noted
then with its kind.

**The speed bench** (`tools/link-bench`, `gb-link-bench ROM FRAMES`):
one core a frame and an instruction a call, then two and four cores, in
turn and under the link's rule. It is built on every target and run by no
test.

## Step 2 as built: the bit endpoint

**The core** (`src/core/serial.c`, 197 lines with its header, of 500).
The port meets the far side as D4 says, with the names D4 proposed:

- `gb_callbacks.serial_bit_start(user, bit)` is called at the `SC` write
  that starts a transfer on the internal clock and after each shift but
  the eighth; never for an `SB` write (SameBoy `Core/memory.c`,
  lines 1757-1761; `GB_serial_master_edge()`, `Core/timing.c`,
  lines 260-265).
- `gb_callbacks.serial_bit_end(user)` is called at the internal clock's
  edge and its answer enters at `SB` bit 0; with no callback the bit
  is 1. The edge keeps SameBoy's order: the bit is counted (at the eighth
  `SC` bit 7 clears and `IF` bit 3 is set), `SB` moves left, the far side
  is asked, and then the next bit starts (lines 243-266). So inside the
  eighth call the console's own `SC` bit 7 is already clear, which is
  what makes the second of two masters read a 0 (Q9).
- `gb_serial_out(gb)` is `GB_serial_get_data_bit()` and
  `gb_serial_clock(gb, bit)` is `GB_serial_set_data_bit()` (`Core/gb.c`,
  lines 1350-1386): a pulse shifts a bit only with `SC` bit 7 set and
  bit 0 clear, and is dropped otherwise (M3, M6); the CPU is not looked
  at, so a console in `STOP` takes it (M8). An `SC` write restarts the
  count of bits on either clock (line 1748).

`serial_byte` is gone (D5), and with it the `$FF` that replaced `SB` at
the eighth bit. docboy's
`serial_timing_change_sb_during_transfer_sb_round2` passes and left the
pending list; the two-player pair stays there for the cable (step 3).
The serial clock is still `gb_timer_set_counter()`'s falling edge of
`SERIAL_CLOCK_BIT` (`src/core/timer.c`), the one named place D3 asks for.

**The bench.** `tools/common/serial_bits.c` gathers the bytes a console
sends from the two moments: it keeps the bit of each start and takes it
at the end that follows, as the far side of SameBoy's cable does
(`libretro/libretro.c`, `serial_start1()`, `serial_end1()`). A byte is
the last eight bits taken when the transfer ends, which the console
says: inside the end of its last bit `SC` bit 7 reads clear. The bench
does not count to eight by itself, since the port's count is not always
eight ends from a start: an `SC` write with the divide-by-two stage high
is an edge of its own, counted after the count was cleared, so the
transfer it starts ends seven edges later (`Core/memory.c`,
lines 1748-1754). The review of this step found it: a first version that
counted eight fell out of step for good on a ROM that rewrites `SC` in
the middle of a byte, where the byte callback it replaced did not.
`gb-romtest`'s `serial` detector is fed from it and answers 1 at each
end, nothing being connected.

**Tests.** `tests/unit/test_serial.c`: the two moments of the internal
clock (eight starts that spell the byte, the first at the `SC` write and
each other in the instant of the end before it, ends 512 clocks apart;
the end's bit entering `SB`; `SC` and `IF` as each end sees them, the
bit already counted; the order of the calls when `SC` is rewritten with
the stage high, an end, a start and the new transfer's start, and its
seven edges; no start for an `SB` write), the far side's
bit in each state of `SC`, a pulse that shifts, the eighth pulse's `SC`
and `IF`, a pulse dropped with `SC` bit 7 clear and one dropped on the
internal clock, the count restarted by an `SC` write, a console in
`HALT` woken by the eighth pulse and one in `STOP` that takes the pulses
and stays stopped. Eight of the first fourteen cases were red before the
change. Each condition of the endpoint was removed in turn and a case
turned red, and so does each of the two orders when it is swapped (the
bit counted after the far side is asked, the new transfer's start before
the write's edge), which the review found unpinned. `tests/romtest/test_serial_bits.c` covers the gathering. Every test
registered before this step keeps its verdict (preset `release` with the
SameBoy comparisons, 3,039 tests before and 3,040 after), the committed
state digests among them.

**Differences from SameBoy.** None of kind (b). Three of kind (a),
internal to how each core keeps its books:

- gb-c still keeps `sent`, the last eight bits shifted out, which the
  byte callback read and nothing reads now. It stays in `gb_serial` and
  in the state so that a single console's state keeps its bytes and its
  digests (D9); SameBoy has no such field. Dropping it is a change of the
  state's format. Maintainer's decision, 2026-12-14: it stays.
- SameBoy logs a pulse or a request that finds the port on its internal
  clock; gb-c drops it in silence.
- SameBoy's callbacks pass `bool`; gb-c's pass `int`, 0 or not 0, as
  the public header's other callbacks do (`rumble`'s `on`).

## Step 3 as built: the link library

**The library** (`src/link/link.c` with `include/gb/gb_link.h`, 182
lines of 400). It is SameBoy's frontend for two consoles
(`libretro/libretro.c`) rewritten, and holds no behaviour of the port:

- `gb_link_init(link, first, second)` joins two cores the caller owns.
  Each data line starts high (`bit_to_send1 = true`, line 336) and the
  two consoles level. It answers `GB_ERR_UNSUPPORTED` when either model
  has no link port (D8) and leaves the link untouched.
- **The cable** (lines 336-359). The frontend's two serial callbacks of
  each core call `gb_link_bit_start(link, console, bit)`, which keeps the
  bit, and `gb_link_bit_end(link, console)`, which reads the other
  console's bit (`gb_serial_out()`) and then gives it one pulse with the
  bit kept (`gb_serial_clock()`), in that order. The library sets no
  callback itself: a core has one `user` pointer for all of its
  callbacks, the frontend's, as with the Super Game Boy library.
- **The session** (lines 1484-1492). `gb_link_next(link)` names the
  console that runs next, the one behind, console 0 when they are level,
  and `gb_link_step(link)` runs one instruction of it. They are two
  calls because a bench or a player feeds a console its input between
  two instructions and must know which one is about to run. The library
  keeps how far console 1 is ahead of console 0, SameBoy's `delta`.

**The core's API gains one call**, `gb_get_model(gb)`, the model
`gb_init()` was given: the library reads it rather than trust what it is
told. No file of `src/core` but `gb.c`, the API's glue, changes.

**Two masters (M6, Q9).** Nothing was written for it. The core's edge
counts the bit and clears `SC` bit 7 before it asks the far side (step
2), and the cable asks the other console, whose `gb_serial_out()` is 0
with `SC` bit 7 clear. Console 0 runs first when the two are level, so
it ends first and reads `$FF`, and console 1's last edge then reads a 0:
`$FE`. Giving both `$FF` would have needed state in the cable to know
that the other console was a master a moment ago, with no source for it.

**The bench.** Every place that ran two gb-c cores now runs them through
the library, so no test measures a cable the player does not run (D6,
D14):

- `sameboy-compare link`: the right side is `gbsc_gbc_link()` and
  `gbsc_gbc_pair_step()` (`gbc_side.h`), and both sides go through the
  same queues of entries and frames (`link_main.c`, `pair_ops`). The
  thirteen pending comparisons agree and `gb_sc_link_pending` is empty:
  the twelve synthetic pairs over 20,000 entries of each console, the
  SGB2 with a DMG-B from power-on over 2,230,000, and docboy's pair over
  400 frames of both pictures.
- `gb-romtest --rom2`: the two consoles run under the session. Each is
  judged where its own run ends and runs on, still plugged in, until the
  other's ends too. docboy's pair with `SC` = `$80` shows `ok.png` on
  both screens and left `GB_ROM_PENDING`, which is empty again; the pair
  with `SC` = `$00` stays `EXPECT fail` (M3).
- `gb-link-bench`: its two cores under the link's rule are joined by the
  library.

**Tests** (`tests/unit/test_link.c`, ten cases, all red against an empty
library): the models linked and refused, in either place, and a refusal
that leaves the link untouched; a byte each way with either console as
the master; the cable's latch (the line high before any start, the bit
of the last start given at every end, the other console's bit read
before its pulse); a slave that leaves `SC` bit 7 clear; two masters,
`$FF` and `$FE`; two slaves; a slave in `STOP` that takes the byte and
stays stopped; a master in `STOP` whose transfer waits until a button
wakes it; the session's order on two consoles of 4 and 16 clocks an
instruction; and the two consoles never more than 24 clocks apart. Each
rule of the library was changed in turn and a case turned red: the
console that runs when the two are level, the line's level before a
start, a bit kept as its low byte, the order of the read and the pulse,
whose bit a pulse carries, a model let through, the clocks counted, one core given twice and the
lead at the start. Every test registered before this step keeps its
verdict (preset `release` with the SameBoy comparisons).

**For step 4.** The library's state is three values, not the two D9
names: the bit each console latched, and the session's lead. A state
that leaves the lead out would restore two consoles level that were up
to one instruction apart, and the run after a load would not be the run
that was never cut. The cable's block carries all three.

**An SGB2 whose host holds its CPU (found by this step's review).** The
Super Game Boy library holds the CPU for the console's first 106 frames
(`docs/research/phase-13.md`, D20), and a host does that by not running
the core (`src/frontends/sdl3/loop/`, `gb_sgb_holds_cpu()`). The session
has no way to be told that a console let time pass without running:
`gb_link_step()` always runs an instruction and the lead is private.
SameBoy counts that time inside `GB_run()`, which returns 228 ticks
without running the CPU (`Core/gb.c`, lines 1197-1210), so its session
needs nothing. The gate's SGB2 comparison does not see it: both sides
are an SGB2 with no host (`GB_MODEL_SGB2_NO_SFC`). Today it is no
difference; a player built on this API as it stands would be one of
kind (b). So before the headless mode or the player links an SGB2 with
its host (steps 4 and 5), the session gains a call that counts clocks a
console did not run, and the bench a comparison of an SGB2 with its
host linked to a DMG.

**Differences from SameBoy.** None of kind (b), away from both SameBoy
and the hardware. Three of kind (a), internal to how SameBoy's frontends
work:

- The session's lead runs on from the start of the session; libretro
  starts its `delta` anew at every frame. It is the variant step 1's
  bench pinned ("Step 1 as built").
- The library refuses an SGB on the NTSC or PAL clock; SameBoy's
  frontends link any two consoles (D8).
- SameBoy's frontend sets the cores' serial callbacks itself; here the
  frontend's own callbacks call the library.

The `$FE` of two masters is not a difference: it is SameBoy's result,
and it is recorded here as what it is, a consequence of the order the
session runs two consoles in, with no hardware source for or against
it.

## Step 4 as built: a session's state and the headless mode with two consoles

**The cable's block** (`gb_link_save_state()`, `gb_link_load_state()`,
`src/link/link.c` with `include/gb/gb_link.h`, 253 lines of 400). Seven
bytes, `GB_LINK_STATE_SIZE`: a version, the bit each console latched, and
the session's lead in four bytes, low first, the three values step 3
found. A load takes exactly those bytes and refuses another version, a
bit that is not 0 or 1 and a lead no session reaches: an instruction is
24 clocks at most, so the lead runs from -24 to 23 (measured again here
on the twelve synthetic pairs and docboy's, `HALT`, `STOP` and an
interrupt's dispatch included: no step ran more than 24). A refused load
leaves the link untouched, and a load keeps the two cores the link
joins, which are the caller's. The block is the library's, as the Super
Game Boy library's state is its own (`src/sgb/state.c`): a change to
what the link holds raises its `STATE_VERSION`.

**A session's file** (`gb_persist_session_header()`,
`gb_persist_session_open()`, `include/gb/gb_persist.h`; the codecs 291
lines of 300). D9 calls the cable's state "a block of its own in the
envelope"; as built it is a block of its own in an envelope of the
session, around two whole state files:

| Bytes | Field |
|---|---|
| 0-3 | magic `GBSL` |
| 4-7 | version, 1 |
| 8-11 | the cable's block's length |
| 12-15 | console 1's state file's length |
| 16-19 | console 2's state file's length |
| | the cable's block |
| | console 1's state file, a single console's whole file (`GBSF`, with its ROM's fingerprint) |
| | console 2's state file |

Each console's file is the one a console alone saves, byte for byte, so
each is checked against its own ROM by the code that already does it,
and a single console's state keeps its bytes, its version and its
committed digests (D9). The open refuses another magic or version, a
file whose length is not the sum of its parts, one byte more or less
included, and lengths that only add up when they wrap 32 bits; a single
console's file is refused as a session's and a session's as a single
console's. `state.c` and the core are not touched.

**The benches.** `gb-romtest --rom2` now takes `--hashes`,
`--state-every` and `--state-sha256`. With two consoles the digests are
printed for each console where its own run ends, with `console-1-` or
`console-2-` before each line. `--state-every N` cuts the session after
every N-th instruction either console runs: it saves both cores' states
and the cable's block, fills the two cores and the link with the pattern
(the link keeps only the two cores it joins) and loads the three back.
It counts the cuts that fell with a byte in flight, a console's `SC`
reading bits 7 and 0 set. `--state-sha256` is the SHA-256 of the three
where the session ends, the two cores' states and then the cable's
block.

**The headless mode** (`gb-headless --rom2 FILE`, with `--boot-rom`,
`--model` and `--input` after it for the second console). Two loops are
joined by a `gbf_pair` (`src/frontends/sdl3/loop/`): each console keeps
its own core, host and output module, the cores' serial callbacks call
the cable, and the session says which console runs its next instruction
(`gbf_pair_step()`), each console's frame ending for its own host as a
console's alone does. A run prints each console's digests, which are
`gb-romtest`'s, and the session's state's SHA-256 where it ends.
`--save-state-at F FILE` saves the session's file once the first console
has run F frames, wherever the second then stands, and says whether a
byte was in flight; `--state FILE` starts a new process from it
(`gbf_pair_load_state()`: the cable's block is tried first, on a copy,
then each console's state as `gbf_loop_load_state()` loads it).

Three things a pair does not do yet, each left where the plan has it:

- **An SGB2** is refused by `gbf_pair_init()`, by the headless mode and
  by the three options of `gb-romtest` above (step 4b, D14).
  `sameboy-compare link` and `gb-romtest`'s verdicts still link an SGB2
  with no host, as step 3 left them.
- **Rewind, pacing by two audio devices, the slots**: the addendum of
  D12 (step 5). `gbf_pair_init()` refuses a loop with a rewind buffer,
  and the headless mode refuses `--rewind-at` and `--border` with two
  consoles.
- **A load that fails half way.** `gbf_pair_load_state()` refuses a bad
  cable block before either console changes, but a state the second
  console refuses leaves the first one loaded. The headless mode stops
  there; the player's slots (step 5) must load a session as one.

**The picture a console was drawing belongs to the host.** A core's
state does not hold the framebuffer (phase 11), and two consoles are
never at a frame's end together, so a session's state always cuts one
of them in the middle of a picture. The cut runs of `gb-romtest` keep
their framebuffers, as its single-console cuts do. A new process has no
such picture, so the headless mode's digests after a state leave out the
first frame each console ends, in the saving run and in the loading one
alike.

**Tests.**

- `tests/unit/test_link.c`, four new cases: the block's seven bytes for
  known bits and leads; a load that brings the link back; every refusal,
  each leaving the link untouched; and a session of a master that sends
  two bytes and a slave that answers, cut at every one of 3,000 session
  steps into two fresh cores and a fresh link, which must end as the
  session that was never cut (more than a hundred of those cuts have a
  byte in flight, and more than a hundred find the consoles apart).
- `tests/unit/test_persist_state.c`, four new cases for the session's
  file: its layout, its arguments and every refusal above.
- `tests/frontend/test_loop.c`, four new cases for the pair: a byte each
  way with each console's frames and samples reaching its own host; the
  three SGB models and a rewind buffer refused; a session saved with a
  byte in flight and loaded into another pair, which runs on to the same
  states; and a refused cable block.
- `tests/roms/link.cmake` (`tests/cmake/linked_session.cmake`), seven gate
  tests, each five runs: `gb-romtest` uncut, with the session's state's
  SHA-256 committed; `gb-romtest` cut, which must print the same digests
  and end in the same state, with at least one cut in flight; the
  headless mode, the same digests and state; and the headless mode
  across two processes. They are docboy's two-player pair (120 frames,
  cut every 499 instructions: 8,289 cuts, 4 in flight) and five of the
  synthetic pairs, written by `gbsc-make-rom` when the test runs, over
  10 or 12 frames cut every 97: `basic` (69 cuts in flight), `halt`
  (116), `masters` (17), `stop-master` (1,377: the master stops in the
  middle of its byte until a button wakes it, and the headless mode's
  file is saved there, which the test demands) and `stop-slave` with an
  MGB as the second console (12). `stop-master` runs a second time
  with a release of the button at clock 750,000, after the first
  console's own run has ended (744,812) and before the second's
  (767,964).

Each piece was changed in turn and a test turned red: the lead not
loaded, a bit not loaded, a bit not saved, the lead's range and the
version not checked (unit tests; the first three also all six pairs, or
five), the pair's load leaving the cable out, an SGB let into a pair, a
frame not ended, the frame not started anew after a load, and in the
session's file its total, its version, a 32-bit sum and the two
consoles' lengths swapped. Every test registered before this step keeps
its verdict, and the committed digests of single consoles do not change
(preset `release` with the SameBoy comparisons).

**The gate.** This step brings the state round trip of a linked session
with a byte in flight, its SHA-256 committed for every CI target, and
the headless mode's digests of two linked consoles against
`gb-romtest`'s. The pairs are the seven tests above.

**Budgets.** The link library 253 of 400; the persistence codecs 291 of
300, tight; `state.c` and `serial.c` untouched. The SDL3 frontend has
7,149 lines against its indicative 7,000 (6,681 before this step: the
headless mode's second console and the pair), which is reported here
and again when the phase closes, before the player's second part adds
its own.

**Differences from SameBoy.** None of kind (b). Two of kind (a),
internal to how SameBoy's frontends work:

- SameBoy keeps the cable's latched bit in its frontend, outside any
  save state (M11), and libretro's `delta` likewise; here both are in
  the session's state, since without them the run after a load is not
  the run that was never cut.
- A session's state is a file of gb-c's own; SameBoy's frontends save
  each console's state apart.

**The review of this step** (PR #240) found that the two programs did
not run the same session once a console's run had ended: `gb-romtest`
stopped feeding a judged console its input script while it ran on,
plugged in, and the headless mode kept feeding it, so an input in that
window gave two different sessions. Both feed it now, and the seventh
test above was red before. Its other notes: the headless mode leaves out
the first frame of both consoles after a state though only the second is
cut in the middle of a picture, the first being saved right where a
frame of its own ends, which costs one frame of the first console's
digests and is kept, since it holds wherever a state is taken; and the
24 clocks of the longest step are a fact of the DMG's CPU held in the
link library, to be checked again when phase 15 adds double speed.

## Step 4b as built: an SGB2 with its host in a session

Step 3's review (S1) found that an SGB2 with its host could not sit in a
session: the Super Game Boy library holds the console's CPU for its
first 106 frames (`gb_sgb_holds_cpu()`; `docs/research/phase-13.md`,
D20), a host runs no instruction of it meanwhile, and `gb_link_step()`
always runs one. Step 4 refused the linked SGB2 wherever a host was
needed. This step counts those frames in the session and lifts the
refusals.

**What SameBoy does.** While its HLE's counter is below 96,
`GB_run()` runs the display for 228 of its ticks, adds them to the
console's time and returns them, with no instruction run and no timer,
serial port or APU advanced (`Core/gb.c:1197-1210`). 228 ticks are 114
clocks; a frame's 70,224 clocks are exactly 616 of them, and the 106
frames 65,296 calls, 7,443,744 clocks. Its frontends' rule (D7) sees
each call as one step of that console, so the other console runs about
114 clocks of instructions between two of them, and the first
instruction of the SGB2 is fetched with the DMG at that same time.

**The call** (`gb_link_hold()`, `include/gb/gb_link.h`,
`src/link/link.c`). A host that holds a console's CPU calls it in place
of `gb_link_step()` when that console is the one that runs next. It
counts `GB_LINK_HELD_CLOCKS`, 114, for it, moves the lead by as much,
runs nothing, and returns nonzero when 70,224 held clocks, 616 calls,
complete a frame of that console, which the host then counts as it
counts a frame it runs no core for (`gb_sgb_frame()`). The link keeps
the clocks each console has been held for in its frame in progress
(`held[2]`). The lead now runs from -114 to 113: a held step is longer
than a core's longest instruction.

**The cable's block is version 2**, 15 bytes: the version, the two
bits, the lead and each console's held clocks, every number in four
bytes, low first. A load refuses step 4's version 1, a lead past one
held step, and held clocks that reach a frame or are no whole number of
held steps. Without the held clocks a session cut during the 106 frames
would come back with the held console's frames ending elsewhere. The
seven committed digests of step 4's sessions changed with the block,
and only they: a single console's state and digests are untouched.

Where the held clocks live was put to the maintainer with three
choices: the link library, as built; the Super Game Boy library, whose
`start.c` and `state.c` have no line to spare (299 of 300, 150 of 150)
and whose four committed digests would change; or outside any state,
with no save of a session during its first 106 frames. The maintainer
chose the link library (2026-12-15).

**The hosts.**

- `gb-romtest --rom2` gives an SGB2 its host with `--hashes`,
  `--state-every` or `--state-sha256`, as it does an SGB alone. The 106
  frames pass turn by turn in the session, each ending as a frame of
  the host's with its picture hashed, and stay outside the console's
  budget, as for an SGB alone. A cut and the session's digest take each
  console's state, its core's and then its host's, and then the cable's
  block; `--state-every` now counts turns, an instruction or a hold.
- `gbf_pair_init()` joins an SGB2. `gbf_pair_step()` takes a held
  console's turn with `gb_link_hold()`, with no boundary hook, moves the
  loop's timeline by the 114 clocks and ends the frame the call
  reports, as `gbf_loop_frame()` ends a held frame of a console alone.
  `gbf_pair_load_state()` takes each console's host block.
- `gb-headless --rom2` links an SGB2: its file in the session is the one
  an SGB2 alone saves, the host's block after the core's, and its
  frames' digests take the host's picture.
- `sameboy-compare link --host yes` puts SameBoy's own SGB2, with its
  HLE, on the left and gb-c's core under the library on the right, in
  place of the two cores with no host that step 3 compares.

**Tests.**

- `tests/unit/test_link.c`: a hold counts 114 clocks for the console
  that runs next and runs no instruction of either; a held frame ends at
  every 616th hold, counted apart for each console; and the block's 15
  bytes, its load and its refusals, version 1 among them.
- `tests/frontend/test_loop.c`: a pair holds an SGB2 for 106 frames,
  each handed to its host with its picture, while the DMG runs 7,443,744
  clocks less a held step at most, and then trades a byte with it; a
  session saved 50 frames and 200 turns into the hold and loaded into
  another pair ends the hold 56 frames later, as the first, and both
  run on to the same cores and cable; a host's block for a console with
  no host, or none for the SGB2, is refused. An SGB on the NTSC or PAL
  clock stays refused.
- `sameboy_link_halt@sgb2-host+dmg-b` (`tests/sameboy-compare/
  link.cmake`), with its self and cable tests: `link-halt` from power-on
  with both boot ROMs, 2,230,000 entries of each console, no divergence.
  The SGB2's first entry has a CY of 7,443,748 on both sides.
- `link-session-halt@dmg-b+sgb2` (`tests/roms/link.cmake`): `link-halt`
  with the SGB2 as the master, 12 frames of each console's own, cut
  every 997 turns: 2,093 cuts all along the hold and the bytes after it,
  11 of them with a byte in flight.
  The headless mode saves its file at the DMG-B's fifth frame, inside
  the hold, and a new process runs on from it to the same digests.
- `link-session-basic@dmg-b+sgb2`: `link-basic` with the SGB2 as the
  slave, so the DMG-B clocks its eight bytes into a console that is
  held, which drops them with its `SC` bit 7 clear, as SameBoy's does
  before its boot ROM has run (the review, S4).
- `sameboy_link_basic@sgb2-host+sgb2-host`, with its self and cable
  tests: two SGB2s, each under its host and both held at once, 400,000
  entries of each from power-on, no divergence (the review, S4).

Each piece was changed in turn and a test turned red: the lead not
moved by a hold, the frame ended one hold late, the lead moved by 110
for a hold
(the comparison with SameBoy); the held clocks not saved or not loaded,
the timeline not moved, the host's block left out of the session's
file, a host's frame at every hold, and the held clocks left out of the
gb-c side's CY. Every test registered before this step keeps its
verdict (preset `release` with the SameBoy comparisons, 3,644 of
3,644).

**The state a pair with a host compares.** The library's state
holds the phases of its start's jingle (`docs/research/sgb-start.md`,
D6), which move with every sample a host renders. The headless mode
renders them and `gb-romtest` plays no sound, and a process started
from a file renders from another point of its resampler, so the
session's state where the run ends differs between the three in those
bytes alone: with the jingle not rendered the three digests are equal
(checked by hand). For a pair with a host both programs print one more
digest, `cores-sha256`, of the two cores' states and the cable's block
without the hosts', and the headless mode's two state comparisons with
`gb-romtest` read that line (`HOST`, `tests/cmake/linked_session.cmake`;
the review, S1). Every frame's digest, the host's picture with it, and
`gb-romtest`'s own whole states, cut and uncut, against the committed
digest, are compared as for any pair. It is not a difference from
SameBoy, which keeps its jingle's state outside any save state; it does
mean that a slot loaded during the start plays the jingle from another
phase than the run that was never cut.

**The review of this step** (PR #244) found no blocker. Its S1 and S4
are the `cores-sha256` line and the two tests above. S3: the load's
bounds are those of the longest step any session takes, so a session of
two consoles with no host loads a lead or held clocks it never reaches;
the link does not know which console has a host, and the header says
so. S2, for step 5: nothing clears one console's held clocks, so a
player that resets an SGB2 inside a session while it is held must
clear them, or join the link again, or the first frame of the new hold
ends early. No host resets one console of a pair yet.

**The gate.** The fourth criterion, an SGB2 linked to a DMG against
SameBoy's, was met by step 3 for the SGB2 with no host; this step adds
the console as the player runs it, with its host.

**Budgets.** The link library 316 of 400; the persistence codecs and
the Super Game Boy library untouched. The SDL3 frontend has 7,210 lines
against its indicative 7,000 (7,149 before this step), 920 of them the
headless mode's, which is a bench and not the player: the maintainer
chose to count it apart, in a row of its own, as the first decision of
step 5's addendum (2026-12-15).

**Differences from SameBoy.** None of kind (b). Two of kind (a),
internal to how SameBoy counts:

- SameBoy counts the held frames in the console's own time and runs its
  display through them; gb-c's core is not run at all, its clock stays
  at 0 through the hold, and the session and the host count the time.
  The LCD is off through the hold on both, nothing but the display
  advances in SameBoy, and the traces agree from power-on with the held
  clocks added to gb-c's CY by the bench.
- The held clocks within a frame are part of a session's state here;
  SameBoy's frontends keep no session state at all (step 4).

## Addendum of D12: the SDL3 player with two linked consoles

Written when the first part was merged (PR #244), as D12 asked, and
decided by the maintainer one question at a time on 2026-12-15 (A1 to
A8, decision log). It is the plan of step 5.

**What SameBoy's frontends do** (read at the pinned commit; they are the
default, as everywhere). Only the Cocoa frontend links two consoles in
one process (`Cocoa/Document.m`); the SDL frontend has no link. Two open
documents are joined from a menu (`connectLinkCable:`): the one the menu
was used on becomes the master of the session and the other its slave,
which has nothing to do with which console drives the serial clock.

- One thread runs both, the rule of D7 (`run`, `_linkOffset`). The slave
  is put in turbo with no cap (`GB_set_turbo_mode()`,
  `GB_set_turbo_cap(0)`), so only the master is paced.
- Each document keeps its own audio client, its own mute and its own
  window: both sound.
- A pause from either window is the master's (`togglePause:`), so it
  stops both. `reset:` resets its own document's console and leaves the
  cable plugged.
- The linked branch of `run` has no rewind; only a console alone
  rewinds. The core still records at each VBlank; nothing pops.
- `saveState:` and `loadState:` save and load their own document's
  console. Nothing saves a session.
- Closing a document unplugs the cable (`disconnectLinkCable`) and the
  other runs on alone.
- macOS does not open one document twice, so two consoles never share a
  ROM file, and never a `.sav`.

### A1. The frontend's budget, split by what the code is for

The frontend had 7,210 lines against its indicative 7,000 before this
step. The headless mode (`headless.c`, 921 lines) is a bench, not the
player, and gets a row of its own, 1,200 lines. The linked pair, the
session's turns and state, leaves `loop.c` for `loop/pair.c` with
`pair.h` and gets a row of 500. Both are indicative, as the frontend's.
The player they leave has 6,138 lines against its 7,000, unchanged
(`AGENTS.md`). The move is a `refactor:` commit with no behaviour change;
the loop's two frame ends, which the pair calls, become
`gbf_loop_begin_frame()` and `gbf_loop_end_frame()`.

### A2. Opening the second console

A "Link cable" entry in the menu opens the file dialog for the second
console's ROM and, once it loads, a second window; with the cable
plugged the entry reads "Unplug link cable". `gb-c ROM --link ROM2`
starts linked. The second console is the model of the "Model" setting
when it opens, with that model's boot ROM, as any ROM that is opened. A
console the link library does not link, an SGB on the NTSC or PAL clock
on either side (D8), is refused with a message and the first console
runs on alone. Closing the second window unplugs the cable and frees its
console; closing the first quits the player. Both were settled without a
question and are the maintainer's to change.

### A3. Sound and pacing

Each window has its own audio stream and the system mixes them, as
SameBoy's two audio clients. The mute hotkey, the volume and the channel
switches act on the focused window's console. The second window starts
silent, since two consoles sounding at once proved tiring on the
maintainer's machine, and while the cable is plugged a silent window
shows "MUTE" in its corner (maintainer's decisions, 2026-12-15; a
difference from SameBoy of kind (a), its frontend's choice). Console 1's
stream paces
the session: the pair runs turns until console 1's queue holds its
target, as `gbf_loop_pace()` does for a console alone, and console 2,
which the session keeps beside it, is never paced by its own queue, as
SameBoy's slave is in turbo. Its queue is kept under the loop's cap
(`docs/research/phase-9.md`, D19) by dropping what is over it. Every
model that links today runs at 4,194,304 Hz, so the cap only guards
against the two streams drifting apart.

### A4. Pause, fast forward and reset

The pause and fast forward are the session's, from either window. The
menu opened on either window pauses both, since it pauses with the same
switch. A reset is the focused console's alone and the cable stays
plugged, as on two real consoles and in SameBoy. It clears that
console's held clocks in the link (the review of PR #244, S2): the link
library gains a call for it, with a unit test that turns red without
it, an SGB2 reset in the middle of a held frame whose next frame must
last 616 turns. A reset that changes the model to one the library does
not link unplugs the cable, with a message.

### A5. No rewind with the cable plugged

As SameBoy. Plugging the cable frees nothing but turns the rewind off
for both consoles and empties its history (step 4's `gbf_pair_init()`
refused a loop that rewinds; from step 5b it holds that loop's rewind
instead); the rewind hotkey says so on the screen. Unplugging turns it
on again with an empty history.

### A6. The slots are each console's own

As SameBoy: a slot hotkey saves or loads the focused console alone, in
its usual files. Loading one moves that console to another moment while
the other and the cable stay, so a byte in flight is lost, as when one
of two real consoles is reset. A load clears that console's held clocks
as a reset does (A4). The session's state of step 4 stays what the gate
asks of it, a bench's and the headless mode's; the player does not use
it.

### A7. The controls of each player

A setting per player, "Player 1" to "Player 4": "Auto", "Keyboard" or
"Gamepad 1" to "Gamepad 4". A player is a linked console (1 and 2) or a
controller of a Super Game Boy game that reads several; phase 13's
fixed rule for the second to fourth gamepads (`gbf_pad_player()`;
`docs/research/phase-13.md`, D23) becomes this setting's "Auto". With
"Auto", the keyboard and the first gamepad play the focused window, so
a trade is played by switching windows, and the second gamepad always
plays console 2, so two people play at once with nothing set. A device
assigned to a player by name plays that player whatever the focus, and
no longer follows it. The hotkeys (pause, slots, the menu) always act on
the focused window. Two cases are put to the maintainer when 5d starts
(the review of PR #245, S6): whether the second gamepad plays console 2
or the second controller when console 1 is an SGB2 whose game reads
several, and whether two gamepads that both play the focused console
have their buttons combined.

### A8. The same ROM on both consoles

Two consoles on one `.sav` would overwrite each other. The rule is
mGBA's (`src/platform/qt/CoreController.cpp`, `updatePlayerSave()`,
`.sa%1`; `MultiplayerController::attachGame()`, which keeps the saves
claimed by path): the console that opens a ROM file the other is
already running, whichever of the two it is, keeps its game in the
ROM's name with `.sa2` in place of `.sav`, and its slots in that name
with `.s0` to `.s9` added (`rom.sa2.s0`), so a file says whose it is.
Only one console is ever on the `.sa2`: when the other one already
holds it (the first console opens the ROM again, or the cable is
plugged back beside a console that kept the `.sa2`), the `.sav` is the
free one and the console takes it. Two games are the same file when
their `.sav` paths are the same text, mGBA's comparison made on the
file the consoles would share: with a saves folder two ROMs of the same
name in different folders share one, and the same ROM reached by two
different paths with no saves folder is not noticed. With two
different ROM files nothing changes: each console has its usual `.sav`
and slots. The names are built by the persistence library beside
`gb_persist_sav_path()`, with unit tests.

### Order of the work in step 5

Each is a pull request of its own, test first, reviewed by a thread
that did not write it.

- **5a.** This addendum, the pair's file and the budget rows (A1).
- **5b.** The pair as the player needs it, with no SDL (`pair.c`, the
  link library's call of A4, the persistence names of A8): pacing by
  console 1's queue, the session's pause and fast forward, one
  console's reset and load, the rewind off, and the cable unplugged:
  the serial callbacks taken off both cores and the rewind given back,
  with a test that a console then transfers as with nothing connected.
  A console reset into a model with no port is found after the reset,
  and the host then unplugs. Unit tests in `test_loop`,
  `test_link` and `test_persist_file`.
- **5c.** The SDL layer: a console's window, stream and files apart from
  the player's own state, the second window, the focus, "Link cable",
  `--link`, closing (A2, A3, A6).
- **5d.** The "Player N" setting in the settings file, the menu and the
  input (A7), the SGB's controllers moved to it with their unit tests.
- Then the gate's criterion for the second part: the maintainer's
  checklist on his machine, written with 5d.

### Differences from SameBoy, each with its kind

None of kind (b), away from both SameBoy and the hardware: the player
changes nothing the cores or the cable do. The differences are between
two frontends, and are noted as kind (a), how SameBoy's own host works:

- SameBoy joins two documents already open; gb-c's player has one
  process and one ROM, so its menu opens the second (A2).
- SameBoy's slave runs in turbo behind a paced master; here console 1's
  queue paces the pair's turns and console 2's queue is only capped
  (A3). The cores take the same turns either way (D7).
- SameBoy's master is paced by the wall clock at each VBlank
  (`GB_timing_sync()`, `Core/display.c`); gb-c's by its audio queue, as
  since phase 9 (D19).
- At its cap SameBoy's audio client drops its whole buffer
  (`gotNewSample:`); gb-c's loop drops only what is over the cap.
- SameBoy weights its offset by each console's clock rate
  (`multiplication_table_for_frequency()`); D7's lead counts clocks,
  the same thing while both rates are equal, as they are for every
  model that links today. Phase 15 must look at it again.
- SameBoy never has one ROM file on two consoles; gb-c allows it and
  names the second console's files apart (A8).
- gb-c can save a session as one (step 4); the player, as SameBoy, does
  not (A6).

## Step 5b as built: the pair as the player needs it

No SDL yet: what the two windows of step 5c will call, each with a test
that failed first.

- **The link library**: `gb_link_restart()` starts one console's held
  clocks again and leaves the bits, the lead and the other console's
  count (A4; the review of step 4b, S2). `test_link`, "a restarted
  console holds a whole frame".
- **The persistence library**: `gb_persist_second_sav_path()` and
  `gb_persist_second_state_path()`, `.sa2` and `.sa2.s0` to `.sa2.s9`
  (A8). Which console takes them, the one that opens the file second,
  is the player's to say in step 5c. `test_persist_file`, "second console names".
- **The pair** (`loop/pair.c`; `test_loop`):
  - `gbf_pair_init()` no longer refuses a loop that rewinds: it holds
    its rewind (`gbf_loop_hold_rewind()`) and `gbf_pair_end()`, the
    cable unplugged, gives it back empty and takes the cable's two
    callbacks off each core (A5): a master that then clocks a byte out
    reads `$FF`, where with the callbacks left on it reads the slave's
    byte (the review of PR #245, S2).
  - `gbf_pair_pace()` is the pair's `gbf_loop_pace()`: turns run while
    the first console's queue holds less than its target; the second
    console's queue stops nothing and is capped as any loop's (A3).
  - `gbf_pair_set_paused()` and `gbf_pair_set_fast_forward()` set both
    loops', and a pause either loop holds, the menu's of either window
    among them, holds the pair (A4).
  - `gbf_pair_restart()` after the host has reset one console, loaded a
    ROM or a model into it, or loaded a state of it, with the loop's own
    calls: the port is plugged again, the frame and the hold start anew,
    and the player's pause a reset lifts is lifted for the session. It
    returns -1 for a model with no port, and the host then unplugs (A4,
    A6). The test resets an SGB2 half a frame into its hold: without
    `gb_link_restart()` the new hold's 106 frames last half a frame
    less on the timeline, which is how the test was seen to fail.

**Budgets.** The linked pair 283 of 500; the link library 327 of 400;
the persistence files 285 of 300; the loop's two lines for the held
rewind count in the frontend's row.

**Differences from SameBoy.** None of kind (b). Of kind (a): SameBoy's
slave has no pacing at all (turbo, no cap) and its audio client takes
what it produces; here the second console's samples past the loop's cap
are dropped, since the queue belongs to the host's device.
Two more of kind (a), from the review of PR #246. A state of one SGB2
loaded in the middle of its hold starts the held frame anew, since a
single console's state does not carry the cable's count, where SameBoy
keeps that phase inside its core: only the moment the Super NES side
lets the CPU go moves, by less than a frame. And SameBoy's
`disconnectLinkCable` leaves the bit callbacks on both cores, the other
console's with no partner; gb-c takes both off, so a master reads `$FF`,
which is what the hardware reads with nothing connected (Pan Docs).

## Step 5c as built: the second window

The SDL layer has no unit tests, as since phase 9: it was driven by hand
on a virtual display (below) and goes to the maintainer's checklist.
What it calls has them (step 5b), and the one new call outside it does.

- **The second console is a second `gbs_app`** (`sdl/link.c`): its own
  window, audio stream, loop with no rewind, cartridge buffers, `.sav`
  policy, menu and on-screen text, as each of SameBoy's linked documents
  has its own. The first console keeps what there is one of: the
  gamepads, the open dialog and its state, the fast forward's switch,
  the main loop and the quit (`GBS_FIRST()`). The main loop runs
  `gbf_pair_pace()` in place of `gbf_loop_pace()` while the cable is
  plugged, and the `.sav` policy after each frame either console ended.
- **Opening** (A2): "Link cable" in the menu, an entry with a value as
  "Fullscreen", `Off` or `On`, in place of an entry whose label changes
  to "Unplug link cable": the menu's labels are constants. `Off` opens
  the dialog for the second ROM; `On`, from either window, unplugs.
  `gb-c ROM --link ROM2` starts linked. A ROM that does not load, or a
  model with no port on either side, leaves the first console alone
  with a message.
- **Events** go to the window they name. A gamepad's go to the window
  with the focus, and what the window that lost it held is let go: the
  whole of A7's "Auto" but for the second gamepad, which waits for step
  5d with the setting.
- **Closing** (A2): the second window, or "Link cable" again, unplugs,
  after the event being handled, so no window is freed under its own
  menu; the first window quits. The open dialog and the folder dialog
  always answer to the first console, which outlives the second.
- **Pause and fast forward** are the session's from either window, and
  the rewind hotkey says "No rewind with the link cable" (A4, A5). A
  reset, another ROM or a slot loaded in a window acts on its console
  and calls `gbf_pair_restart()`; a model with no port then unplugs
  (A4, A6).
- **The same ROM file** (A8): the console that opens a ROM whose
  `.sav` the other holds takes `.sa2` and `.sa2.s0` to `.sa2.s9`
  (`gbf_battery_open_second()`, `test_battery_policy`, "a second console
  keeps its own .sav"), and keeps them until it opens another ROM, also
  after the cable is unplugged, so a game never changes files under a
  running console. The rule is one function with no SDL,
  `gbf_battery_is_second()`, which compares the two `.sav` paths and
  gives the `.sav` to the console whose peer is on the `.sa2` already
  ("only one console takes the second files"). The review of PR #247
  found the first rule, the ROM paths alone, putting both consoles on
  one `.sa2` when the first opened its ROM again (B1), and two ROMs of
  one name on one `.sav` in the saves folder (S2).
- **Settings**: the second console starts with a copy of the first's,
  and a change from either window's menu reaches both and the file, but
  for the volume and the mute, each window's own (A3). The second
  window's mute hotkey is not written to the file, only to its own copy
  of the settings, so its menu shows it and a later change of another
  option keeps it (the review's S1).
- **Rumble**: either console's motor shakes every gamepad, until step 5d
  says which gamepads play which console (the review's N1).

**Driven by hand**, in the cloud on a virtual X display, with the
sanitizers: docboy's two-player pair shows `ok.png`'s stripes in both
windows; the pause from the second window shows "PAUSE" in both; the
rewind hotkey its message; fast forward its mark in both; the same ROM
twice leaves `game.sav`, `game.sa2`, `game.s1` and `game.sa2.s0`;
closing the second window leaves the first running with its rewind
back; an SGB on the NTSC clock refuses the cable; quitting while linked
reports nothing. No sound was heard there: the two streams are for the
maintainer's machine.

**Budgets.** The player 6,565 of its indicative 7,000 (`sdl/link.c` 171
of them); the linked pair 283 of 500; the headless mode unchanged.

**Differences from SameBoy.** None of kind (b). Of kind (a): SameBoy
joins two documents and either may be closed; here the first window is
the player and closing it quits.

## Step 5d as built: the players' setting

- **The rule** has no SDL (`loop/menu.c`, `test_menu`):
  `gbf_player_of()` says which player a device plays, the keyboard or
  one of four gamepads, and `gbf_player_console()` with
  `gbf_player_controller()` where that player sits. It replaces phase
  13's `gbf_pad_player()`, whose rule is its "Auto" with no cable, with
  the same checks.
- **Auto with the cable** (A7): the keyboard and the first gamepad play
  the console whose window has the focus; the second gamepad always
  plays console 2, also when console 1 is an SGB2 whose game reads
  several controllers; the third and fourth follow the focus
  (maintainer's decision, 2026-12-15).
- **A device named for a player** plays it whatever the focus and the
  game, and no longer plays by Auto. With no cable a player is the
  controller of its number, so a device named for a player the game does
  not read plays nothing. With the cable, players 1 and 2 are the two
  consoles and players 3 and 4 the second and third controllers of the
  console that is an SGB2, the only way to them while linked; its
  fourth controller has no player then. With two SGB2s they are the
  first console's, and the second's are out of reach (the review of
  PR #248, N2).
- **Devices that play the same player have their buttons combined**, as
  every gamepad has played a one-player game since phase 9 (maintainer's
  decision, 2026-12-15).
- **The player**: `player.1` to `player.4` in the settings file (`auto`,
  `keyboard`, `pad1` to `pad4`), a "Players" page under "Options", and
  `gbs_input_buttons()`, which asks the rule for each device. The first
  console keeps what the gamepads hold for both; the keyboard's keys
  still reach the window with the focus, whoever they play. The hotkeys
  and the menu always act on the focused window.
- **Rumble**: a console's motor shakes the gamepads that play it by the
  same rule (`gbs_input_rumble()`), every gamepad with no cable, as
  before; step 5c shook them all for either console (the review of
  PR #247, N1). A difference of kind (a): SameBoy's frontends shake the
  gamepad of the one console they run.

- **A change of focus lets go what the gamepads hold**, for every
  player, while two windows are open: the gamepads' events follow the
  focus, and a release that reaches the other window may not count,
  since each window has its own trigger state and an open menu takes
  the event (the review of PR #248, B1, read from the code and not
  reproduced). The buttons are pressed again to count, as before step
  5d.
- **The second window's sound** (A3, amended): it starts muted, says
  "Sound off" beside "Link cable plugged", and a muted window shows
  "MUTE" while the cable is plugged, after the pause's and the fast
  forward's marks (`sdl/link.c`, `sdl/video.c`). The settings file
  takes the first console's volume and mute alone, whichever window's
  menu writes it (`gbs_config_save()`), so the second window's silence
  never reaches the next start.

**Budgets.** The player 6,714 of its indicative 7,000.

### The maintainer's checklist for the second part

On the maintainer's machine, with `gb-c` built from `main`:

1. `gb-c tetris.gb`, menu, "Link cable", the same ROM: a second window
   opens, titled "(link)", silent and marked "MUTE"; its mute hotkey
   makes both consoles sound. The player started again alone sounds.
2. Each window plays with the keyboard while it has the focus; with two
   gamepads, the second plays the second window whatever the focus.
3. A two-player game of Tetris starts and both windows play it.
4. Pause from either window shows "PAUSE" in both; fast forward speeds
   both; the rewind hotkey says there is none.
5. Reset in one window restarts that console alone.
6. A slot saved and loaded in the second window: `tetris.sa2.s0` beside
   the ROM, and the first window's game is untouched.
7. "Players", "Player 2" set to "Keyboard": the keyboard plays the
   second window with the focus on the first.
8. Closing the second window leaves the first running, with its rewind
   back. "Link cable" again, then quitting from the first window, ends
   both.
9. `gb-c "Pokemon Roja.gb" --link "Pokemon Azul.gb"`, each with its
   `.sav` at the Cable Club: a trade, each window showing the Pokémon
   the other sent, and both `.sav` files written.
10. With "Model" set to "Super Game Boy (NTSC)", "Link cable" is refused
    with a message; with "Super Game Boy 2", it links.

Every line passed on the maintainer's machine on 2026-12-15, with the
player built from step 5d's branch before it merged, the trade of line 9
among them.

## Commercial ROMs

The gate's sixth criterion (D11): both pictures of two consoles joined
by the cable, compared frame by frame from power-on with two linked
SameBoys run under the same rule, on the maintainer's machine, all on
the DMG-B (`tests/sameboy-compare/link.cmake`, `gb_sc_link_local()`).
Each console has its own script, written as a plan in frames from the
handoff (`tests/sameboy-compare/scripts/link-<name>-1.txt`, `-2.txt`),
and each test holds a digest of both last frames, the ones a person
looked at to see the game where the plan says.

| Test | ROMs | Frames | What the scripts reach |
|---|---|---|---|
| `sameboy_link_tetris` | Tetris (W) (V1.1), twice | 4,000 | 2PLAYER from the first console, two rounds, a pause both consoles show |
| `sameboy_link_dr_mario` | Dr. Mario (W) (V1.1), twice | 4,000 | 2PLAYER GAME from the first console, two rounds |
| `sameboy_link_pokemon_trade` | Pokémon Roja and Pokémon Azul (Spain), each with its `.sav` | 7,500 | The Cable Club, the Trade Center, the first of each party offered, the trade completed |

No frame of either console differs on any of them. The trade starts
from two `.sav` files of the maintainer's, each in the Pokémon Center
facing the Cable Club's counter, Roja with a Pidgey first in its party
and Azul with a Rattata; `sameboy-compare link` gained `--sav` and
`--sav-sha256` to load them into both sides. It ends with Roja holding a
Squirtle and the Rattata and Azul a Squirtle and the Pidgey, so each
screen shows what the other console sent. The Cable Club saves the game
before it links, so a session played in the player rewrites those files:
the list pins them by SHA-256 and the test is skipped, as for a missing
ROM, when they are others. The tool first refused such a file as it
refuses a ROM with another digest, which made the test fail; the
independent review of the closing found it, and `--sav` now reports a
missing asset. The same review asked for a pair that shows in CI that a
`.sav` is loaded (`link-battery`, an MBC1 with a battery whose consoles
send the first byte of their RAM: `sameboy_link_battery`, and
`sameboy_link_battery_right_unloaded`, which diverges with the right
side left without its files), and for `--sav` to refuse a cartridge with
a clock, whose footer SameBoy reads against the host's time and gb-c
against none: a difference of the bench's making, kind (a).

That the cable matters to these runs was checked once by hand: Tetris
with the right side replaced by two SameBoys with no cable
(`--right sameboy-unlinked`) differs at frame 1,097, when the second
console is drawn into the first one's game.

## Speed

The gate's ninth criterion, read on the maintainer's machine
(Apple M4, on mains power, the `release` preset at the closing
branch) with `tools/link-bench` (`gb-link-bench ROM 6000 BOOT
1500`: 6,000 frames timed after 1,500 of warm-up, with no input, three
runs each, the lowest shown), times real time, per core:

| Way of running | Tetris | Dr. Mario | Pokémon Roja | Pokémon Azul |
|---|---|---|---|---|
| 1 core, a frame a call | 34.5× | 24.9× | 29.3× | 28.5× |
| 1 core, an instruction a call | 27.8× | 20.6× | 24.1× | 24.0× |
| 2 cores that never meet | 17.0× | 12.5× | 14.3× | 14.5× |
| 2 cores linked by the library | 13.8× | 10.0× | 11.6× | 11.6× |
| 4 cores that never meet | 8.6× | 6.2× | 7.4× | 7.3× |
| 4 cores, an instruction in turn | 7.2× | 5.2× | 6.0× | 6.0× |

Two linked DMGs run at 10.0× real time each on the slowest of the four,
Dr. Mario, twice the 5× the gate asks for; the three runs of each ROM
differ by less than 0.3×. The figures are well above those taken before
the phase ("Measurements", 6.9× to 8.3× for two cores): that pass ran
once, on a machine busy with other builds, and was called a floor; the
cause was not looked for further. The bench gives no input, so each
game runs its title and its demo, not a two-player game, and the Pokémon
games run with no `.sav`. Four cores at 5.2× to 7.2× are still short of
phase 17's comfortable 10×.

## Held-out run

Run on 2026-12-15, at closing, with the maintainer's go-ahead: the five
of D11, each compared as the gate's three are.

| Test | ROM, twice | Frames | What the scripts reach | First run |
|---|---|---|---|---|
| `sameboy_link_tennis` | Tennis (W) | 4,500 | 2PLAYERS, a match with serves, strokes and faults | no difference |
| `sameboy_link_f1_race` | F-1 Race (World) (Rev 1) | 6,000 | MULTI GAME, two racers linked, the race | no difference |
| `sameboy_link_street_fighter_ii` | Street Fighter II (USA, Europe) (Rev 1) | 5,000 | VERSUS, Ryu against Ken, a fight with pauses | no difference |
| `sameboy_link_wario_blast` | Wario Blast (USA, Europe) | 3,000 | round 1-1 on each console | no difference |
| `sameboy_link_faceball_2000` | Faceball 2000 (USA) | 5,500 | the arena with two players | no difference |

Five of five match two linked SameBoys on their first run, with nothing
debugged. They are gate tests from the closing on, as phase 13's are.
Two notes on what they exercise:

- **Wario Blast has no game by cable on a Game Boy.** Its title offers
  START and PASSWORD only, its players 2 to 4 are a Super Game Boy's,
  and its run with the cable in is frame for frame its run with none
  (`--right sameboy-unlinked` agrees too). It was listed as a cable game
  by mistake when D11 was written; it stays in the list as run, and it
  measures only that a console with a neighbour plugged in and silent
  behaves as one alone.
- **Faceball 2000 needs its consoles to arrive apart.** Two consoles
  that reach its Inter-face screen on the same frame never count each
  other, and the second stops taking input: on two linked SameBoys as on
  gb-c, so it is the game's own handshake and not a fault of either
  cable. The scripts take the second console there about 500 frames
  after the first; it then counts two players and both enter the arena.

## Closing review

**The mechanisms.** Each of M1 to M11 is in the code as a mechanism, with
no case for a ROM, a test or a pattern of code:

| Mechanism | Where it lives | What holds it |
|---|---|---|
| M1, M2 the port and the internal clock | `src/core/serial.c`, phase 3's divider of the system counter | docboy `serial/` and `interrupts/serial_*`, `test_serial` |
| M3 the external clock, a pulse dropped with `SC` bit 7 clear | `gb_serial_clock()` | `test_serial`, `sameboy_link_basic`, `_dropped`, `_late`; docboy's `slave_sc_00` pair `EXPECT fail` |
| M4 when a bit goes out and comes in | `serial_bit_start`, `serial_bit_end`, the cable's latch in `src/link/link.c` | `sameboy_link_sb-master`, `_sb-slave`, `test_link` |
| M5 nothing connected | no callback set: `$FF` | `test_serial`, docboy `serial/` |
| M6 two masters, two slaves | the cable and the session's order, no case of its own | `sameboy_link_masters`, `_slaves` |
| M7 `SC` and `SB` rewritten in the middle | `serial.c` | docboy `serial/`, `sameboy_link_sc-master`, `_sc-slave` |
| M8 `STOP` | phase 6's frozen counter; the session still gives the stopped console its turns | `sameboy_link_stop-master`, `_stop-slave`, `sameboy_link_halt` |
| M9 the models with the port | `gb_link_init()` | `test_link`, `sameboy_link_halt@sgb2+dmg-b`, `@sgb2-host+dmg-b`, `sameboy_link_refuses_sgb` |
| M10 keeping two consoles in step | `gb_link_next()`, `gb_link_step()`, `gb_link_hold()` | every `sameboy_link_*` comparison, `test_link` |
| M11 states with two consoles | `gb_link_save_state()`, the session's file in the persistence codecs | the `link-session-*` tests, their digests on the seven CI targets |

`docs/HACKS.md` gains nothing in this phase.

**The questions.** Q1 to Q9 are decided (above). Left for later phases,
each written where that phase will read it:

- The 24 clocks of the longest step and the lead counted in plain
  clocks hold while every linked model runs at 4,194,304 Hz. Phase 15
  looks at both again for the CGB's double speed, where SameBoy weights
  its offset by each console's rate ("Step 4 as built", the addendum's
  differences).
- Four cores under D7's rule run at 3.4× to 4.2× each: phase 17 starts
  with a profile of one core ("Measurements").

**The gate, criterion by criterion.**

| Criterion | Evidence |
|---|---|
| docboy `serial/` (75) and `interrupts/serial_*` (8) | `tests/roms/docboy.cmake`: all pass but `serial_abort_to_81_sc_round1`, `EXPECT fail` as on SameBoy |
| docboy's two-player pair | `docboy-serial-two-players-basic-transfer`: both screens show `ok.png`; the `slave_sc_00` pair `EXPECT fail` |
| The synthetic pairs against two linked SameBoys | `sameboy_link_<pair>`, twelve pairs, each with its `sameboy_link_cable_<pair>` that must diverge with no cable |
| An SGB2 linked to a DMG; an SGB refused | `sameboy_link_halt@sgb2+dmg-b`, `@sgb2-host+dmg-b`; `test_link` |
| Unit tests | `test_serial`, `test_link`, `test_romtest_serial_bits`, `test_frontend_loop` |
| Commercial ROMs | "Commercial ROMs" above |
| A linked session's state round trip | the `link-session-*` tests, cut with a byte in flight, one digest on every target; single consoles' digests unchanged |
| Every earlier test keeps its verdict | the whole suite on `main` and on the maintainer's machine: 3,666 of 3,666 pass on the maintainer's machine with the local ROMs and the held-out tests on, none skipped, no compiler warning |
| Speed | "Speed" above |
| The headless mode's hashes against `gb-romtest`'s | the `link-session-*` tests' headless runs |
| Second part | every line of the addendum's checklist passed on the maintainer's machine on 2026-12-15, the Pokémon trade among them |
| Dossier review | this section and the next |
| Held-out | "Held-out run" above: five of five |
| Budgets | below |

The maintainer confirmed the closing on 2026-12-15: phase 14 is closed
and phase 15 is the active one. The held-out five run as gate tests from
then on.

**Budgets at closing.** `serial.c` with its header 197 of 500 lines; the
link library 327 of 400; `state.c` 579 of 600, untouched by this phase;
the SDL3 player 6,714 of its indicative 7,000, the headless mode 921 of
1,200 and the linked pair 283 of 500.

## The differences from SameBoy, one at a time

Every difference from SameBoy noted in this dossier, gathered and put
to the maintainer one at a time at closing. None is of kind (b), away
from both SameBoy and the hardware; all are of kind (a), internal to
how SameBoy or its frontends work.

Nine were decided by the maintainer while the phase was built, each in
the decision log:

| Difference | Decided |
|---|---|
| The library refuses an SGB on the NTSC or PAL clock; SameBoy's frontends link any two consoles (D8) | Q7, 2026-12-14: refused |
| `sent` stays in `gb_serial` and in the state, read by nothing ("Step 2 as built") | 2026-12-14: it stays |
| The cable's latched bits and the lead are in a session's state; SameBoy keeps them in its frontend, outside any state ("Step 4 as built") | Q8, 2026-12-14 |
| The clocks an SGB2 has been held of its frame are part of a session's state ("Step 4b as built") | 2026-12-15 |
| The player's menu opens the second console; SameBoy joins two documents already open (A2) | 2026-12-15 |
| Console 1's audio queue paces the session and console 2's is only capped; SameBoy's slave runs in turbo behind its master (A3) | 2026-12-15 |
| The second window starts muted and says so (A3, amended) | 2026-12-15 |
| The slots are each console's own and the player saves no session as one, as SameBoy's; the benches can (A6) | 2026-12-15 |
| One ROM file on both consoles, the second with its files apart as `rom.sa2`; SameBoy never has it (A8) | 2026-12-15 |

The other thirteen were noted as the steps were built and were put to
the maintainer on 2026-12-15, one decision each. All thirteen are left
as they are and documented:

| # | Difference | Decision |
|---|---|---|
| 1 | SameBoy logs a pulse or a request that finds the port on its internal clock; gb-c drops it in silence ("Step 2 as built") | Left: the pulse is dropped on both |
| 2 | SameBoy's bit callbacks pass `bool`; gb-c's pass `int`, as the public header's other callbacks do ("Step 2 as built") | Left |
| 3 | The session's lead runs on from the start of the session; libretro's `delta`, a local of its `retro_run()`, starts anew at every frame, while SameBoy's Cocoa frontend keeps its `_linkOffset` ("Step 1 as built", "Step 3 as built") | Left: the bench runs both sides under gb-c's variant, and it is no obstacle to phase 22's libretro core, whose `retro_run()` asks the library for turns and finds the lead kept, and saved in the state |
| 4 | SameBoy's frontend sets the cores' serial callbacks itself; here the frontend's own callbacks call the library ("Step 3 as built") | Left |
| 5 | A session's state is one file of gb-c's own, for the benches and the headless mode; SameBoy's frontends save each console apart ("Step 4 as built") | Left: it is what the gate's round trip cuts |
| 6 | SameBoy counts an SGB2's held frames in the console's own time and runs its display through them; gb-c's core is not run and the session and the host count the time ("Step 4b as built") | Left: the traces agree from power-on |
| 7 | SameBoy's master is paced by the wall clock at each VBlank; gb-c's player by its audio queue, as since phase 9 (the addendum) | Left |
| 8 | At its cap SameBoy's audio client drops its whole buffer, and its slave has no cap; gb-c drops only what is over the cap (the addendum, "Step 5b as built") | Left |
| 9 | SameBoy weights its offset by each console's clock rate; the lead counts plain clocks, the same thing while every linked model runs at 4,194,304 Hz (the addendum) | Left, and phase 15 looks at it again for the CGB's double speed |
| 10 | A state of one SGB2 loaded in the middle of its hold starts the held frame anew, since a single console's state does not carry the cable's count ("Step 5b as built") | Left: the CPU is let go less than a frame later |
| 11 | SameBoy's `disconnectLinkCable` leaves the bit callbacks on both cores; gb-c takes both off, so a master reads `$FF`, as the hardware with nothing connected ("Step 5b as built") | Left: gb-c is on the hardware's side here |
| 12 | Either of SameBoy's two documents may be closed; gb-c's first window is the player and closing it quits ("Step 5c as built") | Left |
| 13 | With the cable in, a console's motor shakes only the gamepads that play it; SameBoy's frontends shake the gamepad of the one console they run ("Step 5d as built") | Left |

The `$FE` of two masters is not in the list: it is SameBoy's own result,
copied (Q9).

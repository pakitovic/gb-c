# Phase 16 research dossier — Game Boy Advance in GB/CGB mode

This is the phase 16 dossier required by the phase cycle in `AGENTS.md`.
It is written before any phase 16 code and reviewed by the maintainer
first. It describes what changes when a Game Boy or Game Boy Color
cartridge runs on a Game Boy Advance, how SameBoy and the others model it,
what the hardware dumps say, and the steps, gate and questions proposed.

**Status: Q1 to Q5 were put to the maintainer one at a time on 2026-12-24
and are decided** ("The questions, as decided"). D1 to D8 are proposals
where a question did not settle them, and are confirmed when the step that
needs them starts, as phase 15 did. Every step is built ("Step 1 as built"
and those after it), and the closing review is done ("Closing review").
The phase is closed.

Metaphor: the AGB is not a new house, it is the CGB-E moved into a new
building. The rooms are the same. What changes is the plumbing the
builder replaced (the sound is mixed digitally), a window that was bricked
up (infrared), and a few light switches that now flicker when you flip
them (`TAC`, turning the LCD off).

Every claim says how it is known: **read** (in a source at its pinned
commit), **measured** (run or counted here), **inferred** (concluded from
those, not checked).

## The short version

1. **One new model, the AGB-A.** The AGB-0 is the AGB-A with another boot
   ROM, and the Game Boy Player is the AGB-A without switch bounce, which
   gb-c does not emulate. Neither needs an enumerator (D2, Q2).
2. **The size is small.** SameBoy tells the AGB from the CGB-E at about 20
   places. No row of the budgets has to grow, if the model predicates
   leave `cgb.c`, which is full, for a small unit of their own (D4, Q3).
3. **The main risk is in gb-c's own predicates.** "CGB-D or later" is
   written today as "a CGB that is not early". An AGB would fall into it
   at four APU sites where SameBoy excludes it ("The predicates").
4. **SameBoy's AGB is not the whole AGB.** A test suite that gb-c had not
   used, AntonioND's `gbc-hw-tests`, has dumps from a real GBA and a real
   GBA SP. They show behaviours SameBoy lacks, `TAC` writes and the LCD's
   turning off among them. One of them already has a mechanism that
   reproduces the GBA's dumps almost to the byte (M8). They enter under
   three conditions (Q1).

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| SameBoy | `ea667ad79aa28409f034b1fd6da7304e1844750d` | The model: every place that tests `> GB_MODEL_CGB_E`, `<= GB_MODEL_CGB_E`, `>= GB_MODEL_CGB_E` or names a CGB so that the AGB falls outside |
| Pan Docs | `728441a` | "Power-Up Sequence", "Game Boy Advance audio" (`Audio_details.md`), "Detecting GBA" (`CGB_Registers.md`), "FEA0-FEFF range" |
| AntonioND, `gbc-hw-tests` | `631e60000c885154a8526df0b148847f9c34ce42` (2015, MIT) | 154 test directories with the battery RAM dumped from real consoles; new to gb-c |
| AntonioND, "The Cycle-Accurate Game Boy Docs" (TCAGBD) | in `giibiiadvance` at `ccb40c3c` | The same author's prose on what those dumps mean |
| Gambatte-Speedrun (`pokemon-speedrunning/gambatte-core`) | `5a41a68c` | The only emulator read with AGB timing SameBoy lacks |
| docboy | `63fba7b0` | Has no AGB |
| vibeEmu | `80bcb009` | An AGB-0 and an AGB, far less than SameBoy's |
| gb-cycle | `6cd5e367` | Lessons only (`AGENTS.md`, oracles) |
| Mooneye Test Suite | `31510e12` | README, "Hardware testing": the units each test was run on |
| c-sp game-boy-test-roms | v7.0 (already the build's) | Mooneye, wilbertpol, SameSuite, AGE, Gambatte, Mealybug |
| whichboot, which.gb | `137c95da`, `01411533` | What tells the AGB revisions apart |
| The official boot ROMs | below | Kept outside the repository |

## Where gb-c stands

Measured on `main` at `c12a326` with `tools/checks/line_budgets.py`.

| Unit | Lines | Budget | Left | What the AGB asks of it |
|---|---|---|---|---|
| CGB system registers (`cgb.c`) | 400 | 400 | **0** | the model predicates, `RP` |
| CGB save state (`state_cgb.c`) | 300 | 300 | **0** | the repeat limit, if M7 enters (a replaced line) |
| Save states (`state.c`) | 596 | 600 | **4** | nothing: the model is one byte already |
| DMA | 577 | 600 | **23** | one model more in the collision (M5) |
| Joypad | 250 | 250 | **0** | nothing: no bounce |
| Board detection | 240 | 250 | 10 | nothing |
| APU | 2,263 | 2,500 | 237 | M3, and what M2 reports |
| Audio output module | 411 | 600 | 189 | M2, the digital mix |
| Timer | 296 | 500 | 204 | M8 |
| Write landing | 268 | 400 | 132 | M9, if it enters |
| PPU | 2,908 | 4,000 | 1,092 | M7, M9 |
| Bus | 844 | 1,000 | 156 | nothing |
| CPU | 1,229 | 2,000 | 771 | nothing |

**The AGB adds no block to the save state** (inferred): none of the
mechanisms below holds state the CGB's does not, but for M7's parity,
which is left out. The state's digest differs by the model's byte.

The APU's work splits in two. The core reports each channel's level and
the registers of the mix; `src/audio/` mixes them. So most of the AGB's
sound (M2) lands in the audio module, not in `apu.c`.

## The models

**Read.** SameBoy has one AGB, `GB_MODEL_AGB_A` (`$207`), and
`GB_MODEL_GBP_A`, the same number with bit `$20`. `GB_MODEL_AGB_0`,
`_AGB_B`, `_AGB_E` and `_GBP_E` are named and commented out
(`Core/model.h`).

| Console | Chip (Mooneye README) | What it is here |
|---|---|---|
| GBA, first units | CPU AGB (0) | The AGB-A with `cgb_agb0_boot.bin` |
| GBA | CPU AGB A | **The model of this phase** |
| Game Boy Player | CPU AGB A E | The AGB-A: SameBoy reads the bit only for switch bounce (`Core/joypad.c:8`) |
| GBA SP and later | CPU AGB B, B E | Out of scope (roadmap) |

- **AGB-0.** `cgb_agb0_boot.bin` differs from `cgb_agb_boot.bin` in 2
  bytes, the same logo fix that separates `cgb_boot.bin` from
  `cgbE_boot.bin` (`docs/research/phase-15.md`, "Evidence: the boot
  ROMs"). Measured: SameBoy's AGB gives the same verdict on Mooneye's
  `boot_regs-A`, `boot_div-A` and `boot_hwio-C` with either. No source read
  shows another difference. A boot ROM never makes a model in gb-c, so the
  AGB-0 is a pairing.
- **Game Boy Player.** The roadmap noted that Gambatte-Speedrun times it
  as a platform of its own. Its core has one flag for the AGB and nothing
  for the Game Boy Player (read), so nothing there tells the two chips
  apart either.
- **AGB-B and later are really different**, so leaving them out is a
  choice and not a shortcut. `which.gb` v0.4 tells the AGB from the AGS by
  a VRAM read at the end of mode 3, and the dumps differ too (M8).

## Mechanisms in scope

Each gives the mechanism, its sources, how SameBoy does it, what gb-c has
and what evidence checks it.

### M1. The boot ROM and the state it leaves

- **Read.** `cgb_agb_boot.bin` is the CGB's boot ROM with an `inc b` near
  its end. In CGB mode it leaves `AF` = `$1100` and `BC` = `$0100` where a
  CGB leaves `$1180` and `$0000`. With a DMG cartridge `B` is the title's
  checksum plus one, with `Z` and `H` from that `inc` (Pan Docs,
  "Power-Up Sequence", footnotes `agbdmg_f` and `cgbdmg_b`; TCAGBD 3.2).
  `B` bit 0 is the official way for a game to know it runs on an AGB (Pan
  Docs, "Detecting GBA").
- **Read.** The handoff comes 1 M-cycle later than a CGB's: the counter is
  `$1EA4` and not `$1EA0` with a CGB cartridge, `$2680` and not `$267C`
  with a DMG one (TCAGBD 5.1; whichboot's README; Gambatte-Speedrun's
  initial state). The PPU is 4 dots further on too.
- **gb-c.** `src/core/gb.c` has the CGB-E's handoff with no boot ROM; the
  AGB's is that plus the `inc b` and 4 clocks. Power-on WRAM is random as
  the CGB-E's in SameBoy, which marks it "Unverified" (`Core/gb.c:1459`).
- **Tests.** Mooneye `boot_regs-A` and `boot_div-A` (and wilbertpol's
  `boot_regs-A`); whichboot; `gbc-hw-tests` `cpu_registers_initial_*` and
  `sys_clocks_init_*`, with GBA and SP dumps that agree.

| Image | SHA-256 |
|---|---|
| `cgb_agb_boot.bin` | `fe3cceb79930c4cb6c6f62f742c2562fd4c96b827584ef8ea89d49b387bd6860` |
| `cgb_agb0_boot.bin` | `fe2d45405531756d87622abde6127c804bd675cb968081b2c052497a470ffeb2` |

### M2. Sound is mixed digitally

- **Read** (Pan Docs, "Game Boy Advance audio"; SameBoy `Core/apu.c`,
  `GB_apu_is_DAC_enabled()`, `agb_bias_for_channel()`,
  `update_sample_internal()`). An AGB sums the channels as numbers. So:
  1. there is no DAC per channel: one that is "off" is a channel playing
     0, and nothing discharges;
  2. a channel that `NR51` connects to no side is also a channel playing
     0, not an absent one, so it adds a constant;
  3. channel 3 comes out inverted, with a silence level of its own (7);
  4. while pulse 1, pulse 2 or noise is active, SameBoy adds its current
     volume as a bias, which centres the wave. It cites no source for it.

  In SameBoy each side of a channel is `(15 - (2 * level + bias)) *
  volume`, or `(15 - silence) * volume` when it is not connected.
- **gb-c.** `src/audio/audio.c`, `channel_out()` and `dac_gain()`, is the
  analog version. The AGB needs a second rule there, chosen by the model
  when the module is initialised, and one more report from the core: the
  bias is the channel's volume while it is active, which the module does
  not know today.
- **Not taken.** SameBoy's interference noise (`:287-335`) is tuned by ear;
  phase 8 left the DMG's out (`docs/research/phase-8.md`, D13).
- **Tests.** No test ROM can hear the output. The check is
  `sameboy-compare audio` against SameBoy's AGB, and unit tests of each of
  the four rules.

### M3. The APU's glitches: neither a CGB-E nor a CGB-C

**Read**, SameBoy `Core/apu.c`, and **measured** with SameSuite.

| Case | CGB-C and older | CGB-D, E | AGB |
|---|---|---|---|
| Wave RAM read while channel 3 plays (`:1214`) | the byte being played | the same | `$FF` |
| Wave RAM write while it plays (`:1792`) | lands on that byte | the same | ignored |
| `NRx4` step back in double speed (`:1919-1930`; H6) | odd countdown only | always | **odd countdown only** |
| `NRx4` restart, the phantom duty step and the extra delay (`:1945-1964`) | no | yes | **no** |
| The double-speed variant of the restart delay | yes | no | no |
| Envelope tick postponed in double speed (`:736`) | no | yes | **no** |
| Channel 3's wave bus and `NR30`-off glitches (`:897`, `:1081`, `:2051`) | yes | yes | no |
| `NR43` (`:1444-1530`) | theirs | theirs (H3, H8) | two passing values, "a *very* rough approximation" |
| Everything else SameBoy splits at the CGB-C | old | new | new |

- **The wave RAM lock** has a hardware source beside SameBoy: Pan Docs and
  SameSuite's `channel_3_wave_ram_locked_write` ("Except on AGB, where the
  write is simply ignored").
- **The step back and restart** are checked by
  `channel_1_freq_change_timing-A`, the one SameSuite ROM named for the
  AGB. SameBoy's AGB passes it and its CGB-E and C fail it.
- **Channel 3 stopped by its length** has a case SameBoy itself comments
  "TODO: wtf?" (`:766-775`). No registered test asks for it: it stays out.
  Step 4 measured that it is all of CH3 that is left ("Step 4 as built").
- **`NR43`** has the two passing values only when bit 7 of the new value
  is clear, since step 10 ("Step 10, its first part"). With it set they
  stay out, as Q4 has it: SameBoy says the pattern "isn't very consistent"
  and then uses the CGB-E's tables "arbitrarily".

### M4. The small registers

- **`RP` (`$FF56`)**: an AGB has no infrared port (Pan Docs,
  `CGB_Registers.md`, the infrared section; SameBoy
  `Core/memory.c:720-732`, `Core/timing.c:145`). It reads
  `(written & $C1) | $3E`: bit 4 reads 1, as on every CGB but the E, and
  it never sees light. **Measured** on
  hardware: `misc_rw_registers_gbc_mode`, 64 bytes, where the SP reads bit
  1 as 1 and the GBC as 0; SameBoy's AGB gives the SP's dump exactly.
  gb-cycle reads `$FF` here, which that dump contradicts.
- **`$FEA0`–`$FEFF`**: the nibble pattern of the CGB-E, writes ignored
  (Pan Docs; TCAGBD 2). **Measured**: SameBoy's AGB gives the GBA's and
  SP's dumps exactly on all four `oam_echo_ram_*` ROMs. gb-c already has
  the pattern for the CGB-E.

### M5. OAM DMA and HDMA collisions

- **OAM DMA, a CPU write to the bus the DMA reads** (SameBoy
  `Core/memory.c:1838-1870`). The byte copied becomes the CPU's, as on the
  CGB-A and 0, unless the CPU wrote to OAM; and a write below `$A000` goes
  on to the cartridge as on the CGB-E. In gb-c this is one model more at
  `src/core/dma.c:255` and `:262`.
- **HDMA against a CPU access** (`:1947-1976`). In single speed only
  SameBoy's CGB-E corrupts a byte; the AGB loses it, which is what gb-c
  does on every model (`docs/research/phase-15.md`, step 10). No change.
  In double speed SameBoy's AGB corrupts it too, and gb-c does not ("The
  differences from SameBoy, gathered for the closing", 7).
- **OAM DMA and HDMA from `$E000` up** (added by step 3; not an AGB
  matter, but found by its lists). In the dumps of the GBC, the GBA and the
  SP the cartridge's RAM answers there: `$E000`, `$FE00`, `$FEA0` and
  `$FFE0` give what `$A000`, `$BE00`, `$BEA0` and `$BFE0` hold, the address
  without its bit 14 (`dma_valid_sources_*`, `hdma_valid_sources`).
  SameBoy has nothing there. The console puts the address on the
  cartridge's bus and selects its RAM, so the answer is the cartridge's,
  and gb-c's does not give one ("Step 6 as built"; maintainer's decision,
  2026-12-24).
- **HDMA from VRAM.** TCAGBD says the copy starts with two unknown bytes
  on a CGB and AGB and one on an AGS. The dumps agree (one byte apart).
  SameBoy fails this ROM on every model: not an AGB matter.

### M6. The PPU

- **Read.** At every place SameBoy splits at the CGB-C or at the CGB-E,
  the AGB is with the later one: the line 153, `LY`=`LYC`, the fetcher,
  OAM blocking, the halted DMA's scan, the VRAM read at the end of mode 3.
- **Measured.** SameBoy's AGB and CGB-E give the same verdict on the 47
  AGE ROMs, and both match Gambatte's **17 `_gba.png` pictures** with no
  differing pixel (13 of them with black and white swapped, which is the
  pictures' own fault: "Step 3 as built"). SameBoy's CGB-C fails all 17. These are the only PPU
  pictures with an AGB reference.

### M7. The repeated frame and the frame's parity

- **The repeated frame.** With the LCD off a CGB keeps the last picture
  for 144 lines and 1,820 clocks; the AGB for 144 lines and 2,991
  (`Core/display.c:2203-2206`: "no clue where the AGB constant comes from
  (These are measured and confirmed)"). It is one constant in gb-c,
  `GB_PPU_REPEAT_CLOCKS`, which phase 15 matched to SameBoy's.
- **Frame parity** (`:1515-1527`, `Core/memory.c:1544`). SameBoy counts
  the odd and even frame by time on an AGB. It feeds only frame blending
  in the presentation. gb-c's core has no parity: out.

### M8. `TAC` writes: a glitch SameBoy does not have

**What the hardware shows** (measured, on `gbc-hw-tests`' dumps). On a DMG
or CGB, enabling the timer does not tick `TIMA` in general. On an AGB it
does, when the counter bit the *old* clock select watched is 1 and the new
one is 0, **even though the timer was off**.

**Mechanism (inferred).** The timer ticks on a falling edge of `enable AND
selected bit` (Pan Docs, "Timer obscure behaviour"). A `TAC` write changes
the enable and the two select bits. If the enable arrives before the
multiplexer switches, the edge detector sees 0, then 1 from the old bit,
then 0 from the new one: a falling edge. TCAGBD says as much: "a race
condition", and "AGB and AGS seem to have strange behaviour even in the
other statements". One more case follows the same idea. From select 1
(`01`) to select 2 (`10`) both select bits change, and the dumps need the
multiplexer to pass through select 0 (`00`) on the way, whether the timer
was on or off. That pass can drop a high input but not raise a low one
("Step 7 as built").

**Checked** by adding that rule to a throwaway build of SameBoy's AGB and
comparing with the dump of the GBA. Bytes that differ:

| ROM | SameBoy | Gambatte-Speedrun's rule | With the pass through `00` |
|---|---|---|---|
| `tac_set_disabled` (31,748 bytes) | 1,404 | 124 | **4** |
| `tac_set_enabled` (31,748) | 112 | 112 | **0** |
| `tac_set_everything` (32,768) | 1,664 | 128 | **0** |

Passing through select 3 instead leaves 128 bytes in the last ROM, so the
dumps tell the two apart. The 4 bytes left are one case, repeated for
the two speeds and two equal `TAC` values: the glitch overflows `TIMA` from
`$FF` and an ordinary tick falls right after it, which the GBA loses and
the trial build counts. It looks like the reload hiding the tick
(inferred); step 7 settles it with gb-c's own reload states.

**What this does not show.**

- It is one GBA, whose chip revision its author does not record.
- The SP is different: with the timer off only select 1 to 3 glitches. The
  rule cut to that gives 3, 0 and 354 differing bytes on the SP's three
  dumps and 0 on the five smaller ROMs.
- The transition from `10` to `01` shows no pass through a third value.
  The model does not say why it is not symmetric.
- The two GBC dumps of `tac_set_everything` differ from each other and
  from SameBoy, so the CGB has a race of its own. It is not this phase's.

**gb-c.** `src/core/timer.c` already models the edge, with `sample_input()`
after a `TAC` write. The AGB's case is two more samples of the same
function, one with the new enable and the old select and one with select 0,
the second only while the input is high. It is a mechanism, not a table.

### M9. The edges of the LCD: two more cases SameBoy lacks

- **Turning the LCD off** (TCAGBD 8.2): "The LCD is turned off the same
  cycle the bit 7 of LCDC is set to 0 in all GB models except for AGB and
  AGS, where the LCD stays on for 1 more cycle", so an interrupt raised in
  that cycle still reaches `IF`. **Measured**: `vbl_mode1_lcdoff_*`, one
  byte, the same on the GBA and the SP; SameBoy's AGB gives the CGB's. In
  gb-c it would be a landing point in `write_land.c`.
- **The end of mode 1's `STAT` interrupt.** TCAGBD's tables have the
  mode 1 source high one M-cycle less at the end of VBlank on an AGB
  (8.10.2, 8.10.3). **Measured**: `mode1_disablestat_end_*`, one byte, SP
  dumps only; SameBoy's AGB gives the CGB's.
- **Gambatte-Speedrun** has related cases: on line 153 `LY` reads 0 one
  clock later (`video.h:135`), the mode bits read 1 one clock longer
  (`video.cpp:808`), and the `LYC` flag stays one clock longer in single
  speed (`:820`). It cites no test, and its test runner says "FIXME:
  Actual AGB results".
- **Not reconciled.** One source says the mode 1 *interrupt* ends earlier
  and the other that the mode 1 *bits* last longer. Both could come from
  one cause, the CPU sampling the PPU at another point of the M-cycle, or
  be two facts. The step starts by finding out, and what gets no mechanism
  stays red (`AGENTS.md`, anti-hack rule 1).

### M10. The serial port: seen, not understood

`sio_irq_delay` and `sc_change_freq_gbc` differ on the SP. With the fast
clock the interrupt comes after 27 or 29 M-cycles, alternating by the
start's phase, where a GBC always gives 28 and SameBoy's AGB always 29.
There is no GBA dump of either. **Proposed: out**, noted here.

### What is not in this phase

The AGS and the AGB-B and later; the GBA's own mode; the Game Boy Player's
software; infrared for the CGB (phase 20); switch bounce; interference
noise.

## The predicates: the phase's main risk

`gb_is_cgb()` is a range of enumerators, and `apu.c` and `ppu.c` each have
a `cgb_de()` that means "a CGB that is not early". Once the AGB counts as a
CGB, every site answers for it without anyone having looked. Sites read
one by one against SameBoy:

| Site | Today | The AGB needs |
|---|---|---|
| `ppu.c`, every `cgb_de()` | D, E | the same as D, E |
| `apu.c:1169`, `:1311`, `:1339`, `:1382`, `:1408`, `:1825`, `:1831`, `:1912-1919` | D, E | the same as D, E |
| `apu.c:1019`, envelope postponed | D, E | **not** |
| `apu.c:1220`, step back (H6) | D, E; others with an odd countdown | **as the others** |
| `apu.c:1254`, phantom step and extra delay | D, E | **not** |
| `apu.c:1845`, `NR43` tables (H3) | E | **not** (Q4) |
| `cgb.c:132`, `RP` bit 4 | 0 on the E | **1** |
| `dma.c:262`, the write goes on | E | the same as E |
| `dma.c:255`, the byte becomes the CPU's | A, 0 | the same as A, 0 |
| `ppu.c:275`, `:414` | E | the same as E |
| `gb.c`, power-on RAM and handoff | by model | M1 |

So two names are needed where there is one: "D or later", with the AGB,
and "exactly D or E", without it. The bold APU rows are the ones that
would go wrong in silence, and one ROM, `channel_1_freq_change_timing-A`,
covers only part of them: each needs a unit test of its own.

The lines are those of `main` at `c12a326`, before step 1. `:1339` is
`NR10`'s glitch, which SameBoy splits at `model <= GB_MODEL_CGB_C`
(`Core/apu.c:1226`): this table had it with the phantom step, whose two
cases both sit under `:1254`, and step 1 corrected it.

### The hacks on an AGB

None is added by this proposal. H4 and H5 (`LYC` and `STAT` writes on a
CGB) and H7 (the LFSR's `$0055`) apply as on every CGB, since SameBoy does
not ask the model there. H6 applies as on the CGB-C, with an odd countdown.
H3, H8 and H9 name one CGB each and do not apply. `docs/HACKS.md` gains the
AGB in the entries of the first four.

## How the others do it

| | SameBoy | docboy | vibeEmu | Gambatte-Speedrun | gb-cycle |
|---|---|---|---|---|---|
| Models | AGB-A, GBP-A | none | AGB-0, AGB | one flag | AGB-0, AGB-A |
| Boot state, 4 clocks later | yes (boot ROM) | — | yes | yes | yes (boot ROM) |
| Digital mix | yes | — | no | no | no |
| Wave RAM lock | yes | — | partly | yes | yes |
| `NRx4`, `NR43` of its own | yes | — | no | no | no |
| `RP` with no receiver | yes | — | no | yes | reads `$FF` |
| Collisions of the DMA | yes | — | no | no | no |
| `TAC` glitch | **no** | — | no | **yes**, but for the pass through `00` | no |
| LCD edges (M9) | **no** | — | no | partly | no |

**gb-cycle's pitfall** is to have two names, AGB-0 and AGB-A, that behave
the same and differ only by boot ROM. It costs a model everywhere (states,
lists, menus) and buys nothing. D2 avoids it.

**docboy** offers nothing to compare with, so it cannot arbitrate between
SameBoy and the dumps, as it did in phase 15.

## Decisions proposed

### D1. Scope

The AGB-A in GB and CGB mode: M1 to M8, and M9 as far as Q1's conditions
let it in.

### D2. One enumerator, `GB_MODEL_AGB_A = 14`

The AGB-0 and the GBP get none (Q2). The tools call it `agb-a`. Both AGB
boot ROMs are paired with it by SHA-256, `cgb_agb_boot.bin` by default.

### D3. An AGB is a CGB, asked by family

`gb_is_cgb()` answers yes for the AGB: it has the banks, the palettes, the
double speed and the compatibility mode. The predicates are split as "The
predicates" says, in a refactor of its own before the model exists.

### D4. The predicates move out of `cgb.c`

They are not registers, `cgb.c` has no line left, and they are the part
that grows. A new unit, `src/core/model.c` with its header, takes them
with a strict row of its own (Q3). No other row changes. Should M9 or M2
not fit, the step stops and asks.

### D5. SameBoy's AGB cases enter as its CGB's did

Each behind a comparison or a unit test that turns red without it. What
SameBoy itself calls a rough approximation or cannot explain stays out
until a registered test asks for it (`NR43`, channel 3's length case).
Shantae asked for a part of `NR43`'s ("Step 10, its first part").

### D6. `gbc-hw-tests` is a new test source

Fetched at the pinned commit with a SHA-256 per file, as docboy's ROMs
are. It needs a new detector in `gb-romtest`: run for a fixed number of
frames, then compare the battery RAM with the dump, over the dump's
length. In this phase only the AGB's rows are registered. A row names the
console its dump came from. A ROM that SameBoy's AGB and gb-c's both fail
is read before it is registered `EXPECT fail`.

### D7. The player

The AGB joins the models under "Model", as "AGB-A" (the addendum below, A1;
this plan said "Game Boy Advance"). "Automatic"
stays with the CGB-E. SameBoy's colour correction has a curve and a green
mix of its own for the AGB (`Core/display.c:342-470`), which the player's
tables take. The step starts with a short addendum, as phase 15's did.

### D8. Order of the work

One thread per step. The model suggested for each is a proposal: Fable
only where the timing is fine.

| Step | What | Test written first | Done when | Model |
|---|---|---|---|---|
| 1 | The predicates split and moved (D3, D4), with no AGB yet | a unit test of each predicate over every model | every test and committed state digest unchanged | Opus 5.6 |
| 2 | The model, its boot ROMs and handoff (M1), `RP` and `$FEA0` (M4), the tools' `--model agb-a` | Mooneye `boot_regs-A`, `boot_div-A`; whichboot; unit tests of `RP` and the handoff | those pass with and without the boot ROM; no trace divergence from SameBoy's AGB through the boot ROM and on `cpu_instrs` | Opus 5.6 |
| 3 | The battery RAM detector and the lists (D6): `gbc-hw-tests`, Mooneye, AGE, SameSuite, Gambatte's 17 pictures | the lists, red where a later step owes them | each ROM is registered on `agb-a`, passing or tied to its step | Opus 5.6 |
| 4 | The APU's glitches (M3) | `channel_1_freq_change_timing-A`; a unit test for each bold row and for the wave RAM lock | those pass; every CGB verdict unchanged | Opus 5.6 |
| 5 | The digital mix (M2) | unit tests of the four rules | `sameboy-compare audio` finds no difference on Blargg's `cgb_sound` singles run on the AGB | Opus 5.6 |
| 6 | The DMA collision and the copies from `$E000` up, on the CGBs and the AGB (M5), and the repeated frame (M7) | a unit test of each | those pass; `dma_valid_sources_*` and `hdma_valid_sources` analysed (step 6); no divergence on phase 15's synthetic DMA and LCD-off ROMs | Opus 5.6 |
| 7 | `TAC` (M8) | `tac_set_enabled` and `tac_set_everything` against the GBA's dumps | both match to the byte; the case left in `tac_set_disabled` settled | Opus 5.6 |
| 8 | The LCD's edges (M9), under Q1's conditions | `vbl_mode1_lcdoff_*` | it passes by a mechanism, or stays red and analysed | Fable |
| 9 | The player and the ROM reports' AGB rows (D7) | the headless hashes against `gb-romtest`'s; the curves' unit tests | those pass, and the maintainer's checklist | Opus 5.6 |
| 10 | Local games and the closing | `sameboy-compare frames` and `audio` (Q5) | the dossier's review, the differences one at a time, the held-out run | Opus 5.6 |

Steps 4, 5 and 6 do not depend on each other. Speed needs no step: the AGB
runs the CGB's work, and the closing repeats phase 15's figure once.

### Step 1 as built

The predicates live in `src/core/model.c` and `model_family.h`, 74 lines
of the row's 120, and `cgb.c` with its header has 25 left of its 400. The
header is not `model.h` because the benches have one (`tools/common/`), and
the tests that read the core's private headers include both. `apu.c`'s and
`ppu.c`'s own `cgb_de()` are gone. Each name says which of SameBoy's tests
it stands for:

| Predicate | SameBoy | Used at |
|---|---|---|
| `gb_is_cgb()` | `GB_is_cgb()` | everywhere |
| `gb_is_cgb_early()` | `<= GB_MODEL_CGB_C` | as before |
| `gb_is_cgb_d_up()` | `> GB_MODEL_CGB_C` | every site of the table that needs "the same as D, E" |
| `gb_is_cgb_de()` | names the D and the E | the envelope postponed, the step back, the phantom step and extra delay |
| `gb_is_cgb_e_up()` | `>= GB_MODEL_CGB_E` | the DMA's write that goes on, the halted DMA's scan, the VRAM read at the end of mode 3 |
| `gb_is_cgb_e()` | `!= GB_MODEL_CGB_E`, and `NR43`'s tables (Q4) | `RP` bit 4, H3 |

The "exactly E" and "E or later" pair was not in D3's text, but the table
asks for it for the same reason as the D's.

`tests/unit/test_model.c` checks each predicate on every model and that no
model lacks a row. **It cannot see which name a site uses:** `_d_up` and
`_de`, and `_e_up` and `_e`, answer the same on all thirteen models, so
swapping them at a site changes nothing until the AGB exists. Each site is
owed a test on the AGB that turns red with the other name:

- step 2, `RP`;
- step 3, the PPU's six: the `LYC` bit kept, the cached fetch row, line
  153, the OAM read lock (`_d_up`), the halted DMA's scan and the VRAM read
  at the end of mode 3 (`_e_up`). Swapping each in turn shows which ones
  Gambatte's pictures and AGE's ROMs see; the rest get a unit test;
- step 4, the APU's. In a trial AGB, `channel_1_freq_change_timing-A` sees
  the step back alone, not the postponed envelope or the phantom step
  (review of step 1);
- step 6, the DMA's write that goes on.

Step 2 also widens the two test helpers that find a CGB by the range of
its enumerators, in `tests/unit/test_state.c` and `test_link.c`.

### Step 2 as built

`GB_MODEL_AGB_A` is 14 and `gb_is_cgb()` takes it in, so `_d_up` and
`_e_up` hold on it and `_de` and `_e` do not, with no other line of
`model.c` changed. `RP`'s bit 4 and the nibble pattern of `$FEA0` follow
from that: `cgb.c` is as it was.

**The handoff** (M1). With no boot ROM, `gb_reset()` gives the CGB-E's and
then what the `inc b` does: `B` and its flags, and one M-cycle more in
each unit that counts. That is 4 clocks of the system counter and of CH4's
alignment, 4 dots of the PPU and, which M1 did not say, 2 APU cycles of
CH1's countdown, since the chime is playing. The power-on RAM is the
CGB-E's, as in SameBoy.

| What is checked | How |
|---|---|
| The registers, I/O, counter and APU at the handoff | `test_post_boot` against `post-boot-agb-dmg.txt` and `-cgb.txt`, dumped from SameBoy's AGB |
| `B`, `Z` and `H` for title sums whose `inc b` sets each flag | `test_post_boot` |
| The PPU's dot | `sameboy_compare_dispatch-vector@agb-a` with a DMG cartridge and `sameboy_compare_dispatch-vector-cgb@agb-a` with a CGB one, since the two paths hand over on different lines: SameBoy's dump has no dot, and with 3 or 5 dots in place of 4 each diverges |
| The boot ROM, from `$0000` | 2,300,000 instructions with SameBoy's AGB, with a DMG and a CGB cartridge, and the AGB-0's with a CGB one |
| The licensee check's time | 1,500 instructions after the handoff, for four codes on both paths |
| `cpu_instrs` | 100,000,000 instructions |
| Mooneye `boot_regs-A`, `boot_div-A`, `boot_hwio-C` | with no boot ROM, with the AGB's and with the AGB-0's |
| whichboot | 600 frames with SameBoy's AGB, from both boot ROMs |
| `RP` on the D and the AGB; `$FEA0` on the E and the AGB | `test_cgb`; `RP` with `gb_is_cgb_e_up()` in place of `gb_is_cgb_e()` turns it red, the test step 1 owed |

**whichboot's sources disagree.** Its README's text gives the GBA `AF` =
`$1180`; Pan Docs, SameBoy and the boot ROM itself (the `inc b` clears `Z`
unless `B` wraps) give `$1100`, which is what gb-c prints. gb-cycle has a
picture of the ROM on an AGB (`whichboot-agb.png`, at `fca4fb1`), an
emulator's output: gb-c gives the same picture pixel by pixel but for the
grey, `#B7B7B7` there, which is no 15-bit colour, and `$4210` here, as on
the CGB-E. It is not registered: `AGENTS.md` lets in the CGB-E's alone,
and SameBoy already judges the ROM.

**`docs/HACKS.md`** names the AGB in H4 to H7, which reach it through
`gb_is_cgb()`, H6 with the odd countdown.

**For step 4, from this step's review.** With M3's wave RAM lock added
and the wave bus reads left out in a rough trial build, CH3 still diverged
from SameBoy's AGB on 47 of 50 random ROMs. The cause was not looked for;
the length stop M3 leaves out (SameBoy `Core/apu.c:766-775`) is one
candidate, so step 4 starts there.

**Until their steps**, the AGB is the CGB-E's in what steps 4 to 8 change,
but for the three APU sites of `gb_is_cgb_de()`, and the player does not
offer it: `gb-headless --model agb-a` runs it, the menu waits for step 9. So
do the ROM reports, whose AGB rows still say "missing AGB" though Mooneye's
are now registered.

### Step 3 as built

No file of `src/` changed. `ctest -L model-agb-a`, without the comparisons
with SameBoy, has 365 tests: 304 run, of which 286 pass, 8 wait for their
step and 10 fail as noted, and 61 are held out. Without `GB_HACKS` the 304
end the same way, so no test of the AGB needs a hack.

**The detector.** `battery-ram` runs a ROM for its frames, reads the
battery RAM through the public API and compares it with a dump, over the
dump's length or its first `BATTERY_BYTES`. It reports how many bytes
differ and the first one. A missing dump is `skipped`; a cartridge that
keeps less than the dump fails.

**The lists.**

| Source | Run | What is registered |
|---|---|---|
| `gbc-hw-tests` | 95 | a row a ROM (`speed_change_cancel` has two): the GBA's dump where there is one, 31, and the SP's otherwise |
| Mooneye 93, AGE 33, SameSuite 65, Mealybug 1 | 192 | the ROMs with no suffix and the `-C`, `-A` and `cgbE` ones, where SameBoy's AGB passes them |
| Gambatte | 17 | the `_gba.png` pictures |

- **Left out.** AGE's `spsw-ch2-lc-delay-cgbBCE` and `spsw-tima-cgbE` and
  Mealybug's `hdma_timing-C`, which name other models and which neither
  SameBoy's AGB nor gb-c passes; and SameSuite's
  `channel_3_restart_during_delay`,
  `channel_3_wave_ram_locked_write`, `channel_3_wave_ram_sync` and
  `channel_4_freq_change`, which SameBoy's AGB fails (M3, Q4). They pass on
  gb-c today, since it has the CGB-E's wave RAM until step 4.
- **Three AGE ROMs are registered though SameBoy's AGB fails them:**
  `lcd-align-ly-cgbE`, `m3-bg-lcdc-cgbBCE` and `m3-bg-lcdc-nocgb-ncmBCE`.
  SameBoy's CGB-E fails them the same way, and gb-c's follows AGE there
  since phase 15. AGE verified none on an AGB. They stay because the AGB
  has the CGB-E's PPU in every source read (M6): what they check is that
  the two do not part, and the first is one of those that see line 153's
  site.
- **SameSuite's `channel_1_freq_change_timing-A` already passes**: step 1's
  predicates were enough. Step 4 owes the unit tests, not this ROM.
- **28 of the 31 GBA dumps have the SP's bytes.** The others are
  `tac_set_disabled`, `tac_set_everything` and `hdma_valid_sources`.
- **Options.** `corrupted_stop`, `dma_halt_stop_speedchange` and
  `hdma_halt` wait for a button, which the test presses. Three tests
  compare the first bytes alone, the ones the ROM writes; the list says
  why for each. This corrects "Evidence", which counted ROMs that wait for
  a button, or whose dump keeps bytes from before, as failures.

**Gambatte's pictures.** Thirteen of the 17, the `dmgpalette_during_m3`
ones, have black and white the other way round: the ROMs write `BGP` =
`$FF` and then `$00`, and the pictures show the reverse. The four of
`halt/` are right. Gambatte's own runner reads no `_gba.png`, so nothing
there would have shown it. The columns where the colour changes are what
the test measures and are kept: `make_references.py` swaps the two colours
of each picture, pinned by SHA-256, and writes the committed copies
(maintainer's decision, 2026-12-24).

**Waiting for their step** (`tests/roms/pending.cmake`):

| Tests | Bytes that differ | Step |
|---|---|---|
| `dma_valid_sources_dmg_mode`, `_gbc_mode` | 32 and 32 of 260 | 6 |
| `hdma_valid_sources` | 64 of 148 | 6 |
| `tac_set_disabled`, `_enabled`, `_everything` | 1,404, 112 and 1,664, as SameBoy's | 7 |
| `vbl_mode1_lcdoff_dmg_mode`, `_gbc_mode` | 1 and 1 | 8 |

**Known failures** (`EXPECT fail`), ten ROMs with an SP dump alone, which
Q1 does not follow by itself. `tests/sameboy-compare/agb.cmake` checks
nine against SameBoy's AGB to their end, so that they keep failing as it
does; the tenth is held to the bytes it gives.

| ROM | Why |
|---|---|
| `tac_set_timer_disabled`, `tac_set_when_inc_16`, `_64`, `_256`, `_1024` | the SP's `TAC` glitch, narrower than the GBA's (M8). With the GBA's rule in a trial build, 20 bytes of the first and 12 of each of the others still differ |
| `mode1_disablestat_end_dmg_mode`, `_gbc_mode` | the end of mode 1 (M9); step 8 read it again and left it out ("Step 8 as built") |
| `sc_change_freq_gbc`, `sio_irq_delay` | the serial port (M10) |
| `speed_change_timing_fine` | `TIMA` across a speed switch's pause: 2 of 8 bytes, the first `$F5` where the GBC and the SP give `$F6`. The CGB-E and SameBoy give `$F5` too, so it is not the AGB's |

**Differences from SameBoy's AGB the lists show,** in ROMs where gb-c
gives the dump's bytes and SameBoy does not, all from phase 15 and shared
with the CGB-E: `dma_copy_during_halt_speed`, `tima_set`,
`tima_set_when_inc`, `timer_irq_delay_disable_irq` and
`ly_timings_lyc_0_gbc_mode`. gb-c follows the hardware in them; they move
it away from SameBoy alone, so neither kind of `docs/AGENT_WORKFLOW.md`
fits and the closing names them. The three AGE ROMs above are the same
kind of difference, but with a CGB-E's reference and none from an AGB.

**The PPU's six sites** that step 1 owed. Each predicate was swapped for
the other name, one at a time, and every swap turns a test red:

| Site | Name | What sees the other name |
|---|---|---|
| the `LYC` bit kept | `_d_up` | 9 of `gbc-hw-tests`, in `mode1/` and `mode2/` |
| line 153 | `_d_up` | 5: AGE `lcd-align-ly-cgbE`, `ly-cgbE` and `ly-ncmE`, and 2 of `gbc-hw-tests` |
| the OAM read lock | `_d_up` | AGE `oam-read-cgbE` and `oam-read-ncmE` |
| the cached fetch row | `_d_up` | no list; `test_cgb_mode3` |
| the halted DMA's scan | `_e_up` | no list; `test_dma` |
| the VRAM read at the end of mode 3 | `_e_up` | no list; `test_cgb_dma` |

**The held-out tests.** None of the 61 was run on gb-c in this step.
Some of the SP's may need a press or `BATTERY_BYTES`, as the others did,
which the closing will tell apart from a failure.

The ROM reports' AGB rows still say "missing AGB" until step 9.

### Step 4 as built

Three of M3's rows needed code, all of CH3's; the rest were right since
step 1's predicates, but nothing held them. `gb_is_agb()`, SameBoy's
`model > GB_MODEL_CGB_E`, joins `model.c`.

| Case | In `apu.c` |
|---|---|
| Wave RAM while CH3 plays: a read gives `$FF`, a write is lost | `wave_ram_locked()`, on the cycle of CH3's own read too |
| `NR30` turning CH3 off on the cycle before a read: the sample buffer keeps its byte | `write_nr30_off()` |
| CH3 stopped by its length: the reads stop with it | `run_wave_bus()`, and `gb_apu_address()`, which need not run the APU for them |

**What parted CH3 from SameBoy on 47 of 50 random ROMs** (step 2's
review) was the second row, which M3 lists and that trial build left out.
With it taken out again the same generator diverges on 47 of 50; with it,
on none of 100. The length stop suspected then has no part in it: that
generator never stops CH3 by its length.

**The length stop is the one difference left in CH3**, and M3's decision
to leave it out stands. As the length's last clock stops CH3, SameBoy's
AGB (`:766-775`) loads the sample buffer with a byte of wave RAM in two
cases: with the read due on the next cycle, the byte of the next sample,
with the index cut to 4 bits, so always one of the first eight bytes; and
with the count at 9, byte 0. The first resembles a read cut short, but for
the 4 bits; the second has no reading, and SameBoy says so. It has been
there since SameBoy's `94776fc` (2021), "Better (But imperfect) emulation
of the wave RAM address bug glitch", with no test ROM named. What it
changes is one sample: the byte a later trigger plays until its first
read. On random ROMs that stop CH3 by its length at short periods and look
at that byte, gb-c parts from SameBoy's AGB on 13 of 50; with the two
cases in a trial build, on none of 120. Which kind of difference it is
(`docs/AGENT_WORKFLOW.md`) no hardware reference tells; the closing takes
it with the others.

**The unit tests**, `tests/unit/test_agb_apu.c`: the three cases above,
red before the change, and one for each site of `apu.c` that asks for the
CGB-D's family, which step 1 owed. With `gb_is_cgb_de()` in place of
`gb_is_cgb_d_up()` at each of its ten sites, or the other way round at the
three of `gb_is_cgb_de()` (the postponed envelope, the step back, the
phantom step), a case turns red; so it does with `NR43`'s tables given to
the AGB (Q4), the CGB-D's shorter sweep hold or the CGB-C's longer restart
delay. `test_cgb_apu`'s table of the extra length clock gains the AGB,
which has none, from the review.

**Against SameBoy's AGB.**

| What | Result |
|---|---|
| Random writes to CH1 to CH3 with `PCM12` and `PCM34` read, 50 seeds in each speed | no divergence |
| The same for CH3 alone; lengths and `NR52`, for CH3 alone (100 seeds a speed) and for CH1 to CH3 | no divergence |
| `NR30` off at short periods, with wave RAM read and written, 25 seeds a speed | no divergence |
| Blargg's `cgb_sound` 09 and 12 and SameSuite's `channel_3_restart_during_delay`, `channel_3_wave_ram_locked_write` and `channel_3_wave_ram_sync` | no divergence; registered (`tests/sameboy-compare/agb.cmake`); each diverged before |

The three SameSuite ROMs are those step 3 left out of the AGB's list,
since SameBoy's AGB fails them: gb-c's now fails them alike.

### Step 5 as built

The core reports what an AGB's mixer sees and the output module mixes it.

| M2's rule | Where |
|---|---|
| 1. No DAC: nothing fades, the mixer never disconnects, and a channel stopped by its DAC bits is fed 0, not left at its last level | the mask of DACs is always `$0F` (`report_mix()`), and `update_sample()` in `apu.c`; `dac_gain()` and `emit()` in `audio.c` |
| 2. A channel `NR51` connects to no side adds its silence | `digital_out()`, `audio.c` |
| 3. CH3 inverted, its silence 7 | `digital_out()` |
| 4. The bias | `report_channel()`, `apu.c`: the volume of an active CH1, CH2 or CH4, in the high nibble of the channel's value, both cut to 4 bits |

**The bias travels with the level**, in one `gb_audio_what` value, and not
as three values more: the two change at the same clocks, and no other
model's reports, saved states or committed digests change size or value.
A trigger or an envelope step before the first duty step feeds no level
but moves the bias, as in SameBoy (`:463-469`).

**`gb_audio_set_model()`** chooses the mix. The loop calls it beside
`gb_audio_set_clock_rate()`, and so does `sameboy-compare audio --output`.

**The bias still has no source but SameBoy**, which cites none. No test can
hear it: what is checked is that gb-c does as SameBoy does.

**Against SameBoy's AGB**, change by change (`sameboy-compare audio`, which
now reads the bias and the mask from SameBoy too):

| What | Result |
|---|---|
| Blargg's 12 `cgb_sound` singles | no difference; registered |
| `apu-pulse`, `apu-mix`, `apu-div`, in both speeds, `apu-pulse-rt` and `apu-stop` | no difference, in the 4 bits of each level and bias; registered |
| 200 random ROMs, all four channels without `NR43`, and CH3 without lengths, 50 seeds each a speed | no difference |
| `apu-wave` | differs at change 37,058: CH3 stopped by its length ("Step 4 as built"). With SameBoy's two cases in a trial build, no difference in either speed |
| `apu-noise` | differs just after a write to `NR43`: its glitch, left out (Q4) |
| `apu-sweep-rt` | phase 15's known 2 clocks after a round trip through double speed, on the CGBs alike |

**The mix itself**, once, with a throwaway build: SameBoy's output with its
filter off, a sample every 2 clocks, against the module's at the same rate,
on the ROMs above that show no difference. Each sample is the same number,
but for these, the first four with the mixer's inputs equal on both sides:

- a change reaches SameBoy's output up to 3 samples later: its synthesis;
- until the first write of `NR50` or `NR51` after power-on SameBoy's output
  is 0, where gb-c's holds the four silences;
- while `NR52` is off SameBoy's output keeps the volume and the bias it had,
  since it mixes a channel again only when that channel is fed;
- CH1 stopped by its sweep falls silent about 127 samples (60 microseconds)
  late: SameBoy counts that change's place back from the end of the run and
  the unsigned result wraps around its buffer (`:653`, `:92`);
- three stretches of 156 to 282 samples on `apu-pulse-ds` and
  `apu-pulse-rt`, where CH2's volume leaves its 4 bits: an envelope step
  past either end takes SameBoy's counter to 16 or 255 (`:599-609`), and
  its mixer uses that number (review of PR #338, B1). gb-c's counter does
  the same, but it reports the 4 bits, 0 and 15, the width of `NRx2`'s
  volume and of `PCM12`'s levels. `sameboy-compare audio` cuts SameBoy's
  values the same way, so it does not show this difference.

The first four are of kind (a), how SameBoy builds its output. The last is
SameBoy's bookkeeping too, a counter wider than the hardware's, but it does
reach its output, for at most 0.14 ms, three times in 26 seconds; the
closing decides it with the others.

By reading only: with the high-pass filter on, a sample past 16 bits is
clamped in `audio.c`, where SameBoy stores it in an `int16_t` (`:393-395`)
and it wraps around. Kind (a).

**The tests**: the four rules in `tests/unit/test_audio.c`, the core's
reports in `test_agb_apu.c`, and the loop's choice of mix in
`test_loop.c`. Each of 23 mutations of the new code turns one red.
A value's two nibbles, and the CGB-E's lack of a bias beside a high level,
were added after the review.

**Not covered**: `rt_audio_mix()` in `gb-romtest`, which judges the
`outaudio` tests, keeps the mix with DACs. None is registered on `agb-a`;
one that is needs the digital mix there first.

**Left for step 9**: the menu does not offer the AGB yet, so the loop's
change from another model to the AGB has no test
(`gbf_loop_set_model()` refuses it).

### Step 6 as built

| Mechanism | Where |
|---|---|
| A CPU write the OAM DMA takes at `$A000` or above becomes the byte in OAM on the AGB, as on the CGB-A and 0; the write below `$A000` goes on to `src - 1`, as on the CGB-E | `gb_dma_cpu_write()`, `dma.c` |
| The picture kept for 144 lines and 2,991 clocks | `gb_ppu_repeat_clocks()`, `ppu.c` |

The DMA's files have 581 lines of their 600; the CGB's saved state stays at its 300 and its bytes do not
change on any CGB.

**From `$E000` up, nothing changes: gb-c stays with SameBoy.** The plan was
to give the cartridge's RAM to an OAM DMA and an HDMA from there, as the
dumps show. It was built, and two other ROMs contradict it:

| ROM | Cartridge RAM | What it shows from `$E000` up |
|---|---|---|
| `dma_valid_sources_*` (GBC, GBA, SP) | MBC5, enabled | a CPU's read of the external bus during an OAM DMA finds that RAM; they do not read OAM |
| `hdma_valid_sources` (GBC, GBA, SP) | MBC5, enabled | an HDMA copies that RAM |
| Gambatte `oamdma_srcE000_readFE00_dmg08_out2_cgb04c_out0` (CGB-C) | MBC5, enabled | an OAM DMA copies `$FF` |
| docboy `gdma_source_overflow_source_illegal` | MBC1, enabled | an HDMA that counts up to `$E000` copies `$FF` from the second byte on |

The mechanism that fits the four is the cartridge's own decoding. For an OAM
DMA from `$A000` up the console puts the address on the external bus, bit 14
included, and asserts the RAM's chip select; "the resulting behaviour depends
on several factors, including the connected cartridge. Some flash carts are
not prepared for this" (GBCTR, "OAM DMA address decoding"). A board that uses
A14 with that signal, as Pan Docs describes the decoding of the RAM's area
("MBCs"), does not answer `$E000`; one that ignores A14 answers it as
`$A000`. SameBoy notes the same: "This is cart specific!"
(`Core/memory.c:787`, `:1841`).

That the dumps come from a flash cart that ignores A14 is **inferred**: the
author's TCAGBD (2.9) describes such carts answering the echo area. The
consoles of docboy's ROM and the cartridges of the other two are not
recorded. No header says which board a ROM ran on, and nothing in the core
may tell them apart (anti-hack rule 3), so gb-c models the board that
decodes A14, and the three ROMs are known failures pinned to their bytes
(maintainer's decision, 2026-12-24).

**The tests.**

| What | How |
|---|---|
| The write by model, the one that goes on among them | `test_cgb_dma`, "write_collision_by_model", with the AGB: the test step 1 owed `gb_is_cgb_e_up()` |
| From `$E000` up with cartridge RAM enabled, no RAM in OAM, in the CPU's reads or in an HDMA, one that counts up from `$DFF0` among them, on the seven models | `test_cgb_dma`, `test_hdma` |
| The last clock that repeats the picture, and that count through a saved state | `test_cgb_line` |
| Phase 15's synthetic DMA, HDMA and LCD-off ROMs, 38, at both speeds | no difference from SameBoy's AGB (`tests/sameboy-compare/agb.cmake`); none has cartridge RAM |

**The checks.** Each of the 13 mutants tried on the code above (the model of
each branch, what answers from `$E000` up, the clocks of the repeated
picture, their clamp in a loaded state) turns a unit test red.
Random ROMs that write and read during OAM DMAs from below `$E000`, with and
without cartridge RAM, find no divergence from SameBoy's AGB and CGB-E.

**Differences from SameBoy, for the closing:** none is new.

### Step 7 as built

| Mechanism | Where |
|---|---|
| The new enable reaches the timer's input before the multiplexer leaves the old bit | `agb_tac_transient()`, `timer.c` |
| From select 1 to 2 the multiplexer passes through select 0, which drops a high input and never raises a low one | the same |
| A tick in cycle B, while the reload loads `TIMA`, is lost | `increment_tima()`, `timer.c` |

**Result.** `tac_set_disabled`, `tac_set_enabled` and `tac_set_everything`
match the GBA's dumps to the byte, in both speeds; before, 1,404, 112 and
1,664 bytes differed.

**The pass through select 0 is one-sided.** Sampling select 0 as a level of
its own leaves 128 bytes of `tac_set_everything`: with bit 3 at 0, bit 9 at
1 and bit 5 at 0 it would raise the input and drop it again, and the GBA
does not tick there. With bit 3 at 1, bit 9 at 0 and bit 5 at 1 it does
tick. So the pulse is seen when it goes low and not when it goes high.
**Inferred**: it is shorter than the one the early enable makes, too short
to raise the input. The dumps show what happens, not why.

**The rest of the transitions show no pass.** With a throwaway build, each
of the 12 changes of select was given each of the two other selects on the
way, as a level, as a low pulse and as a high one, 72 builds of the rule.
Only 1 to 2, through 0, as a low pulse, matches the three dumps; every
other choice leaves at least 128 bytes more. So the case is well measured,
but why the multiplexer behaves so in that change alone (2 to 1, 0 to 3 and
3 to 0 change both bits too) stays unexplained. The maintainer
accepts the narrowed rule under Q1, with that gap written down (review of
PR #340, S2).

**The 4 bytes left in the trial build** are the third row of the table. The
`TAC` write overflows `TIMA` through select 0, the input is high again, and
bit 5 falls in the same M-cycle, just as the reload loads `TMA`: the GBA
reads `TMA`, not `TMA` + 1. With `TIMA` one lower, so that the write does
not overflow it, the dump counts both ticks. It is the rule a `TIMA` write
in cycle B already follows (Pan Docs, "Timer overflow behavior"). It is
written for every model, since it is no difference of the AGB, but only the
AGB can reach it: elsewhere the overflow leaves the input at 0, and a tick
in cycle B takes `TAC` or `DIV` written in two M-cycles running, which no
instruction does (`$FF04` and `$FF07` are not adjacent). Random accesses
without such pairs, 20 million M-cycles a model, bring none on the DMG-B
and the CGB-E, and 1,753 on the AGB.

**Other sources.** Pan Docs and GBCTR describe the timer's edge and nothing
of the AGB's. docboy has no AGB, and none of Gambatte's `tima/` ROMs has an
AGB result. Gambatte-Speedrun's "timer quirk" is the first row, without the
pass through select 0.

**The tests.** `test_timer` has three cases, red before the change; of 13
mutants of the new code they kill 12, and the last changes nothing (from
select 0 the pass is the old select). The review added the change from
3 to 2, which only a ROM guarded. The three ROMs leave
`tests/roms/pending.cmake`.

**The SP's five ROMs** (`tac_set_timer_disabled`, `tac_set_when_inc_*`)
stay `EXPECT fail`, now with 20 and 12 bytes that differ. They were held to
SameBoy's trace, which has no glitch, so they are pinned to their bytes
instead (`tests/roms/gbc-hw-tests.cmake`).

**Differences from SameBoy, for the closing:** the glitch itself, on the
AGB alone. gb-c follows a GBA's dump where SameBoy does not (Q1), so, like
those of "Step 3 as built", it moves gb-c away from SameBoy alone and
neither kind of `docs/AGENT_WORKFLOW.md` fits. A game that turns the timer
on with another clock select can part from SameBoy's AGB because of it,
which matters to the comparisons with local games (step 10).

### Step 8 as built

| Mechanism | Where |
|---|---|
| In single speed the clear of `LCDC.7` lands 2 T-cycles into the write's M-cycle, and in double speed as a CGB's; the rest of the value is left where a CGB's lands, which no dump measures | `gb_land_write()`, `write_land.c` |

**Result.** `vbl_mode1_lcdoff_dmg_mode` and `_gbc_mode` match the GBA's
dumps to the byte, in both speeds, and leave `tests/roms/pending.cmake`,
which is empty again.

**What the ROMs measure.** Each waits for line 143, turns the LCD off N
M-cycles later and reads `IF`; a second sweep reads `STAT` at the same N.
In single speed the GBC stops line 144's VBlank and mode 1 requests up to
N = 4, and the GBA and the SP only up to N = 3. `STAT` reads the same on
the three, mode 1 from N = 5. In double speed the three agree: the last
write that stops the requests is the tenth, and mode 1 reads from the
eleventh.

**The landing point is measured in both speeds.** In a throwaway build the
clear was landed d T-cycles into its M-cycle, with d from 0 to 4 for each
speed apart:

| d | Single speed | Double speed |
|---|---|---|
| 0 (the CGB's, and SameBoy's AGB) | 1 byte differs | matches |
| 1 | 1 byte differs | matches |
| 2 | **matches** | **matches** |
| 3 | matches | 1 byte differs |
| 4 (a whole M-cycle) | matches | 1 byte differs |

**Single speed asks for the delay and double speed does not.** In single
speed the dumps need 2 T-cycles or more, and 2 is the least. In double
speed they fit 0, 1 and 2 alike: no dump there contradicts SameBoy, and
no registered test would turn red without a delay, which Q1 asks for. So
the clear lands late in single speed only, and in double speed it lands
as SameBoy's does, with the CGB's (maintainer's decision, 2026-12-24,
after the review of PR #341, B2). TCAGBD's "1 more cycle" (8.2) holds in
single speed and not as a whole M-cycle in double speed, where its
author's own GBA gives the GBC's bytes.

**Open.** One delay of 2 T-cycles at both speeds, half an M-cycle, also
fits every dump, and is the simpler circuit: the chip taking the clear on
the other half of the CPU's cycle (**inferred**). No delay counted in
dots fits both speeds. A dump of a double-speed write that lands within 2
T-cycles of a request would tell the two apart; none is known. The dumps
show when the LCD goes off, not what delays it.

**What the dumps rule out.** That the VBlank request itself comes earlier
on an AGB: `mode1_disablevbl_*`, which writes `IF` around the same edge,
has the GBC's bytes on the SP. That every `LCDC` write lands later, the
one that turns the LCD on too: the PPU would start as much later, and the
write that turns it off would stand where it did. That the LCD starts
earlier: the `STAT` sweep would move, and it reads the same on the three
consoles (**inferred** from the sweep; not built).

**What rests on gb-c's own alignment.** The table needs the dot on which
line 144 requests VBlank to be right inside the M-cycle.
That is SameBoy's model, held by the CGB's tests, and no AGB test checks
it apart. Were it a T-cycle off, the same dumps would ask for another d.
It is also one GBA and one SP, of 2015, as for `TAC`.

**Other sources.** Pan Docs and GBCTR say nothing of the AGB's LCD.
SameBoy, at its newest commit too, turns an AGB's LCD off as a CGB's, and
so does GiiBiiAdvance, TCAGBD's author's own emulator. docboy has no AGB.
Gambatte-Speedrun has no such case, and none of Gambatte's ROMs that turn
the LCD off has an AGB result. Its three AGB cases at the end of line 153
(M9) are another matter and stay out.

**The end of mode 1, read again.** `mode1_disablestat_end_*` sets `STAT`'s
mode 1 select N M-cycles into line 153 and reads `IF`. The SP requests the
interrupt one write later than the GBC, in single speed only, while `STAT`
reads the same. A write that landed later would request it less, not
more, so this is not the delay above: it fits the mode 1 source lasting
longer, as Gambatte-Speedrun has the mode bits. TCAGBD's tables say the
opposite (8.10.2, "'0' in AGB and AGS"). There is no GBA dump, so Q1 keeps
it out, and the two ROMs stay `EXPECT fail`, held to SameBoy's trace.

**The tests.** `test_cgb_line`, `agb_lcd_off_lands_late`: the first dot on
which a write cycle is too late to stop the VBlank request is 2 dots
earlier on the AGB than on the CGB-E in single speed, and the same dot in
double speed; the write that turns the LCD on starts the PPU on the same dot on
both, and one that leaves bit 7 as it is lands once. A clear that changes
bit 4 too lands as late, the M-cycle stays 4 T-cycles long, and `LCDC.0`
cleared in the same write blanks the 2 dots left. It was red before the
change, and kills the 12 mutants tried on the new code, the review's four
among them.

**What follows from it,** in single speed. Whatever the PPU does in those
2 T-cycles happens, and whatever reads the PPU as the LCD goes off reads
it 2 T-cycles later. Turning the LCD off outside mode 0 is an HBlank to an
armed transfer (`gb_hdma_lcd_off()`; SameBoy, `display.c:569-571`), so the
block follows the mode the late clear finds, at both edges of a line
(**measured**, review of PR #341; `test_hdma_hblank`, "an AGB's LCD turned
off late"):

| The clear's write | CGB-E, and SameBoy's AGB | gb-c's AGB |
|---|---|---|
| The last two dots of mode 3 | lands in mode 3: a block | lands in mode 0, before the HBlank's own block: none |
| The last two dots before mode 2 | lands in mode 0: none | lands in mode 2: a block |

No dump shows either case. Phase 15's synthetic `hdma-lcd-off` sweeps the
write over a line and parts from SameBoy's AGB on the second row first,
`HDMA5` reading `$01` where SameBoy's reads `$02`. A comparison stops at
its first divergence, so it is held to that entry, with nothing differing
before it (`tests/sameboy-compare/agb.cmake`), and the unit test holds
both rows. `hdma-lcd-off-ds` finds no divergence, and on the CGBs neither
does, as before. In the release preset it is the only test whose verdict
changed.

**The other bits of the write.** In both ROMs every write that turns the
LCD off goes from `$80` to `$00`, so the dumps do not say where the other
bits land when bit 7 is cleared. gb-c lands them where a CGB's do
(**inferred**: the smaller departure from SameBoy), and `test_cgb_line`
holds it.

**Differences from SameBoy, for the closing:** the late clear, on the AGB
in single speed alone. As with `TAC`, gb-c follows a GBA's dump where SameBoy does not
(Q1), and with it the two rows of the HBlank transfer above. A game that
turns the LCD off within half an M-cycle of an interrupt of the PPU, or of
an edge of mode 0 with a transfer armed, can part from SameBoy's AGB
because of it (step 10).

## The addendum of D7: the player and the reports (step 9)

**Status:** the label of A1 is the maintainer's decision, 2026-12-24; the
rest applies D7 and phase 15's rules for the player. Phase 15's addendum
of D16 (`phase-15.md`, P1 to P8) says how the player holds a colour
console; this says only what the AGB adds. SameBoy is read at `ea667ad`.

**A1. The label.** The roadmap called the entry "Game Boy Advance". A line of
the menu has 20 columns, of which "Model" leaves 11 for its value, and that
name takes 16: it would read "...Advance" until selected, then scroll, and
the message of a reset would be cut at "Model: Game Boy Adva". So the label
is "AGB-A", as the other models have the name of their chip, and the
settings value is the benches' `agb-a`. It comes last, after "CGB-E".

**A2. The boot ROM.** `cgb_agb_boot.bin`, by its SHA-256. The AGB-0's file is
not looked for: the player pairs one file with each model, and the 2 bytes
that differ change nothing a player sees. `gb-headless` and the benches take
either. (A7 offers the AGB-0 after all.)

**A3. "Automatic"** stays with the CGB-E (D7), and "For GB" offers neither a
CGB nor the AGB. (A8 takes "For GB" away.)

**A4. The colours.** `GB_convert_rgb15()` (`Core/display.c:355-475`) gives
the AGB what no other model has, and the seven modes of "Colour" keep their
names:

| | CGB | AGB | `display.c` |
|---|---|---|---|
| The curve | `:341` | darker: level 16 is 112, not 161 | `:346` |
| Green for each part of blue | 3 | 5 | `:387-393` |
| "Reduced", red, green, blue | 40-220, 36-224, 32-216 | 20-224, 18-220, 16-216 | `:410-419` |
| "Low" | 45-162, 41-167, 38-157 | 27-167, 24-165, 22-157 | `:430-439` |

The player holds a table for each LCD and picks it by the model that runs,
so a change of model needs nothing filled again. A borrowed border keeps the
SGB's curve around either.

**A5. The reports.** The 22 rows that wait for the model name it "AGB-A", as
the others name a chip, and drop "missing AGB". Two still do not pass:
wilbertpol's `boot_regs-A`, held out, and whichboot, which has no reference
let in ("Step 2 as built").

**A6. The maintainer's checklist,** with `cgb_agb_boot.bin` in the boot ROM
folder:

1. "Model" on "AGB-A": a colour game starts, and the message of a reset
   says "Model: AGB-A". Without the file, the message names it and the game
   starts.
2. "Automatic" still starts that game on the CGB-E.
3. A DMG game on the AGB-A, in the boot ROM's colours, and others with a
   direction held during the logo.
4. "Colour": the seven values change a scene at once. "Off" is the same on
   both; on the others the mid tones are darker than on the CGB-E, and a
   pure green or yellow can be a little brighter. On "Balanced" it looks as
   in SameBoy's player set to a Game Boy Advance.
5. "Border" on "Always", Link's Awakening DX: its SGB border around the
   game.
6. The sound of a game known by ear, on the AGB-A and on the CGB-E: no
   clicks or cuts, and no change of volume that surprises.
7. A slot saved and loaded, a rewind, fast forward and a screenshot. A slot
   of the CGB-E is refused on the AGB-A, with its message.
8. Two windows on two AGB-A: a linked game plays.

**A7. The AGB-0 and the DMG-A in the menu** (maintainer's decisions,
2026-12-26): "Model" lists the consoles there were, and which core runs each
is the player's business. The core gains no model (Q2 stands):

- "AGB-0", settings value `agb-0`, before "AGB-A": the AGB-A with
  `cgb_agb0_boot.bin`, by its SHA-256. With a cartridge whose logo is right
  the two run the same: `gb-headless` gives the same pictures and sound over
  500 frames of `cgb-acid2` and of `dmg-acid2` from either boot ROM.
- "DMG-A", settings value `dmg-a`, between "DMG-0" and "DMG-B": the
  DMG-B with the `dmg_boot.bin` it shares. This replaces step 7
  of phase 12, which left it out of the menu.

A save state holds the core's model, so a slot of one name loads under the
other. A change of name at a reset loads the ROM anew, as any change of
model does.

**A8. "Automatic" without "For GB"** (maintainer's decision, 2026-12-26; it
replaces D28 of phase 15 and P2 of its player's addendum). The second entry
was hard to understand, so the header alone picks the console, in this
order:

1. Bit 7 of `$0143`: the CGB-E, for a game with an SGB's functions too.
2. `$03` in `$0146` and `$33` in `$014B`: the SGB2, which runs at the Game
   Boy's own rate and has the link port. Without both a Super Game Boy
   ignores the game's packets (Pan Docs, "0146 - SGB flag"), so it would
   gain nothing there.
3. Any other game: the DMG-B.

It is the console a cartridge is put into, chosen by the player before the
core exists, and never the title or a hash. So no game goes to the AGB on
its own: the header has nothing for it, and Shantae and the two Zelda
Oracles, which find an AGB by the B register at the start, are CGB games
that run on the CGB-E. An `auto_gb` left in a settings file does nothing. A
slot saved on the DMG-B is refused on the SGB2, as between any two models;
the `.sav` is shared.

The header read is the first one in the file. An MMM01 multicart whose file
keeps its menu in the last 32 KiB (`src/core/cart/board.c`) starts from that
menu, so there the first game's header picks the console, not the menu's:
"Model" names another when that is wrong.

*Differences from SameBoy's player, of kind (a):* it asks for `$0146` alone,
and sends a game licensed by Nintendo to the CGB for the boot ROM's palettes
(`SDL/main.c:1109-1122`).

### Step 9 as built

What A1 to A5 say, with no line of the core touched.

**The colours.** `loop/colour.c` gives the AGB-A SameBoy's colour for all
32,768 in the seven modes (`sameboy_colour_correction@cgb-e`, which now
compares a CGB, an AGB, an SGB and a border), and `test_frontend_colour`
holds the digest of each table on every CI target. No mix of green and blue
comes nearer than 0.0004 of a level to a tie, so the rounding is as safe as
the CGB's. Each of 11 mutations of the new code (the curve, the green, two
of the ranges, the choice of the table, the model's rows and the audio's
mix) turns a unit test red.

**The model.** `gb-headless` prints `gb-romtest`'s hashes on the AGB-A,
straight and through the rewind, on five runs (`tests/roms/frontend.cmake`,
"Phase 16"), and `frontend-boot-rom@agb-a` pairs the real file. The change
from another model to the AGB in the loop, which step 5 left without a
test, has one (`test_loop.c`).

**The reports.** 20 of the 22 rows pass: Gambatte's 17, Mooneye's two and
SameSuite's one. The other two are those of A5.

**Differences from SameBoy.** None new.

**The two names of A7.** `loop/model.c` holds them as choices of the player,
as "Automatic" is one, and `gbf_model_core()` gives the model the loop is
told; the loop refuses a name (`test_loop.c`). `test_model.c` holds the
mapping and the pairs, and `frontend-boot-rom@agb-0` and `@dmg-a` the real
files.
`gbf_model_pick()` holds the header's rules of A8. Each of 12 mutations of
the three (the flags, the bounds, the mapping, the file and its SHA-256, the
loop's refusal) turns a test red.

**Budget.** The SDL3 player ends at 7,225 lines of an indicative 7,500
(7,206 before; A7 and A8 included).

**On the maintainer's machine:** every line of A6's checklist passed on
2026-12-26, the cable with the versus mode of Super Mario Bros. Deluxe on
two AGB-As. The menu of A7 and A8 was checked there the same day:
"AGB-0" and "DMG-A" under "Model", no "For GB", and "Automatic" by the
header.

### Step 10, its first part: Shantae

The gate's game (Q5), against SameBoy's AGB from power-on for 9,000 frames,
with a script that starts a new file and plays the first level
(`tests/sameboy-compare/scripts/agb-shantae.txt`, with its plan).

| What | Result |
|---|---|
| Picture, 9,000 frames | no difference |
| Sound, before this step | differs at change 1,007,766, frame 3,529: CH4, just after `NR43` goes from `$55` to `$33` |
| Sound, with the rule below | no difference in 3,283,392 changes |

Both are registered (`sameboy_frames_shantae`, `sameboy_audio_shantae`,
`tests/sameboy-compare/agb.cmake`), local and skipped in CI.

**The mechanism.** `NR43`'s bits 4 to 7 select the bit of CH4's counter
that clocks the LFSR, and a write whose bits do not all arrive at once
selects other bits on the way. A CGB-E passes one selection, the old one
with the new bit 7. On an AGB, when the new bit 7 is clear, bit 5 of `NR43`
arrives first, then bit 4, then the rest: two selections. A selected bit
that rises at any of the three moves clocks the LFSR, once however often it
rises. From `$55` to `$33` the select goes 5, 7, 7, 3, so bit 7 of the
counter can clock the LFSR; on a CGB it cannot.

**The source is SameBoy alone** (`Core/apu.c:1495-1527`), whose author
calls it "a *very* rough approximation": an AGB sometimes passes three
selections. No hardware reference decides. Written as edges it is SameBoy's
rule for these writes, and needs none of the CGB-E's tables (H3), which
SameBoy applies only when the new bit 7 is set; so it is no hack. With the
bit set SameBoy's path is another one, and stays out with the tables. `TAC`'s
select on an AGB passes through another value too, on a GBA's dumps (M8).

**Against SameBoy's AGB:** random ROMs that write `NR43` with bit 7 clear,
50 seeds a speed, diverged on 49 in each and now on none. The synthetic
`apu-noise` ROMs, which write both kinds, part later than they did (after
5,977, 4,295 and 6,375 changes, from 4,477, 3,661 and 4,705), just after a
write with bit 7 set, and are registered held to that difference. Without
`GB_HACKS`, `-ds` and `-rt` part at 3,043 and 3,041, before any such write:
CH4 started on H7's alignment.

**A verdict changes, of a ROM not registered as a pass:** SameSuite's
`channel_4_freq_change`, verified on no AGB, passed on gb-c's and now fails
as on SameBoy's, with no divergence to where it ends
(`sameboy_compare_same-suite-ch4-freq-change`; it parted at entry 14,719).

**The unit test**, `nr43_passes` in `test_agb_apu.c`, red before the
change, has the CGB-E beside each case. Nine mutations of the rule (the
order of the bits, each edge, a second step, the limit at bit 7, the model)
turn it red.

**Budget.** The APU ends at 2,317 lines of 2,500 (2,298 before).

**The two differences put off to the closing do not show in Shantae.**
Counted inside SameBoy on the script's run, and on eight more of 12,000
frames with random buttons: CH3 is never stopped by its length while it
plays, and no volume leaves its 4 bits. The counter was checked first on
the synthetic ROMs that do show them (51 stops in `apu-wave`; 6 and 19
mixes in `apu-pulse-ds` and `-rt`).

### Step 10: the held-out run

Run on 2026-12-26, once, after the dossier's review, with
`GB_RUN_HELD_OUT=ON` in release with hacks, on 58474cf: in the cloud, and
on the maintainer's machine for the game. Both gave the same verdicts.

| Held-out | Result |
|---|---|
| `gbc-hw-tests`, the SP's dumps: `interrupts/`, `lcd/mode2/`, `lcd/mode3/`, `ly_equals_lyc/` (60 ROMs) | 46 pass, 14 fail |
| wilbertpol's `boot_regs-A` | pass |
| Blargg `halt_bug`, the state round trip | pass |
| Oracle of Seasons (Europe), 9,000 frames with a script, picture and sound | no difference from SameBoy's AGB |

On the maintainer's machine the 14 ran a second time by mistake, in a run
of the whole suite that was stopped, with the same result.

**The 14 failures were bytes never written.** The first that differs in
each is `$FF`. The dossier expected that some would need a press or more
("Step 3 as built"), and the maintainer allowed running those 14 again with
more time or a press, without touching the core (2026-12-26). They become
gate tests:

- **13 had not ended by frame 400.** The six of `lcd/mode2/` in DMG mode
  end by frame 523, its six in CGB mode by 1,037 and
  `mode3_stat_timing_spr_en_gbc_mode_8x16` by 1,295 (each within 4
  frames), and then every byte matches.
- **`joy_interrupt_manual_delay` waits for a button,** and with it one byte
  of 5 differs. With a button held, the ROM's write to `P1` raises the
  joypad interrupt, and the ROM keeps the `A` it is taken with: `$30` on
  all four consoles dumped (GB, GBP, GBC and SP), `$00` on gb-c. So the
  consoles take it one or two instructions later (**inferred** from the
  ROM's loop). It was `EXPECT fail` until 2026-12-27 (below).

**The joypad interrupt after a write to `P1`: open at the closing, settled
on 2026-12-27.** That failure was not the AGB's. gb-c gave `$00` on the
DMG-B, the MGB and the CGBs too, against each family's dump, as SameBoy
does. The dumps do not record the chip's revision. The mechanism is the
filter on the lines that SameBoy leaves as a TODO (`Core/joypad.c:135`),
read from the DMG-CPU B's netlist, and the ROM passes with it
(`phase-6.md`, D16). This section said that docboy's four
`joypad_interrupt_timing_manual` ROMs stood against a delay; they write
`IF`, not `P1`, so they say nothing of it.

## The differences from SameBoy, gathered for the closing

Every difference from SameBoy's AGB that this dossier notes, and those of
phase 15 that the AGB inherits with the CGB-E's code, gathered on
2026-12-25 and decided by the maintainer on 2026-12-26: 1 to 6 one at a
time, 7 to 21 together, since each had been decided on its own for the
CGBs. All stay as they are, documented. The kinds are those of
`docs/AGENT_WORKFLOW.md`: (a) internal to how SameBoy works, nothing a
program can observe; (b) away from SameBoy and from the hardware, or with
no hardware reference to say. Where a hardware reference is on gb-c's side
neither fits, and the table says "hardware".

**Put off to the closing (maintainer, 2026-12-24).**

| # | Difference | Kind | Where |
|---|---|---|---|
| 1 | CH3 stopped by its length: SameBoy loads the sample buffer with a byte of wave RAM in two cases (`Core/apu.c:766-775`, "TODO: wtf?"), gb-c leaves it as it was | (b): no hardware reference | "Step 4 as built" |
| 2 | An envelope step past 0 or 15 takes the volume to 255 or 16: SameBoy's mix uses that number, gb-c's its low 4 bits | (a), SameBoy's counter being wider than the hardware's, though it reaches SameBoy's sound output; no register shows it | "Step 5 as built" |

Decided on 2026-12-26, with neither showing in Shantae ("Step 10, its first
part"): **1 is not copied**, since it changes one sample of a later trigger
and SameBoy gives no reason for it; **2 is not copied**, the volume staying
the 4 bits the hardware has.

**The AGB's own, decided while the phase was built.**

| # | Difference | Kind | Decided |
|---|---|---|---|
| 3 | `NR43` written on an AGB with bit 7 of the new value set. Two things are left out: the path, SameBoy's two selections on the way (bit 5, then 4; or bits 5 and 4, then 6, when the old bit 7 is set too, `Core/apu.c:1504-1512`), where gb-c passes the CGB's one; and the CGB-E's tables of what a pulse does to the LFSR (H3) | (b), both | 2026-12-24 (Q4), narrowed on 2026-12-26 |
| 4 | A `TAC` write can tick `TIMA` through the old clock select, or through select 0 from 1 to 2 | hardware: a GBA's dumps | 2026-12-24 (Q1, step 7) |
| 5 | In single speed the clear of `LCDC.7` lands 2 T-cycles into its M-cycle | hardware: a GBA's and an SP's dumps | 2026-12-24 (Q1, step 8) |
| 6 | From 5, an armed HBlank transfer when the LCD goes off at either edge of mode 0 | (b): follows from 5, and no dump shows it | with 5 ("Step 8 as built") |

Confirmed on 2026-12-26: **3 stays out**, the path and the tables, since no
registered test asks for them; **4 and 5 stay** as the dumps have them, each
resting on few units; **6 stays**, the same mechanism as 5, though no dump
shows the case.

**Inherited from the CGB-E.** Each was decided in phase 15
(`phase-15.md`, "The differences from SameBoy, one at a time", whose
numbers are in brackets) for the CGBs, before the AGB existed. SameBoy
does not ask the model in any of them but the first, so the AGB takes them
as they are; what the AGB adds is the last column.

| # | Difference | Kind | On the AGB |
|---|---|---|---|
| 7 | A byte of a VRAM DMA that meets the PPU's read of VRAM is lost | hardware, on a CGB | the same as SameBoy in single speed; in double speed SameBoy's AGB writes it to a mixed address, as its CGB-E does (`Core/memory.c:1956`; read, not measured), which M5 did not say |
| 8 | An OAM DMA copies no extra byte in the `STOP` of a speed switch | hardware | **a GBA's dump agrees**: `dma_copy_during_halt_speed` |
| 9 | `TIMA` written in the M-cycle after an overflow cancels the interrupt too (10) | hardware | **an SP's dumps agree**: `tima_set`, `tima_set_when_inc`, `timer_irq_delay_disable_irq` |
| 10 | `LY` read as it changes is the AND of both lines (13) | hardware | **a GBA's dump agrees**: `ly_timings_lyc_0_gbc_mode`; and AGE's `lcd-align-ly-cgbE` |
| 11 | The byte `LCDC.4`'s change shows follows one rule at both speeds | hardware, on a CGB | AGE's `m3-bg-lcdc` ROMs in single speed, whose references are a CGB's |
| 12 | The object size changed in the scan, and `LYC` written on line 153 (10) | hardware, on a CGB-C | no reference |
| 13 | With no boot ROM: HRAM holds its power-on values (2), and the time of the search of titles is not counted | (b) | none with the boot ROM |
| 14 | The PPU's read of OAM with an OAM DMA and a VRAM DMA both running (4) | (b) | no reference |
| 15 | The address bus in the third M-cycle of an interrupt's dispatch: `SP`, not `PC` (5) | hardware: GBCTR describes it | no reference |
| 16 | The sweep's reload during a `DIV` write in single speed (6) | (b): SameBoy calls its own a hack | no reference |
| 17 | The states SameBoy moves its own machine through when `LYC` is written, past H4's (11) | (b) | no reference |
| 18 | A `STOP` with a button held and an HBlank transfer armed: the mode is read one M-cycle later (14) | (b) | no reference |
| 19 | A general transfer started in a mode 3 SameBoy drew as a batch (3) | (a) | none |
| 20 | An M-cycle with no access during an OAM DMA: the PPU and the DMA run in it, not after it (7) | (a) | none |
| 21 | The sweep's stop of CH1 is stamped 2 clocks later by SameBoy after a round trip through double speed (8) | (a) | measured, the same: `apu-sweep-rt` |

On 2026-12-26 the maintainer extended phase 15's decisions on these fifteen
to the AGB: it runs the same code, a GBA's or an SP's dumps are on gb-c's
side in 8, 9 and 10, and nothing measured on an AGB contradicts the rest.

**How 8 to 11 were traced.** "Step 3 as built" named the ROMs that gb-c
passes and SameBoy's AGB fails, not the cause of each. Each was run now
against SameBoy's AGB with `sameboy-compare` to its first divergence:

| ROM | First divergence | Cause |
|---|---|---|
| `dma_copy_during_halt_speed` | the first read of OAM after the switch gives byte 6 on SameBoy, 5 on gb-c | 8 |
| `tima_set`, `tima_set_when_inc` | `IF` read after a `TIMA` write: `$E4` on SameBoy, `$E0` on gb-c | 9 |
| `timer_irq_delay_disable_irq` | SameBoy dispatches the timer's interrupt, gb-c does not | 9 |
| `ly_timings_lyc_0_gbc_mode`, AGE `lcd-align-ly-cgbE` | none, once the bench gives SameBoy's reads of `LY` gb-c's rule (`sameboy_side.c`, `on_read()`) | 10 |
| AGE `m3-bg-lcdc` and `-nocgb` | 16 pixels of a line, at column 56 | 11 |

So none of the eight ROMs of "Step 3 as built" shows a difference of the
AGB's own.

**Internal, (a),** noted where each step says and not put one by one:
SameBoy's output starts at 0 until the first write of `NR50` or `NR51`,
keeps its volume while `NR52` is off, comes up to 3 samples late and
delays CH1's sweep stop; a sample past 16 bits wraps around ("Step 5 as
built"); and it counts the odd frame by time, for blending alone (M7).

**Out of the core by earlier decisions:** the bounce of the buttons
(phase 6) and the interference noise (phase 8, decision 10).

## Closing review

Read on 2026-12-26 against `main` at 1b1007e.

**The mechanisms.** Each of M1 to M9 is in the code as a mechanism, with
no case for a ROM, a test or a pattern of code. M10 is left out.

| Mechanism | Where it lives | What holds it |
|---|---|---|
| The predicates | `src/core/model.c`, `model_family.h` | `test_model`; one test a site ("Step 1 as built", "Step 3 as built", the PPU's six) |
| M1 the boot ROM and the handoff | `gb.c`; `power_on.h` | Mooneye `boot_regs-A`, `boot_div-A`, `boot_hwio-C`; `sameboy_compare_agb-*_boot_rom_*`, `sameboy_post_boot_agb_*`, `sameboy_compare_dispatch-vector*`, `sameboy_power_on_ram` |
| M2 the digital mix | `src/audio/audio.c`; the bias from `apu.c` | `test_audio`, `test_agb_apu` (`mixer_*`), `sameboy_audio_apu-mix*` |
| M3 wave RAM locked, `NR30` off, `NRx4`, the envelope | `apu.c` | `test_agb_apu`, one case each; SameSuite `channel_1_freq_change_timing-A`; `sameboy_compare_*` on the ROMs that read wave RAM |
| M3 `NR43` with bit 7 clear | `apu.c`, `nr43_glitch()` | `test_agb_apu`, `nr43_passes`; `sameboy_audio_apu-noise*`; Shantae |
| M4 `RP`, `$FEA0`–`$FEFF` | `cgb.c` | `test_cgb`; `gbc-hw-tests` `misc_rw_registers_gbc_mode`, `oam_echo_ram_*` |
| M5 the OAM DMA's collision | `dma.c` | `test_cgb_dma`, `write_collision_by_model`; `sameboy_compare_dma-*` |
| M6 the PPU with the CGB-E's side | `ppu.c` | Gambatte's 17 pictures; AGE; `test_cgb_mode3`, `test_dma`, `test_cgb_dma` |
| M7 the repeated frame | `ppu.c`, `gb_ppu_repeat_clocks()` | `test_cgb_line`; `sameboy_frames_lcd-repeat-cgb` |
| M8 `TAC` | `timer.c`, `agb_tac_transient()` | `test_timer`'s three AGB cases; `gbc-hw-tests` `tac_set_*` on the GBA's dumps |
| M9 the late clear of `LCDC.7` | `write_land.c` | `test_cgb_line`, `test_hdma_hblank`; `gbc-hw-tests` `vbl_mode1_lcdoff_*` |

No hack is added: `docs/HACKS.md` names the AGB where H4 to H7 reach it.

**The questions.** Q1 to Q5 are decided, Q4 narrowed for Shantae. Three
matters are deferred, and no registered verdict hangs on a choice of gb-c's
in them: the serial port (M10) and the end of mode 1 (M9), which have an
SP's dump alone, so Q1 leaves them out; and whether the clear of `LCDC.7`
lands late in double speed too, which needs a dump nobody has ("Step 8 as
built").

**What the review found missing.**

- No state round trip was registered on the AGB, which the gate asks for,
  nor the held-out Zelda Oracle. PR #352 registers both: the CGB-E's list
  of round trips and Blargg's `halt_bug`, held out; and Oracle of Seasons,
  its script, its count of frames and SameBoy's sound taken from SameBoy
  alone.
- The gate asks for whichboot from the post-boot state too, and only its
  runs from the boot ROM are registered, as on every model
  (`tests/roms/nitro2k01.cmake`): it prints the logo the boot ROM leaves in
  VRAM. Run once with no boot ROM, it prints the same registers, `LY` and
  `DIV` (`AF` 1100, `BC` 0100, `LY` 90, `DIV` 1E.29), and its matches of
  the registers and of the timing both name the GBA, as with the boot ROM.
  Only the logo and its verdicts change. The handoff stays held by the
  tests of M1.

**The gate, criterion by criterion** (`docs/ROADMAP.md`).

| Criterion | Evidence |
|---|---|
| The predicates' refactor | "Step 1 as built" |
| `boot_regs-A`, `boot_div-A`, `boot_hwio-C`, whichboot; the traces | "Step 2 as built"; the three from both boot ROMs and from the post-boot state; whichboot as said above; `sameboy_compare_agb-*_boot_rom_*` and `sameboy_compare_cpu_instrs@agb-a` |
| Mooneye, AGE and SameSuite | their lists on `agb-a`, all pass; the rest read in "Step 3 as built" and "Step 10, its first part" |
| Gambatte's 17 pictures | all pass, 13 against corrected copies ("Step 3 as built") |
| `channel_1_freq_change_timing-A` and M3's unit tests | pass; `test_agb_apu` |
| The sound of `cgb_sound`'s singles | `sameboy_audio_blargg_cgb_sound_01` to `_12@agb-a`, no difference |
| `gbc-hw-tests` with GBA dumps | 28 of 31 match to the byte, the `TAC` ones among them; the three others are the cartridge's ("Step 6 as built") |
| Shantae | 9,000 frames, picture and sound, no difference ("Step 10, its first part") |
| The state round trip | PR #352, its full CI green on every target; no earlier digest changed |
| Every earlier test keeps its verdict | the whole suite in release with SameBoy on the maintainer's machine, at 58474cf: 15,109 pass, none fails and none is skipped |
| The player | "Step 9 as built"; both checklists passed on the maintainer's machine on 2026-12-26 |
| Dossier review | this section; the differences decided on 2026-12-26 |
| Held-out | "Step 10: the held-out run" |
| Budgets | below |

The maintainer confirmed the closing on 2026-12-26: phase 16 is closed and
phase 17 is the active one. The held-out tests run as gate tests from then
on.

**Speed** (D8), read once more on the maintainer's machine at 1b1007e with
phase 15's command (`phase-15.md`, "Step 20 as built") on the CGB-E, the
lowest of three runs: 15.1 times real time for one core, a frame a call,
and 5.6 for each of two linked (14.8 and 5.5 when phase 15 closed). The
machine was on battery and another program took a core in part of two runs,
so the figures say that nothing got slower, no more. `gb-link-bench` takes
no AGB.

**Budgets at closing.** With their headers: `model.c` 81 of 120 lines,
`cgb.c` 375 of 400, `write_land.c` 295 of 400, `state_cgb.c` 300 of 300,
`state.c` 596 of 600, the CPU 1,229 of 2,000, the PPU 2,906 of 4,000, the
APU 2,317 of 2,500, the timer 326 of 500, the DMA 581 of 600, the bus 844
of 1,000, the audio module 457 of 600 and the SDL3 player 7,225 of an
indicative 7,500.

## The gate, as proposed

`docs/ROADMAP.md`, phase 16, holds the gate that counts, and "Closing
review" its evidence; the boxes below are left as they were written.

- [ ] The predicates' refactor leaves every registered test, comparison
      and state digest unchanged (step 1).
- [ ] Mooneye `boot_regs-A`, `boot_div-A` and `boot_hwio-C`, and
      whichboot, with the boot ROM and from the post-boot state; no trace
      divergence from SameBoy's AGB on the boot ROM, with a CGB and a DMG
      cartridge, and on Blargg `cpu_instrs`.
- [ ] Every Mooneye, AGE and SameSuite ROM verified on an AGB, or that
      SameBoy's AGB passes, passes; the rest are analysed.
- [ ] Gambatte's 17 `_gba.png` pictures.
- [ ] SameSuite `channel_1_freq_change_timing-A`, and a unit test that
      turns red for each APU difference of M3.
- [ ] `sameboy-compare audio` finds no difference from SameBoy's AGB on
      the `cgb_sound` singles.
- [ ] `gbc-hw-tests` with GBA dumps: each ROM passes or is analysed, and
      what gb-c does differently from SameBoy is listed with its kind.
- [ ] `tac_set_enabled` and `tac_set_everything` match the GBA's dumps to
      the byte (Q1).
- [ ] Shantae: no differing frame and no audio difference from SameBoy's
      AGB; local, `skipped` in CI (Q5).
- [ ] The state's round trip on the AGB, the same SHA-256 on every CI
      target; no earlier model's digest changes.
- [ ] Every test registered before this phase keeps its verdict.
- [ ] The player's AGB, checked on the maintainer's machine.
- [ ] The held-out run; the dossier's review with every difference from
      SameBoy decided one at a time; the budgets.

**Held-out list, as proposed.** Run at the closing ("Step 10: the held-out
run"):

- `gbc-hw-tests`, the SP dumps of `interrupts/`, `lcd/mode2/`,
  `lcd/mode3/` and `lcd/lcd_frame_timings/ly_equals_lyc/`. SameBoy's AGB
  has been run on them for this dossier and its totals are below; gb-c has
  not, and their failures have not been read.
- wilbertpol's `boot_regs-A`.
- The state's round trip on a ROM outside the gate.
- One of the two Zelda Oracle games, against SameBoy's AGB (Q5).

## The questions, as decided

All five on 2026-12-24, by the maintainer, each the recommended answer.

**Q1. Where the AGB's hardware dumps contradict SameBoy, gb-c follows the
hardware, under three conditions:** the dump is from the GBA, or the GBA
and the SP agree; there is a mechanism; and a registered test turns red
without it. SameBoy stays the default everywhere else. Phase 15 followed
the hardware in the same position (`LY` as it changes). The weak side is
known: it is one unit of each console, from 2015, and the GBA's chip
revision is not written anywhere. Today `TAC` (M8) qualifies. Turning the
LCD off (M9) has the dumps and still needs its mechanism confirmed. The
end of mode 1 has only the SP's dump, and so has the serial port (M10):
they stay out unless new evidence comes, noted as differences.

**Q2. One model, the AGB-A.** The AGB-0 is the AGB-A paired with its boot
ROM by SHA-256. The Game Boy Player does not enter: what changes in it is
the bounce of the buttons, which gb-c does not emulate.

**Q3. A strict row of 120 lines for `src/core/model.c`,** with its header,
and no other row moves. The predicates and their comments take about 30
lines of `cgb.c` and its header today, which that unit gets back. Step 1
adds the row to `tools/checks/line_budgets.toml`.

**Q4. The AGB's `NR43` glitch stays out.** The AGB takes the CGB-D and E's
mechanism without the tables of H3, a noted difference from SameBoy, until
a registered test needs more. Following SameBoy would put borrowed tables
behind `GB_HACKS` for something its author calls a rough approximation.
**Narrowed on 2026-12-26:** Shantae's sound needs the part with no table,
bit 7 of the new value clear, and it enters ("Step 10, its first part").
The rest stays out.

**Q5. The local games.** Shantae is in the gate, on picture and audio
against SameBoy's AGB: Pan Docs names it as a game that changes on a GBA.
One of the two Zelda Oracle games is held out: both open a shop, the
Advance Shop, on a GBA alone (Zelda Dungeon's wiki,
`zeldadungeon.net/wiki/Advance_Shop`; checked on 2026-12-26). The
maintainer provides both, and neither leaves the maintainer's machine.

## Evidence

### SameBoy on the console dumps

**Measured**: `gbc-hw-tests`, 154 directories, each ROM run on SameBoy
with the official boot ROMs until its battery RAM settled, and compared
with the dumps. A ROM counts when it matches to the byte.

| SameBoy's model | Dumps from | Match |
|---|---|---|
| AGB-A | GBA (31 dumps) | 20 |
| AGB-A | GBA SP | 115 of 154 |
| CGB-D | GBC | 124 of 154 |
| CGB-E | GBC | 120 of 154 |
| CGB-C | GBC | 92 of 154 |

- TCAGBD says both of its author's GBCs are CGB-D, and SameBoy's CGB-D is
  indeed its best match. That supports both sides.
- Of the 40 ROMs on which SameBoy's AGB misses a GBA or SP dump, 29 are
  also missed by its CGB-E against the GBC, mostly by the same number of
  bytes. They are not AGB matters: ROMs that wait for a button, transfers
  from VRAM, and reads as `LY` changes, where gb-c follows the hardware
  since phase 15 and SameBoy does not (inferred; gb-c has not been run).
- The other 11 are M8's five small ROMs, M9's four, `sio_irq_delay` and
  `speed_change_cancel`, whose dump with the button pressed cannot be
  matched with no input.
- SameBoy's AGB misses 11 of the 31 GBA dumps: M8's three, M9's two, the
  five of the DMA and `ly_timings_lyc_0_gbc_mode`.

**Where the consoles differ.** The GBA's or SP's dump differs from the
GBC's in 25 directories: the boot state (4), `$FEA0` (4), `RP` (1), `TAC`
(8), LCD edges (4), and `hdma_halt`, `hdma_valid_sources`,
`sc_change_freq_gbc` and `sio_irq_delay`.

### SameBoy's AGB on the suites

**Measured**, the same ROMs on SameBoy's AGB-A, CGB-E and CGB-C, judged by
Mooneye's register signature. A ROM without that signature counts as "not
judged or failed".

| Suite | ROMs | AGB-A | CGB-E | CGB-C |
|---|---|---|---|---|
| Mooneye | 115 | 85 | 85 | 85 |
| SameSuite | 78 | 65 | 69 | 36 |
| AGE | 47 | 25 | 25 | 25 |

- **AGB against CGB-E, Mooneye:** the AGB passes `boot_regs-A` and
  `boot_div-A` and fails `boot_regs-cgb` and `boot_div-cgbABCDE`, as it
  should.
- **SameSuite:** it passes `channel_1_freq_change_timing-A`. It fails five
  that the CGB-E passes: `channel_1_freq_change_timing-cgbDE`,
  `channel_3_restart_during_delay`, `channel_3_wave_ram_locked_write`,
  `channel_3_wave_ram_sync` (the last three read wave RAM while it plays,
  which an AGB answers with `$FF`; the second one by its own comment, the
  others inferred) and `channel_4_freq_change` (`NR43`).
- **AGE:** no ROM names the AGB; it follows the `cgbE` ones.
- wilbertpol's suite was not judged: its ROMs end another way.
- Mealybug's `hdma_during_halt-C` passes on both; `hdma_timing-C` fails on
  both, as phase 15 recorded.

### Tests that name an AGB unit

**Read.** Mooneye's README lists its units: CPU AGB, AGB A, AGB A E (the
Game Boy Player), AGB B and AGB B E. 51 of its tests are marked as passing
on every model with the AGB and AGS among them, three (`-C`) on the CGB, AGB
and AGS, and two (`-A`) on the AGB and AGS alone. gbmicrotest has values
its author read on an AGS, but the ROMs shipped are built for the DMG, so
they are not proposed. MagenTests, TurtleTests, rtc3test and the acid
tests name no AGB. The report rows waiting for the model are 22:
Gambatte's 17, Mooneye's `boot_regs-A` and `boot_div-A`, wilbertpol's
`boot_regs-A`, SameSuite's `channel_1_freq_change_timing-A` and whichboot.

### A note for phase 15's deferred question

Phase 15 left open whether every CGB-CPU-04 board carries a CGB-C, for
Gambatte's `cgb04c`. Mooneye's README lists one that does not: unit
C19220030, a CGB-CPU-04 with a CPU CGB D. So the board alone does not name
the chip. It moves no verdict, since phase 15 compared each family with
SameBoy's CGB-C; it is only noted here.

### How the measurements were taken

A throwaway program linked with SameBoy's core at the pinned commit, in
turbo mode, with no input and the official boot ROMs. It is not in the
repository. M8's rule was tried in a private copy of `Core/timing.c`,
`GB_emulate_timer_glitch()`. No gb-c test was run for this dossier and no
gb-c code was changed.

## Decision log

- 2026-12-24: the maintainer approves opening this dossier.
- 2026-12-24: Q1 to Q5 decided, each with its recommended answer.
- 2026-12-24: step 1 built, with the maintainer's approval; the row of
  Q3 is in `tools/checks/line_budgets.toml`.
- 2026-12-24: step 2 built, with the maintainer's approval, which adds a
  run of the tests that need the commercial ROMs on the maintainer's
  machine.
- 2026-12-24: step 3 opened, with the maintainer's approval. OAM DMA and
  HDMA from `$E000` up are to read the cartridge's RAM as the dumps of the
  three consoles show, where SameBoy copies `$FF`, in step 6 and on the
  CGBs as well as the AGB (M5; maintainer's decision). The three ROMs that
  need it wait for that step.
- 2026-12-24: 13 of Gambatte's 17 `_gba.png` pictures are judged by
  committed copies with black and white swapped, each the exact inverse of
  the published file ("Step 3 as built"; maintainer's decision).
- 2026-12-24: step 3 built ("Step 3 as built").
- 2026-12-24: step 4 built, with the maintainer's approval ("Step 4 as
  built"). CH3's length stop stays out, as M3 and D5 have it.
- 2026-12-24: step 5 built, with the maintainer's approval ("Step 5 as
  built"). The bias is reported in the high nibble of a channel's value.
- 2026-12-24: step 6 built, with the maintainer's approval ("Step 6 as
  built"). The plan for `$E000` up is dropped: whether the cartridge's RAM
  answers there is the cartridge's, and gb-c stays with SameBoy
  (maintainer's decision, after the review of the step, which replaces the
  one of step 3 above).
- 2026-12-24: step 7 built, with the maintainer's approval ("Step 7 as
  built"). The pass through select 0 is a low pulse only, and a tick in
  cycle B is lost. The
  maintainer accepts that pulse, seen only from select 1 to 2, as a
  mechanism under Q1 although why it is only there is not known: the
  GBA's dumps show it and leave no other choice.
- 2026-12-24: step 8 built, with the maintainer's approval ("Step 8 as
  built"). In single speed an AGB's clear of `LCDC.7` lands 2 T-cycles
  into its M-cycle, the least the GBA's dumps allow. The end of mode 1
  stays out. The maintainer accepts that landing point as a mechanism
  under Q1, knowing that the figure rests on gb-c's alignment of the
  VBlank request inside the M-cycle, which is SameBoy's.
- 2026-12-24: in double speed the clear lands as SameBoy's does: the
  dumps fit any delay up to 2 T-cycles there, none included, so nothing
  decides (maintainer's decision, after the review of PR #341).
- 2026-12-24: step 9 built, with the maintainer's approval ("Step 9 as
  built"). The menu calls the model "AGB-A", not "Game Boy Advance", which
  does not fit its line (maintainer's decision; the addendum of D7, A1).
- 2026-12-26: the menu gains "AGB-0" and "DMG-A", names of the player's for
  the AGB-A and the DMG-B (maintainer's decisions; A7). "Automatic" picks
  the CGB-E, the SGB2 or the DMG-B by the header, and "For GB" goes
  (maintainer's decision; A8).
- 2026-12-26: Q4 narrowed (maintainer's decision). An `NR43` write with
  the new bit 7 clear passes SameBoy's two selections on an AGB, since
  Shantae's sound, which the gate asks for, needs it. With the bit set, the
  AGB keeps the CGB's mechanism.
- 2026-12-26: the differences from SameBoy decided (maintainer), 1 to 6 one
  at a time and 7 to 21 together, as phase 15 decided them for the CGBs.
  All stay as they are, documented; none changes the code.
- 2026-12-26: the dossier reviewed and the held-out tests run, with the
  maintainer's approval ("Closing review", "Step 10: the held-out run").
  The 14 that failed ran again with more time or a press, by the
  maintainer's decision, and become gate tests: 13 pass and
  `joy_interrupt_manual_delay` is `EXPECT fail`, as SameBoy (it passes
  since 2026-12-27: `phase-6.md`, D16).
- 2026-12-26: phase 16 is closed: every criterion of its gate is met
  (maintainer; "Closing review").

# Phase 8 pre-research notes — DMG APU

**This is not the phase 8 dossier.** These are notes gathered on 2026-12-06,
while refining phase 8 in `docs/ROADMAP.md`, during phase 7. Nothing here
has been reviewed as a decision except the list below. When phase 8 starts,
its research dossier `docs/research/phase-8.md` confirms each point against
its source, absorbs what holds, and this file is deleted (git history keeps
it).

Sources read: Pan Docs `ceaa9d2` (`Audio.md`, `Audio_Registers.md`,
`Audio_details.md`); GBCTR `8a7a012` (no APU chapter: only the clock tree in
`chapter/console/clocks.typ` and the memory map); SameBoy `ea667ad7`
(`Core/apu.c`, `Core/apu.h`, `Core/timing.c` `GB_set_internal_div_counter()`
and `timers_run()`); docboy `63fba7b` (`src/docboy/docboy/audio/apu.cpp`,
`tests/config/dmg.json`); c-sp game-boy-test-roms v7.0 (`blargg/dmg_sound`,
`same-suite/apu`, `gambatte/sound`, `gbmicrotest`, Mooneye `hwio`);
Gambatte's test runner (`gambatte-core` `d819bad196`, `test/testrunner.cpp`);
gb-cycle `fca4fb1f` (`docs/roadmap/07-audio.md`, `docs/hardware/APU.md`,
`docs/TODO.md`, PRs #53, #78, #81; lessons only).

Measurements were taken with a scratch probe outside the repository: SameBoy
`ea667ad7` as `GB_MODEL_DMG_B`, from power-on through the official DMG boot
ROM, with counters added to `apu.c` and switches that turn single mechanisms
off. Commercial ROMs were run on the maintainer's machine only.

## Decisions taken while refining the roadmap

Maintainer's decisions, 2026-12-03 to 2026-12-06; the dossier records them
in its decision log:

1. The per-channel mute switch and its UI are phase 9; phase 8 only keeps
   each channel's output a separate value up to the mix, the point where
   SameBoy masks a muted channel (`GB_set_channel_muted()`,
   `update_sample()`; `docs/research/debug-layers.md`; 2026-12-06).
2. Blargg `oam_bug/7-timing_effect`'s `sameboy-compare` run returns to
   10,000,000 instructions here (`docs/research/phase-6.md`, D8).
3. Mooneye `bits/unused_hwio-GS` and `boot_hwio-dmgABCmgb` are phase 8
   tests (`docs/research/phase-4.md`, D7).
4. Blargg `dmg_sound`: the twelve singles and the combined ROM, whose
   reference image is SameBoy's because on hardware it repeats forever
   (c-sp v7.0 howto).
5. Output contract: the core hands over each channel's exact level (0–15)
   and the integer mix through `NR51` and `NR50`, with the clock of each
   change; the high-pass filter, the DAC fade and the resampling to the
   host rate live in a separate output module, portable and in integer
   arithmetic, outside the emulated state (2026-12-07).
6. Comparison: the gate is the exact stream of each channel's level
   changes (clock, channel, value) and of `NR50`, `NR51` and the DAC
   enables, identical to SameBoy's and stopping at the first difference;
   the final PCM is written for listening and measured, with no threshold
   (2026-12-07).
7. Gate and held-out: the gate takes Blargg `dmg_sound` (singles and
   combined), docboy's APU ROMs with its two `boot_regs_audio` ROMs, Gambatte's
   89 DMG `outaudio` ROMs, SameSuite `div_write_trigger` and `_10`, Mooneye's
   two `hwio` ROMs and `7-timing_effect` at 10,000,000 instructions; the
   held-out is Gambatte's 50 DMG ROMs judged on screen (`_out<hex>`)
   (2026-12-07).
8. Commercial ROMs, compared with SameBoy at the channel level from
   power-on with no input, local and `skipped` in CI: Zelda: Link's
   Awakening (its intro), Donkey Kong (its `NR51` read at frame 355),
   Super Mario Land and Metroid II (their title music); each ROM's frame
   count is fixed in the dossier after measuring (2026-12-07).
9. DMG `NR43` and `NRx2` glitches: SameBoy's fixed, deterministic variant
   enters, as in phase 5 (D7, D11): it depends only on hardware state,
   cites its SameBoy line and has a test that turns red without it
   (2026-12-07).
10. Output module: besides resampling, Pan Docs' high-pass filter (charge
    factor `0.999958` per DMG clock) and the DAC fade when a DAC turns off,
    as SameBoy models it; SameBoy's "interference" (LCD, `HALT`, `rand()`,
    tuned by ear) stays out (2026-12-07).

## Where gb-c stands

- No APU. `$FF10`–`$FF3F` read `$FF` from the precharged bus and writes are
  dropped (`src/core/bus.c`, `read_io()`; `docs/research/phase-3.md`, D5).
- The system counter is SameBoy's: one 16-bit counter stepped by 4 each
  M-cycle, every change through `gb_timer_set_counter()`, which reports
  falling edges (`src/core/core.h`, "System counter and timer"). The APU's
  frame sequencer hangs off the same edges: a falling edge of bit 12 (`DIV`
  bit 4) and, for the envelope's secondary event, a rising edge
  (`GB_set_internal_div_counter()`, `timing.c:271-295`).
- Power-on RAM: gb-c draws WRAM, HRAM and OAM as SameBoy's `reset_ram()`
  does for DMG-B; wave RAM is drawn next and is left to this phase
  (`src/core/gb.c`, `power_on_ram()`).
- `STOP` (phase 6): SameBoy freezes the DMG APU while stopped
  (`timers_run()` adds no APU cycles; `GB_apu_run()` skips CH4's delayed
  start and counter under `!gb->stopped`).
- Public API: `gb_callbacks.audio_sample(user, left, right)` is a
  placeholder whose rate and resampling were left to this phase
  (`include/gb/gb.h`).
- Line budget: APU 2,500 (`AGENTS.md`). SameBoy's `apu.c` is 2,772 lines
  for DMG, CGB, AGB and the output stage; docboy's `apu.cpp` 2,351.

## Mechanisms in scope

Pan Docs is the prose source; SameBoy is the model to follow (maintainer's
default). Line numbers are SameBoy `Core/apu.c` unless stated.

| Mechanism | Pan Docs | SameBoy |
|---|---|---|
| DIV-APU and frame sequencer (length 256 Hz, sweep 128 Hz, envelope 64 Hz); extra step from a `DIV` write | "DIV-APU" | `GB_apu_div_event()` 706, `GB_apu_div_secondary_event()` 799, `timing.c:284-292` |
| `NR52` power: off clears `NR10`–`NR51` and the channels, keeps wave RAM; DMG keeps the length counters and accepts `NR11`/`NR21`/`NR31`/`NR41` while off | `AUDENA` | `GB_apu_write()` 1780-1790, `NR52` 1821-1850 |
| Read masks and `NR52`'s active bits | "Audio Registers" | `GB_apu_read()` 1179-1220 |
| Pulse duty, period timer, period write delay, first duty step after power-on, low timer bits kept on trigger | CH1/CH2, "Obscure Behavior" | `GB_apu_run()` square loop around 1020 |
| CH1 sweep: shadow, delayed calculation, negate lock, overflow on trigger | CH1 | `trigger_sweep_calculation()` 658, `sweep_calculation_done()` 642, `nr10_write_glitch()` |
| Length counters and extra length clocking on `NRx4` | "Length timer", "Obscure Behavior" | `NRx4` cases (2027, 2140, 2264) |
| Envelope, its trigger reload, and DMG "zombie" `NRx2` writes | "Volume & envelope", "Obscure Behavior" | `tick_square_envelope()` 571, `_nrx2_glitch()`/`nrx2_glitch()` 511-570 |
| CH3: sample buffer, first sample, DMG wave RAM access only on the fetch clock, retrigger corruption | CH3, "Obscure Behavior" | `GB_apu_read()` 1210-1218, `GB_apu_write()` 1791-1796, wave loop ~1060 |
| CH4: 14-bit counter, LFSR, short mode, shift 14/15, DMG feedback latch, delayed start, live `NR43` writes | CH4, "Obscure Behavior" | 1101-1145, `nr43_write()` 1441, `NR43` 2196, `NR44` 2233 |
| DACs (`NRx2 & $F8`, `NR30` bit 7), the mixer `NR51`, master volume `NR50` | "DACs", "Mixer" | `update_sample_internal()` 194 |
| High-pass filter, DAC fade, band-limited resampling | "Mixer", "Obscure Behavior" (HPF code) | `render()` 321, `band_limited_*` 9-95 |

Out of scope: `PCM12`/`PCM34` (CGB only), the CGB APU differences
(phase 17), `VIN` (no cartridge drives it in the DMG library), SameBoy's
"interference" noise and the SGB intro mute.

## Channel 4, Zelda and what gb-cycle hit

### What Zelda's intro exercises

The Legend of Zelda: Link's Awakening (Rev 2, MBC1 + RAM + battery, header
type `$03`) from power-on, 60 emulated seconds of its intro with no button
pressed, on SameBoy DMG-B:

| Event | Count |
|---|---|
| `NR43` writes | 76, all with CH4 active |
| `NR43` writes on a counter reload (`countdown_reloaded`) | 15 |
| CH4 triggers | 59, of which 18 take the DMG delayed start (`alignment & 3 != 0`) |
| LFSR clocks where the DMG feedback latch differs from the live feedback | 26 of 4.7 million |
| `NRx2` writes through the zombie path | 654 |
| Wave RAM accesses with CH3 active | 0 |
| Value changes per channel (CH1/CH2/CH3/CH4) | 44,106 / 64,656 / 10,406 / 787,782 |

Turning off any one of three DMG CH4 mechanisms in SameBoy changes CH4's
output stream within those 60 seconds: the feedback latch (`noise_feedback_latch`,
1120-1125, `clock_lfsr()` 865), the live-write glitch through `$FF`
(`NR43`, 2196-2228) and the delayed start (`dmg_delayed_start`, 2236-2238,
958-973). So the intro is a sharp test of CH4 and of the envelope's zombie
writes, not of CH3's wave RAM quirks.

SameBoy says of `nr43_write()` that `NR43` writes "are often
non-deterministic, and they're revision and instance specific", and that it
emulates "a simplified and deterministic variant of specific instances of
revisions I own" (1443-1460, SameBoy issue #397); the zombie `NRx2` writes
are partly non-deterministic on pre-CGB models too (`nrx2_glitch()`,
555-561). Phase 5 met the same situation with the OAM bug and admitted a
case SameBoy calls instance-specific when SameBoy models it as a fixed
formula of hardware state (`docs/research/phase-5.md`, D7, D11).

### gb-cycle's lessons (lessons register only)

- gb-cycle built CH4 in its own T-cycle domain, then ported SameBoy's
  hidden counter, alignment and delayed start piece by piece, translating
  SameBoy's 2 MiHz bookkeeping by hand ("alignment advances every other T,
  delayed start lasts 12 T"). Its notes record Zelda's CH4 "staircase" off
  by `+0x84`, then a constant `-0x08`, then `+0x03`/`+0x04` "concentrated in
  the very first powered-on CH4 trigger / `NR52`-on interaction", never
  zero (`docs/roadmap/07-audio.md`, last section).
- It added "repo-local Zelda-tail suppression guards" and removed them
  later (same file, phase 7.5): tuning against a commercial ROM by ear,
  which `AGENTS.md` rules 1 and 3 forbid here.
- Its own open item says the way out: "compare the explicit pass/action
  trace against an isolated CH4 output oracle instead of retuning from
  broad commercial-audio symptoms" (`docs/TODO.md`,
  `CH4-NR43-OUTPUT-ORACLE`).
- Its output stage (DAC fade "one conservative curve", windowed-sinc
  resampler retuned when "high-pitched commercial content still sounds
  harsher") was tuned at the same time as the channels, so a channel
  difference and an output difference could hide each other.
- What it learnt that carries over: CH4's hidden alignment keeps counting
  while `NR52` is off; the frame sequencer comes from the shared counter,
  never from an audio timer; host sample rate must never feed back into
  emulated state.

Taken together: gb-c keeps the APU in SameBoy's clock domain (2 MiHz APU
cycles with SameBoy's `lf_div` and CH4 `alignment` as state, advanced from
the same counter as the timer), and judges every channel against SameBoy's
exact digital output, never by ear or through the output stage.

## Comparing audio with SameBoy

SameBoy's audio has three layers:

1. **Channel level**: each channel's digital value 0–15, set through
   `update_sample()` with the clock offset of the change (272). Integer,
   from emulated state only.
2. **Mix**: `(0xF - 2 × value) × volume` per channel, routed by `NR51` and
   scaled by `NR50` (`update_sample_internal()`, 250-260); a channel whose
   DAC is off holds its last value. Integer too.
3. **Output**: band-limited synthesis to the host rate (tables built with
   `sin`/`cos` in `double`, 9-55), DAC attack and decay (`DAC_DECAY_SPEED`,
   "only measured on one DMG"), a DAC delay, the high-pass filter in
   `double` (`render()`, 393-430) and optional "interference" from
   `rand()` (282-315, "not scientifically measured, but based on ear").

Measured on Zelda's 60-second intro: a hash of each channel's sequence of
values is the same at a 2 MiHz sample rate and at 48 kHz, while the
interleaving of changes across channels and the final PCM differ. Layers 1
and 2 can be compared exactly; layer 3 cannot be compared byte for byte
across hosts or sample rates.

The comparison (decision 6):

- `tools/sameboy-compare audio`: both cores run the same ROM from power-on
  (with the input script when needed); each records every change of each
  channel's level as (clock, channel, value), plus `NR50`, `NR51` and the
  DAC enables; the first difference is reported with its clock, channel
  and the last APU register writes before it. SameBoy's side reads the
  levels through `GB_INTERNAL` after each run, as the phase 5 harness did.
- Pass: identical streams over a fixed number of frames. A hash of each
  stream goes in the test's log so a later regression is seen at once.
- PCM: informative only, two WAVs written side by side for listening, and
  a simple number (peak and RMS difference per frame) printed, never a
  gate.

## Tests

Measured on SameBoy DMG-B with the boot ROM:

| Suite | ROMs | Judged by | SameBoy DMG-B |
|---|---|---|---|
| Blargg `dmg_sound` singles | 12 | `$A000` result byte | 12/12 |
| Blargg `dmg_sound` combined | 1 | framebuffer, SameBoy's image | (its reference) |
| docboy `apu/` | 320 (CH1 224, CH2 2, CH3 92, CH4 2) | `$FFF0` | 309/320 |
| docboy `boot/boot_regs_audio`, `_off` | 2 | `$FFF0` | 2/2 |
| Gambatte `sound/` with a DMG result | 89 `outaudio0/1` | output constant or not over the last frame of 349 | 86/89 |
| Gambatte `sound/` with a DMG screen result | about 53 `_out<hex>` | framebuffer against Gambatte's digit patterns | not measured |
| SameSuite `apu/div_write_trigger`, `_10` | 2 | Fibonacci registers at `LD B,B` | 2/2 |
| Mooneye `bits/unused_hwio-GS`, `boot_hwio-dmgABCmgb` | 2 | Fibonacci registers | 2/2 |
| Blargg `oam_bug/7-timing_effect` | 1 | `sameboy-compare`, 10,000,000 instructions | (the oracle) |

- docboy's eleven SameBoy failures are all CH1 sweep timing
  (`ch1_period_sweep_*`); the dossier reads each against docboy's model.
- Gambatte's ROMs carry `dmg08`, which c-sp reads as DMG-CPU-08, revision
  unknown (`gambatte/game-boy-test-roms-howto.md`); under `AGENTS.md` they
  may be registered and their failures compared with SameBoy first. Its
  runner judges `outaudio` on the raw mix at 2 MiHz with no high-pass
  filter, 334 frames for the boot ROM plus 15 (`testrunner.cpp`,
  `runTestRom()`, `evaluateStrTestResults()`), which is layer 2 above. The
  three SameBoy mismatches are `ch1_init_reset_sweep_counter_timing_4`,
  `ch2_init_reset_env_counter_timing_5` and `_11`.
- The rest of SameSuite's APU ROMs read `PCM12`/`PCM34` and are CGB only
  (their README); gbmicrotest's `audio_testbench` and
  `wave_write_to_0xC003` do not report on `$FF82` within 20,000,000
  clocks on SameBoy, so they are not tests as they stand.
- Not found for the DMG: any test of the mixer, the DACs or the high-pass
  filter (SameSuite's README lists "write mixer tests" as to do).

## Commercial ROMs

- **Zelda: Link's Awakening** (`$03`, MBC1, phase 3): the intro before
  Start, from power-on, no input, compared at the channel level (above).
- **Donkey Kong** (`$03`): phase 4's frame comparison stopped on an `NR51`
  read at frame 355 (`docs/research/phase-4.md`, closing notes), so it
  needs register read-back to follow the same code as SameBoy.
- **Prehistorik Man**: Pan Docs cites it for extra length clocking; the
  breakage it names is CGB-02's, not the DMG's.
- Other DMG ROMs on the maintainer's machine that use sound heavily:
  Super Mario Land, Kirby's Dream Land, Tetris, Metroid II, Pokémon Red.

## Proposed order of work

A first cut for the dossier, one step per pull request:

1. Lists and bench: register the suites above, `pending` until their step;
   `gb-romtest` gains the Gambatte `outaudio` detector on the core's mix;
   `sameboy-compare audio` with its synthetic self-test.
2. Registers and power: `$FF10`–`$FF3F` decode, read masks, `NR52` on/off,
   wave RAM and its power-on draw, length writes while off. Mooneye `hwio`,
   Blargg `01-registers`, `11-regs_after_power`, docboy `boot_regs_audio*`.
3. Frame sequencer and length: DIV-APU edges, extra length clocking.
   Blargg `02`, `03`, `08`; docboy `*_length_timer*`.
4. Pulse channels and envelope, with the zombie writes: Gambatte CH1/CH2
   ROMs, SameSuite `div_write_trigger*`.
5. CH1 sweep: Blargg `04`–`07`, docboy `ch1_period_sweep_*`.
6. CH3: Blargg `09`, `10`, `12`, docboy `ch3_*`.
7. CH4 in SameBoy's domain: counter, LFSR, feedback latch, delayed start,
   live `NR43` writes; Zelda's intro at the channel level.
8. Mix and output: `NR50`/`NR51`, the DACs and the core's output contract
   (decision 5), the output module (decision 10), `7-timing_effect` to
   10,000,000 instructions.
9. Closing: dossier review, held-out run, commercial ROMs.

## Open questions

1. (Decided, decision 5.)
2. (Decided, decision 6.)
3. (Decided, decision 7.)
4. (Decided, decision 8.)
5. (Decided, decision 9.)
6. (Decided, decision 10.) Whether SameBoy's DAC delay, which aligns its
   DAC gain with its band-limited synthesis, belongs to the chosen
   resampler is the dossier's to settle.

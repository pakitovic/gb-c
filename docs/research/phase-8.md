# Phase 8 research dossier — DMG APU

This is the phase 8 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 8 code and reviewed by the maintainer first. It
lists the hardware mechanisms in scope, how SameBoy and docboy model them and
where they differ, the pitfalls gb-cycle hit, what SameBoy does on the gate
tests and on the four commercial ROMs (measured, not assumed), the test
lists, and the decisions proposed to the maintainer (D-numbers, decision log
at the end). It absorbs and replaces the pre-research notes
`docs/research/phase-8-notes.md` (2026-12-06), which this change deletes;
every note was checked against its source and is either confirmed below or
corrected.

**Status: reviewed, 2026-12-07; closing review and held-out run done
2026-12-09 ("Closing review", "Held-out run"). Phase 8 closed by the
maintainer, 2026-12-09.** D1–D10 were taken by
the maintainer while the roadmap was refined (PR #94). D11–D24 were
accepted at the review, one by one. Q1–Q4 were put to the maintainer one
at a time and are decided (D25–D28). Development can start with D22's
first step.

Phase 8 adds the DMG audio processing unit behind `$FF10`–`$FF3F`: the frame
sequencer, `NR52` power, the two pulse channels with length, envelope and
CH1's sweep, the wave channel and its RAM, the noise channel and its LFSR,
the DACs and the `NR51`/`NR50` mix; and, outside the core, the output module
that turns the core's levels into host PCM. DMG only; gb-c is a DMG-B
(`AGENTS.md`).

Metaphor: the APU is a four-piece band with a drummer. The drummer is the
frame sequencer: it does not keep its own time, it follows the system
counter's `DIV` bit 4, so a `DIV` write is someone kicking the drum. Each
player (channel) plays a note (its period counter), louder or softer (its
envelope), for a while (its length). The mixer desk (`NR51`, `NR50`) decides
who goes to which speaker. The core's job ends at the desk's output: it
writes down, clock by clock, what each player plays. The PA system of the
room (high-pass filter, DAC fade, resampling to 48 kHz) is a separate
machine, the output module, because a recording of the band must not depend
on the room it is played back in.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| Pan Docs | `gbdev/pandocs` `ceaa9d2` | `Audio.md`, `Audio_Registers.md`, `Audio_details.md` |
| GBCTR | `8a7a0128e6cf3ca59cdfdf802d08cf9c53c01d21` | no APU chapter: only the clock tree (`chapter/console/clocks.typ`) and the memory map |
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/apu.c` (all DMG paths), `Core/apu.h`, `Core/timing.c` (`GB_set_internal_div_counter()` `:271-295`, `timers_run()` `:297-322`), `Core/memory.c` (`$FF10`–`$FF3F` dispatch `:742`, `:1782`); history of `Core/apu.c` since 2026-02 (PR #790) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `src/docboy/docboy/audio/apu.cpp` (CH1 sweep `:1381-1512`, `:1660-1831`; `NRx2` glitch tables `:37-150`), `tests/config/dmg.json`, `tests/roms/dmg/docboy/apu/` (320 ROMs, no sources), history of the CH1 sweep (`f7aae7b`–`cac8d2e`, 2025-08/09) |
| c-sp game-boy-test-roms | v7.0 (already fetched) | `blargg/dmg_sound`, `gambatte/sound` (164 ROMs), `same-suite/apu`, `mooneye-test-suite/acceptance/bits`, `gambatte/game-boy-test-roms-howto.md` |
| Gambatte | `gambatte-core` `d819bad196` | `test/testrunner.cpp` (`runTestRom()`, `evaluateStrTestResults()`) |
| gb-cycle | `fca4fb1f` | `docs/roadmap/07-audio.md`, `docs/hardware/APU.md`, `docs/TODO.md`, PRs #53, #78, #81 (lessons only, `AGENTS.md`) |

Measurements were taken with a scratch probe outside the repository: SameBoy
`ea667ad7` as `GB_MODEL_DMG_B`, from power-on through the official DMG boot
ROM (SHA-256 `cf053ecc…`), with counters added to `apu.c` and switches that
turn single mechanisms off (`/mnt/project-files/phase8-refine/`, `sbapu.c`
for the test ROMs, `sbmusic.c` for the commercial ROMs). Commercial ROMs
were run on the maintainer's machine only.

## Where gb-c stands

- No APU. `$FF10`–`$FF3F` read `$FF` from the precharged bus and writes are
  dropped (`src/core/bus.c`, `read_io()`; `docs/research/phase-3.md`, D5).
- The system counter is SameBoy's: one 16-bit counter stepped by 4 each
  M-cycle, every change through `gb_timer_set_counter()`, which reports
  falling edges to the timer and the serial clock (`src/core/timer.c:104`).
  SameBoy's same function also raises the APU's two events: a falling edge
  of bit 12 (`DIV` bit 4) is the DIV-APU event, and a rising edge of the
  same bit, when there was no falling one, is the envelope's secondary event
  (`timing.c:284-292`). The hook is there; the APU is not.
- APU cycles: SameBoy adds 2 APU cycles (2 MiHz) at each counter step
  (`timing.c:316`), none while a DMG is stopped (`:299-305`), and catches
  the APU up (`GB_apu_run()`) before every APU read and write and at every
  DIV-APU event. gb-c's counter steps at the same point of the M-cycle
  (`docs/research/phase-3.md`, D2), so the APU can be caught up from it the
  same way.
- Power-on RAM: gb-c draws WRAM, HRAM and OAM as SameBoy's `reset_ram()`
  does for DMG-B; wave RAM is drawn next and is left to this phase
  (`src/core/gb.c:52`, `power_on_ram()`).
- `STOP` (phase 6): SameBoy freezes the DMG APU while stopped
  (`timers_run()` adds no APU cycles; `GB_apu_run()` skips CH4's delayed
  start and counter under `!gb->stopped`, `apu.c:959`).
- Public API: `gb_callbacks.audio_sample(user, left, right)` is a
  placeholder whose rate and resampling were left to this phase
  (`include/gb/gb.h:120-123`).
- Line budget: APU 2,500 (`AGENTS.md`). SameBoy's `apu.c` is 2,772 lines:
  about 450 of output stage (band-limited synthesis, DAC fade, high-pass
  filter, interference), about 350 of recording and VGM logging, and the
  rest emulation for every model. docboy's `apu.cpp` is 2,351 plus a
  496-line header.

## Mechanisms in scope

Pan Docs is the prose source; SameBoy is the model to follow (maintainer's
default). Line numbers are SameBoy `Core/apu.c` unless stated. "PR #790" marks
a mechanism SameBoy added in October 2026 from recordings of one DMG (below,
"SameBoy's recent DMG audio work").

### M1. The APU clock and the DIV-APU events

Pan Docs ("DIV-APU"): the frame sequencer steps on a falling edge of `DIV`
bit 4 (bit 12 of the system counter), 512 Hz; length at 256 Hz, sweep at
128 Hz, envelope at 64 Hz. A `DIV` write that clears a set bit 4 is a step.

SameBoy: `GB_apu_div_event()` (706-797) increments `div_divider` and clocks
the envelope countdown (`& 7 == 7`), the lengths (odd steps) and the sweep
(`& 3 == 3`). The envelope tick itself happens in two halves: the countdown
reload is armed on the secondary event, the rising edge of bit 12
(`GB_apu_div_secondary_event()`, 799-822, `set_envelope_clock()` 498), and
the volume steps at the next DIV-APU event (`tick_square_envelope()` 571,
`tick_noise_envelope()` 615). Turning the APU on while bit 12 is set skips
the first event (`GB_apu_init()` 1163-1177, `skip_div_event`).

Inside the APU, time is counted in 2 MiHz APU cycles (`apu_cycles`), with
`lf_div` the 1 MiHz phase (`GB_apu_run()`, 976) and CH4's `alignment` a
free-running count (977). `lf_div` starts at 1 on power-on (`GB_apu_init()`).

docboy: the same edges from its own DIV (`apu.cpp`).

### M2. `NR52` power and the read masks

Pan Docs ("`NR52`", "Audio Registers"): bit 7 powers the APU; off clears
`NR10`–`NR51` and makes them read-only; wave RAM survives; bits 0–3 report
the channels' active flags. Unused bits read 1.

SameBoy: `NR52` write (1821-1850): on, `GB_apu_init()`; off, every channel's
level to 0, the whole APU state and `NR10`–`NR51` zeroed. On a DMG the four
length counters survive power-off (1843-1848), and `NR11`, `NR21`, `NR31`,
`NR41` are still written while off (1779-1788), with the duty bits of `NR11`
and `NR21` masked (1876-1878). Reads: `GB_apu_read()` (1179-1221), the mask
table (1197-1207) and `NR52` built from the active flags (1182-1195). docboy
models the same.

### M3. Pulse channels: period, duty, triggers

Pan Docs (CH1, CH2, "Obscure Behavior"): an 11-bit period counter clocked
at 1 MiHz, an 8-step duty sequencer; a trigger reloads the counter but keeps
its low two bits; the duty position is reset only on power-on.

SameBoy: the square loop of `GB_apu_run()` (1016-1056); `NR13`/`NR23` writes
take effect on the next reload unless the counter just reloaded
(1901-1910); the trigger and its first-step delay in the `NRx4` case
(1912-2043). Three PR #790 mechanisms, DMG-B only:

- the duty clock keeps running after length expiry or sweep overflow until
  the DAC or the APU is turned off (`square_clock_active`, 1016-1022,
  "GEXU/BUTA" gates), so the next trigger starts at the right duty phase;
- the duty output is latched between period clocks (`square_duty_output`,
  1038, `update_square_sample()` 462-482, "DUWO/DOME" latches), so a duty
  write lands at the next clock;
- the sample index step-back hack on `NRx4` writes (1915-1929), see D17.

### M4. CH1 sweep

Pan Docs (CH1 sweep): a shadow period, a calculation every pace steps,
overflow disables the channel, a calculation on trigger when the step is
not 0, and negate mode locking out increase after a subtraction.

SameBoy: `trigger_sweep_calculation()` (658-684) starts a calculation that
lands `square_sweep_calculate_countdown` APU cycles later
(`sweep_calculation_done()` 642-656, called from 978-1005);
`channel_1_restart_hold` delays the trigger's own calculation (2019); the
negate lock (`channel1_completed_addend`, 1853-1868); `nr10_write_glitch()`
(1223-1291) for an `NR10` write while a calculation is pending. SameBoy
marks one line a hack: the reload timer of the delayed calculation is
`1 + lf_div`, or 1 during a `DIV` write, "because DIV write timing is
inaccurate" (673-677), see D17. PR #790 left the sweep out ("excluding
sweep", merge `78053a5`).

docboy rewrote its sweep in August–September 2025 from its own ROMs (commits
`f7aae7b`–`cac8d2e`): a separate reload countdown of 2 ticks, a restart
countdown of 5, a trigger counter that selects when the trigger's
calculation lands (`apu.cpp` 1390-1512, 1693-1831). More states than
SameBoy's; the two models agree on all but eleven of docboy's 224 CH1 ROMs
(below, "docboy's CH1 sweep ROMs").

### M5. Length counters

Pan Docs ("Length timer", "Obscure Behavior"): 6-bit (8-bit for CH3)
counters clocked on odd frame sequencer steps; enabling length on an
`NRx4` write while the next step does not clock length clocks it once
("extra length clocking"); a trigger with length 0 loads the maximum, minus
one in that same case.

SameBoy: `GB_apu_div_event()` (750-792) and the `NRx4` cases (2026-2041,
2140-2157, 2263-2280).

### M6. Envelope and the DMG `NRx2` "zombie" writes

Pan Docs ("Volume & envelope", "Obscure Behavior"): the envelope steps
every pace × 64 Hz; a write to `NRx2` while the channel plays changes the
volume in ways that depend on the old and new values ("zombie mode").

SameBoy: `tick_square_envelope()` (571-613), the lock when the volume hits
0 or 15 (`set_envelope_clock()` 498-509), and `nrx2_glitch()` (555-569):
on a DMG the write goes through `$FF` first, so `_nrx2_glitch()` (511-553)
runs twice, old → `$FF` → new. SameBoy says some of these are
non-deterministic on pre-CGB models ("`$x0` writes seem to be
non-deterministic while `$x8` always work as expected", 557-561); it
emulates one fixed variant (decision 9). docboy models the same glitch with
observed-result tables (`GLITCH_NRX2_NEGATE`, `GLITCH_NRX2_INCREMENT`,
`apu.cpp` 37-150), which `AGENTS.md` rule 2 forbids here: gb-c follows
SameBoy's state machine.

### M7. CH3: wave RAM, sample buffer, DMG access window, retrigger corruption

Pan Docs (CH3, "Obscure Behavior"): CH3 reads one wave RAM byte per two
samples; on a DMG the CPU can access wave RAM while CH3 plays only on the
clock CH3 fetches it, and then reaches the byte CH3 reads; elsewhere it
reads `$FF` and writes are dropped. Retriggering CH3 while it reads a byte
corrupts the first bytes of wave RAM.

SameBoy: the wave loop (1060-1100); reads and writes while active
(1209-1216, 1791-1796, `wave_form_just_read`); the inactive DMG wave bus
pulled high (`read_wave_sample_bus()` 873-883, PR #790); the retrigger
corruption in `NR34` (2086-2120) with DMG-B's majority variant (PR #790,
commit `2fd3b1b`: "both plain block copy and source-byte corruption have
been observed" on DMG-B; SameBoy picks the majority function it measured);
`bugged_read_countdown` (944-956).

### M8. CH4: counter, LFSR, feedback latch, delayed start, live `NR43` writes

Pan Docs (CH4, "Obscure Behavior"): a 15-bit LFSR (7-bit in short mode)
clocked from a divider and a 14-bit counter by `NR43`'s shift; shifts 14
and 15 stop the clock.

SameBoy: the counter loop (1102-1146) with its 14-bit `counter` and
`counter_countdown`; the DMG feedback latch "JOTO", captured on the falling
edge of the selected counter bit and shifted in on the rising edge
(1120-1125, `clock_lfsr()` 865-871, PR #790, commit `3b0d5d4`); the DMG
delayed start when `alignment & 3 != 0` at the trigger (`NR44`, 2236-2238;
`dmg_delayed_start`, 960-973); `prepare_noise_start()` (1293); live `NR43`
writes (`nr43_write()` 1441-1775), which on pre-CGB-D revisions go through
`$FF` and three intermediate values and may step the LFSR. SameBoy says of
it: "often non-deterministic, and they're revision and instance specific.
This implementation is trying to emulate a simplified and deterministic
'variant' of specific instances of revisions I own", and "currently only
100% accurate in CGB-E mode" (1443-1460). Decision 9 admits that fixed
variant.

### M9. DACs and the mix

Pan Docs ("DACs", "Mixer"): a channel's DAC is on when `NRx2 & $F8` is not
0 (`NR30` bit 7 for CH3); the mixer sums the analog outputs routed by
`NR51` and scales them by `NR50` (volume + 1).

SameBoy: `GB_apu_is_DAC_enabled()` (148-174); `update_sample_internal()`
(194-270): per channel `(0xF - 2 × value) × (volume + 1)` on each side
routed by `NR51`; a channel whose DAC is off keeps its last value
(`samples[]`, 244-249); `NR50`/`NR51` writes re-mix every channel
(1810-1819). This is the core's output contract (decision 5): integer, from
emulated state only.

### M10. Post-boot APU state

The boot ROM plays its chime on CH1 (`NR12 = $F3`, two triggers) and hands
over at `$0100` with CH1 still sounding (`NR52` reads `$F1`; Pan Docs,
"Power Up Sequence"). A core started without the boot ROM must start with
the APU as the boot ROM leaves it: register values, `div_divider`,
`lf_div`, CH1's period counter, duty position, volume and envelope
countdown, CH4's `alignment`. docboy's runner starts its ROMs without a
boot ROM by default (`tests/testutils/testutils/runners.h`), and so does
gb-c's docboy list. See D15.

### M11. Output stage (outside the core)

Pan Docs ("Mixer", HPF code in "Obscure Behavior"): a capacitor high-pass
filter, charge factor `0.999958` per DMG clock.

SameBoy (`render()` 321-460, `band_limited_*` 9-130): a 64-tap band-limited
synthesizer per channel (tables in `double`, built with `sin`/`cos`), the
DAC fade (`DAC_DECAY_SPEED`, `DAC_ATTACK_SPEED`, `smooth()`), the high-pass
filter in `double`, the DMG mixer disconnected while every DAC is off with
the capacitor held (PR #790, `82c17ac`), and the "DAC delay" (346-352,
PR #790, `af503ed`), see D18. Interference (282-315) stays out
(decision 10).

### Out of scope

`PCM12`/`PCM34` (CGB only), the CGB, AGB and double-speed paths (phase 18),
`VIN` (no DMG cartridge drives it), SameBoy's interference, the SGB intro
mute, and SameBoy's VGM and WAV recording.

## How SameBoy and docboy are built

| | SameBoy | docboy |
|---|---|---|
| Advance | lazy: `apu_cycles` accumulates 2 per M-cycle; `GB_apu_run()` catches up on every APU access and DIV-APU event | lockstep, every T-cycle (`Apu::tick_t*`) |
| Clock domain | 2 MiHz APU cycles, `lf_div` for the 1 MiHz phase | T-cycles with `apu_clock` parity |
| Output | `update_sample()` per channel with a clock offset, then band-limited synthesis | samples at a host rate from the channel digital values |
| Glitches | state machines (`_nrx2_glitch()`, `nr43_write()`) | `NRx2` from tables of observed results |
| Revisions | `GB_MODEL_DMG_B` only for PR #790's mechanisms | one DMG (not stated) |

gb-c follows SameBoy's advance model (`AGENTS.md`, "Timing model": blocks,
no lockstep) and its clock domain: the bookkeeping that gb-cycle failed to
translate to T-cycles by hand is kept as SameBoy keeps it (D12).

## SameBoy's recent DMG audio work (PR #790)

The pinned commit contains SameBoy PR #790 ("APU: improve DMG audio fidelity
from hardware recordings (excluding sweep)", Jeff Lynn, merged 2026-11-01):
nine commits that add DMG-B-only mechanisms measured from audio recordings
of one physical DMG ("only measured on one DMG (CPU revision unconfirmed)",
325, 390, 474, 867, 1020, 2285), some of them written with AI assistants
(commit trailers). They are: the CH4 feedback latch, the pulse duty clock
after expiry, the duty output latch, the DMG-B wave RAM majority
corruption, the inactive wave bus, the CH4 background counter on DAC
disable, the mixer disconnect, the DAC reconnect and the DAC delay. Nothing
in `Core/apu.c` has changed upstream since (`git log ea667ad7..master`).

They are SameBoy's model at the pin, and gb-c follows it (D11). Each is
recorded here because a month-old mechanism from one unit is a weaker
oracle than SameBoy's older ones: when a gate test disagrees with one of
them, that is the first place to look, and the dossier review lists which
ones a gate test exercised.

## Pitfalls gb-cycle hit (lessons only)

- gb-cycle built CH4 in its own T-cycle domain, then ported SameBoy's
  hidden counter, alignment and delayed start piece by piece, translating
  SameBoy's 2 MiHz bookkeeping by hand. Its notes record Zelda's CH4
  "staircase" off by `+0x84`, then `-0x08`, then `+0x03`/`+0x04`,
  "concentrated in the very first powered-on CH4 trigger / `NR52`-on
  interaction", never zero (`docs/roadmap/07-audio.md`, last section).
- It added "repo-local Zelda-tail suppression guards" and removed them
  later: tuning against a commercial ROM by ear, which `AGENTS.md` rules 1
  and 3 forbid.
- Its own open item names the way out: "compare the explicit pass/action
  trace against an isolated CH4 output oracle instead of retuning from
  broad commercial-audio symptoms" (`docs/TODO.md`,
  `CH4-NR43-OUTPUT-ORACLE`).
- Its output stage (DAC fade, windowed-sinc resampler retuned when content
  "sounds harsher") was tuned at the same time as the channels, so a
  channel difference and an output difference could hide each other.
- What carries over: CH4's hidden alignment keeps counting while `NR52` is
  off; the frame sequencer comes from the shared counter, never from an
  audio timer; the host sample rate never feeds back into emulated state.

gb-c's answer to all four: SameBoy's clock domain kept as state (D12), CH4
compared on its own against SameBoy's level stream from the first trigger
(decision 6, D21), and the output module built and tested apart, after the
channels match (D20).

## What SameBoy does on the gate tests

Measured with the probe (SameBoy DMG-B, boot ROM, `GB_random_seed(0)`):

| Suite | ROMs | Judged by | SameBoy DMG-B |
|---|---|---|---|
| Blargg `dmg_sound` singles | 12 | `$A000` result byte | 12/12 |
| Blargg `dmg_sound` combined | 1 | framebuffer, SameBoy's image | (its reference) |
| docboy `apu/` | 320 (CH1 224, CH2 2, CH3 92, CH4 2) | `$FFF0` | 309/320 |
| docboy `boot/boot_regs_audio`, `_off` | 2 | `$FFF0` | 2/2 |
| Gambatte `sound/` with a DMG audio result | 89 `outaudio0/1` | output constant or not over the last frame of 349 | 86/89 |
| SameSuite `apu/div_write_trigger`, `_10` | 2 | Fibonacci registers at `LD B,B` | 2/2 |
| Mooneye `bits/unused_hwio-GS`, `boot_hwio-dmgABCmgb` | 2 | Fibonacci registers | 2/2 |
| Blargg `oam_bug/7-timing_effect` | 1 | `sameboy-compare`, 10,000,000 instructions | (the oracle) |

The docboy figures were measured again for this dossier (311/322 with the
boot tests, all eleven failures in CH1's sweep); the rest are the notes'
and were not repeated.

### docboy's CH1 sweep ROMs

docboy verified its ROMs on a DMG (`docs/research/phase-5.md`, D11), so
these are hardware results SameBoy misses. Each failure is one side of a
pair or a sweep across a parameter whose neighbours pass: a one-step edge,
not a missing mechanism.

| Family (passing siblings) | SameBoy fails | Edge |
|---|---|---|
| `step<N>[_period<P>]` (24 of 26) | `step6_period93_round2`, `step7_period247` | the delayed calculation lands one step late for those periods: `period92`, `period94`, `step6_period93_round1`, `step7_period248` pass |
| `change_direction_twice_period_overflow` (6 of 7) | `_round1_2` | negate toggled twice during the calculation delay |
| `change_period_nr14_during_recalc_delay<D>` (22 of 25) | `delay14279`, `delay14284`, `delay14285_round2` | an `NR14` write in the calculation delay; the `step0_` variants all pass |
| `change_step_6_to_5` (36 of 37) | `_period152_round2` | an `NR10` step write in the calculation delay |
| `disable_on_double_trigger_step<S>_delay<D>` (20 of 24) | `step1_delay0_round1`, `step1_delay1_round1`, `step6_delay00_round1`, `step6_delay5_round1` | a second trigger in the calculation delay of the first; every `_round2` passes |

All eleven sit on the timing of SameBoy's delayed calculation: its reload
timer (`1 + lf_div`, the line SameBoy calls a hack, 673-677) and
`channel_1_restart_hold` (2019). docboy times the same calculation with a
two-tick reload countdown and a trigger counter (`apu.cpp` 1422-1449,
1787-1820). Reproducing docboy's edges would mean replacing SameBoy's sweep
with docboy's, and `tools/sameboy-compare audio` would then differ from
SameBoy on CH1 wherever those edges are reached. Decided: D25.

### Gambatte's three

`ch1_init_reset_sweep_counter_timing_4` (expects output, SameBoy silent),
`ch2_init_reset_env_counter_timing_5` and `_11` (expect silence, SameBoy
sounds). Their neighbours `_3`, `_8`, `_9` and `_4`, `_10`, `_14`, `_15`
pass: one-cycle edges of when a trigger resets the sweep and envelope
counters against the DIV-APU step. Gambatte's DMG is a DMG-CPU-08 of unknown
revision (c-sp howto), so under `AGENTS.md` these are compared with SameBoy
first: gb-c registers them `EXPECT fail` as SameBoy fails them (D19).

## Commercial ROMs (decision 8)

Measured on the maintainer's machine, SameBoy DMG-B from power-on with the
boot ROM, no input unless stated, counting each channel's level changes and
CH4's events (`sbmusic.c`):

| ROM (SHA-256 prefix in D21) | What plays | CH4 | Proposed frames |
|---|---|---|---|
| Zelda: Link's Awakening (USA, Europe) (Rev 2) | intro (storm at sea, frames ~1,500–4,000, CH4 heavy), then the title tune (frames ~4,000–6,500, no CH4); the attract cycle repeats from frame ~7,000 | 787,782 changes, 76 `NR43` writes, 18 delayed starts by frame 4,000 | 6,500 |
| Donkey Kong (World) (Rev 1) (SGB Enhanced) | title and attract demos, no repeat in 10,700 frames | 1,030,368 changes, 595 `NR43` writes, 262 delayed starts by frame 4,000 | 4,000 |
| Metroid II: Return of Samus (World) | title tune (CH1–CH3 from frame ~1,500), then the intro demo with CH4 (frames ~5,500–8,000); the cycle repeats from frame ~8,500 | 20,708 changes, 96 `NR43` writes by frame 8,000 | 8,000 |
| Super Mario Land (W) (V1.1) | **nothing without input**: the boot chime, then a silent title screen; with Start pressed at frame 700, world 1-1's music until time runs out | with Start: 1,540,630 changes, 230 `NR43` writes, 111 delayed starts by frame 3,000 | 4,000 with one Start press (D26) |

The counts are SameBoy's; gb-c's run is the gate, compared change by
change (decision 6). Zelda's intro is still the sharpest CH4 case, as the
notes found; Donkey Kong takes the most `NR43` writes and delayed starts.
Super Mario Land contradicts decision 8's "no input": D26.

## Decisions

### D1–D10. Taken while refining the roadmap

The maintainer's decisions of 2026-12-03 to 2026-12-07 (PR #94), as the
notes listed them:

1. The per-channel mute switch and its UI are phase 9; phase 8 only keeps
   each channel's output a separate value up to the mix
   (`GB_set_channel_muted()`, `update_sample()`;
   `docs/research/debug-layers.md`).
2. Blargg `oam_bug/7-timing_effect`'s `sameboy-compare` run returns to
   10,000,000 instructions here (`docs/research/phase-6.md`, D8).
3. Mooneye `bits/unused_hwio-GS` and `boot_hwio-dmgABCmgb` are phase 8
   tests (`docs/research/phase-4.md`, D7).
4. Blargg `dmg_sound`: the twelve singles and the combined ROM, whose
   reference image is SameBoy's because on hardware it repeats forever.
5. Output contract: the core hands over each channel's exact level (0–15)
   and the integer mix through `NR51` and `NR50`, with the clock of each
   change; the high-pass filter, the DAC fade and the resampling live in a
   separate output module, portable and in integer arithmetic, outside the
   emulated state.
6. Comparison: the gate is the exact stream of each channel's level
   changes (clock, channel, value) and of `NR50`, `NR51` and the DAC
   enables, identical to SameBoy's, stopping at the first difference; the
   final PCM is written for listening and measured, with no threshold.
7. Gate and held-out: as the roadmap lists them; the held-out is
   Gambatte's DMG ROMs judged on screen (`_out<hex>`).
8. Commercial ROMs: Zelda's intro, Donkey Kong, Super Mario Land and
   Metroid II, compared at the channel level from power-on with no input;
   frame counts fixed in this dossier.
9. DMG `NR43` and `NRx2` glitches: SameBoy's fixed variant enters, as in
   phase 5 (D7, D11).
10. Output module: resampling, Pan Docs' high-pass filter and the DAC fade
    as SameBoy models it; SameBoy's interference stays out.

### D11. SameBoy at the pin, PR #790 included

gb-c models every DMG mechanism as SameBoy `ea667ad7` does for
`GB_MODEL_DMG_B`, including PR #790's nine. No mechanism is taken from a
later or earlier SameBoy, and none from docboy where SameBoy has one. Each
function cites its SameBoy line. A gate test that fails on a PR #790
mechanism is analysed against SameBoy's commit message and recording before
anything else.

### D12. An APU unit in SameBoy's clock domain

- `src/core/apu.c` and its state in `gb_core_t` (`gb_apu`), with no
  `malloc`; the bus only decodes `$FF10`–`$FF3F` and calls `gb_apu_read()`
  and `gb_apu_write()`.
- The APU counts 2 MiHz APU cycles: the counter step adds 2, none while the
  CPU is stopped (`timing.c:297-316`). It is caught up (`gb_apu_run()`)
  before every APU read and write and before each DIV-APU and secondary
  event, as SameBoy's `GB_apu_run(gb, true)`; between them it is not
  touched (no lockstep). `lf_div`, `alignment`, the countdowns and
  `div_divider` are kept as SameBoy keeps them, so its arithmetic is read,
  not re-derived in T-cycles.
- The DIV-APU and secondary events come from `gb_timer_set_counter()`'s
  edges of bit 12, so a `DIV` write and `STOP`'s reset step the sequencer
  through the same path as phase 3's timer.

### D13. The core's output: level changes with their clock

The core reports every change of what the mixer sees through one callback,
`gb_callbacks.audio(user, clock, what, value)`, called as the change
happens with `clock` = `gb_clock_count()` plus SameBoy's offset of the
change inside the caught-up run (`cycles_offset` × 2 T-cycles). `what` is a
channel's level (0–15, the value SameBoy passes to `update_sample()`, held
while its DAC is off), `NR50`, `NR51` or the mask of enabled DACs. It is
called only when the value changes; SameBoy re-mixes on some calls that
change nothing (`update_sample_internal()` 241), which the comparison
ignores. `audio_sample` is removed from `gb_callbacks`:
PCM is the output module's (decision 5). The core keeps no buffer and no
host rate.

### D14. Power-on wave RAM and register state

Wave RAM is drawn right after OAM from the same seed, as SameBoy's
`reset_ram()` does for DMG-B (`src/core/gb.c`, `power_on_ram()`). The APU
starts off, `lf_div = 1`, as `GB_apu_init()` and SameBoy's reset leave it.

### D15. The post-boot APU state is SameBoy's at `$0100`

Without a boot ROM, gb-c starts the APU in the state SameBoy has at the
`$0100` handoff: every field of the APU state, CH1 still sounding the
chime. `tools/sameboy-compare` dumps it with the CPU state it already dumps
(`docs/research/phase-1.md`, criterion 5), the dump is committed, and a
test regenerates it from the pinned commit. This is the phase 3 and phase 4
post-boot rule (`docs/research/phase-3.md`, D6; `phase-4.md`, D9) extended
to the APU: the hardware's state, not a mechanism. With it, docboy's ROMs
run without a boot ROM as docboy runs them, and every ROM test can run
either way.

### D16. Glitch variants as in phase 5

The DMG `NRx2` and `NR43` glitches and the DMG-B wave RAM majority
corruption enter as SameBoy's fixed variants (decision 9): each depends
only on state the APU holds, cites its SameBoy line, and has a test that
turns red without it: a synthetic ROM through `sameboy-compare audio` that
writes `NR43` and `NR42` at every APU cycle phase of a running CH4 (roadmap
gate), and one that retriggers CH3 at each phase of its fetch.

### D17. SameBoy's two APU hacks are taken as its model, flagged

SameBoy marks two lines a hack: the sweep reload timer during a `DIV` write
(673-677) and the sample index step-back on an `NRx4` write that drops the
period below `$700` (1915-1929). Both are state reacting to what the
hardware sees, with no detection of ROMs or code. gb-c follows SameBoy's
model (`AGENTS.md`, rule 8, "following SameBoy's model is allowed") only
when a gate test fails without it, and then as a `HACK:` with an entry in
`docs/HACKS.md` and the test that needs it, as H1 and H2 were. If no gate
test needs one, it stays out and the dossier review says so.

### D18. The DAC delay belongs to the resampler

SameBoy's DAC delay (346-352, `af503ed`) holds each DAC's gain and the
enabled mask for half the band-limited kernel (`GB_BAND_LIMITED_WIDTH / 2`
samples) because the gain is applied after synthesis, so a DAC switching on
would otherwise sound before its own waveform. Its commit says so: "the
delay comes from the 64-tap synthesizer, not a hardware fit". It is a
property of SameBoy's resampler, not of the DMG. The output module delays
DAC gain and mask changes by its own resampler's latency, whatever that is
(zero for a resampler with none), so gain and waveform stay aligned. The
core reports DAC changes at the clock they happen (D13). Decided: D27.

### D19. Tests SameBoy fails

- Gambatte's three (above) are registered `EXPECT fail`, with the reason
  in the list.
- docboy's eleven: `EXPECT fail` (D25).
- No other gate test fails on SameBoy.

### D20. The output module

A library outside `src/core`, portable C17 in integer arithmetic, with no
`malloc` and no clock: it consumes D13's changes and produces signed 16-bit
stereo at a rate the caller sets. Resampling, Pan Docs' high-pass filter
(charge factor per DMG clock, fixed point), the DAC fade and the DMG mixer
disconnect as SameBoy models them, and D18's delay. Its unit tests compare
the filter with Pan Docs' formula and check that its output does not depend
on how the core's run is split. Where it lives and its header: D28. It is
built after the channels match SameBoy (D22), so a channel difference never
hides behind it.

### D21. The bench

- `tools/sameboy-compare audio`: both cores run the same ROM from
  power-on, with the input script when one is given; gb-c through D13's
  callback, SameBoy through `update_sample_internal()`'s values and the
  registers, read with `GB_INTERNAL` as the phase 5 harness did. Each side
  records (clock, what, value); the first difference is reported with its
  clock and the last APU writes before it, and a hash of each stream is
  printed. A self-test on synthetic streams, as phase 1's comparator has.
- `gb-romtest` gains Gambatte's `outaudio` detector: over the last frame,
  whether the mix of D13 changes, with no filter (Gambatte's
  `runTestRom()`, 2 MiHz, raw).
- The PCM of both is written for listening (WAV) with the peak and RMS
  difference per frame printed, never a gate (decision 6).
- Commercial ROMs, local and `skipped` in CI, with their SHA-256 prefixes:
  Zelda Rev 2 `ed42628d5cd8c73a`, Donkey Kong Rev 1, Metroid II and Super
  Mario Land V1.1 (prefixes recorded when the list is written), at the
  frame counts of the table above.

### D22. Order of the work

One step per pull request, each with its code review:

1. Lists and bench: register the suites, `pending` until their step; D13's
   callback; `sameboy-compare audio` and its self-test; the `outaudio`
   detector; the post-boot APU dump (D15).
2. Registers and power: decode, read masks, `NR52` on/off, DMG length
   writes while off, wave RAM's power-on draw, the post-boot state. Mooneye
   `hwio`, Blargg `01-registers`, `11-regs_after_power`, docboy
   `boot_regs_audio*`.
3. Frame sequencer and length: DIV-APU and secondary events, extra length
   clocking. Blargg `02`, `03`, `08`; docboy `*_length_timer*`.
4. Pulse channels and envelope, with the zombie writes and PR #790's duty
   mechanisms: Gambatte CH1/CH2, SameSuite `div_write_trigger*`.
5. CH1 sweep: Blargg `04`–`07`, docboy `ch1_period_sweep_*`.
6. CH3: Blargg `09`, `10`, `12`, docboy `ch3_*`.
7. CH4 in SameBoy's domain: counter, LFSR, feedback latch, delayed start,
   live `NR43` writes, the synthetic `NR43`/`NR42` ROM (D16); Zelda's intro
   at the channel level.
8. Mix: `NR50`/`NR51` and the DAC mask through D13, the rest of
   Gambatte's `outaudio`, Blargg's combined ROM, `7-timing_effect` to
   10,000,000 instructions.
9. Output module (D20).
10. Closing: the four commercial ROMs, dossier review, held-out run.

### D23. CI time

docboy's ROMs stop at their result byte and Blargg's at `$A000`, so they
cost little. Gambatte's `outaudio` ROMs run 349 frames each with the boot
ROM (334 + 15, its runner), 89 of them: about 45 s each under QEMU and ASan
on the ARM job (`docs/research/phase-6.md`; PR #96 measured 1,424 frames at
about 185 s), about an hour of CPU. With D15 they run from the post-boot
state for 15 frames, as the boot ROM leaves the same state; the native
`asan-ubsan` job also runs them with the boot ROM to prove D15 on them.
Step 1 measures the ARM job and reports it before step 2.

### D24. Budget

`src/core/apu.c` within 2,500 lines (`AGENTS.md`). SameBoy's emulation
part, without the output stage and recording but with the CGB and AGB
branches, is about 1,800 lines (462-2293). The output module (`src/audio/`,
D28) is outside the core and has a row of its own in `AGENTS.md`: 600
lines, an estimate for the resampler, the high-pass filter, the DAC fade,
the mixer disconnect and D27's delay (SameBoy's output stage is about 450
lines in floating point); maintainer's decision at the review.

### D25. docboy's CH1 sweep ROMs that SameBoy fails (Q1)

Maintainer's decision (2026-12-07). The eleven `ch1_period_sweep_*` ROMs
SameBoy fails (above, "docboy's CH1 sweep ROMs") are registered `EXPECT
fail`, each with its family and edge in the list. CH1's sweep follows
SameBoy, so `tools/sameboy-compare audio` stays exact on CH1, as phase 7's
D20 did with docboy's latch ROMs. docboy's sweep model is not taken. If one
of them passes during development, gb-c has left SameBoy's model and the
change is analysed before the expectation is touched.

### D26. Super Mario Land with one Start press (Q2)

Maintainer's decision (2026-12-07). With no input Super Mario Land plays
only the boot chime and a silent title screen, so it would test nothing
but CH1's chime. Its comparison runs the phase 6 input script with Start
held for 10 frames from frame 700, which reaches world 1-1's music (a press
at frame 1,200, during the title screen's demo, does not), for 4,000
frames. The three other ROMs keep no input. Measured on SameBoy, by frame
3,000: 1,540,630 CH4 level changes, 230 `NR43` writes, 111 delayed starts.

### D27. The DAC delay is the resampler's latency (Q3)

Maintainer's decision (2026-12-07), as D18 proposes. SameBoy's fixed
half-kernel delay is not copied: the output module delays DAC gain and
enable-mask changes by the latency of its own resampler, so a DAC change
never reaches the speaker before or after the waveform it gates. Its unit
test feeds a DAC switching on together with a level change and checks that
both come out at the same output sample. The core reports every DAC change
at its real clock (D13) and holds no delay.

### D28. The output module is a library of its own (Q4)

Maintainer's decision (2026-12-07). The output module of D20 lives in
`src/audio/`, a library outside `src/core` and outside every frontend, as
the persistence layer will (`docs/research/persistence-layer.md`), with its
own header `include/gb/gb_audio.h`; `include/gb/gb.h` stays the core's one
public header (`AGENTS.md`, rule 8). It is built in phase 8 (D22, ninth
step) and tested in CI on every target without SDL, so the SDL3 frontend
(phase 9), libretro and the bsnes plugin (phase 22) and the tools share it.
It follows the core's portability rules (C17, no `malloc`, no clock, no
global state, endianness-independent). Its line budget gets a row of its
own in `AGENTS.md` at the dossier review (D24).

## Open questions (one at a time)

1. (Decided, D25.) docboy's eleven CH1 sweep failures.
2. (Decided, D26.) Super Mario Land needs Start.
3. (Decided, D27.) SameBoy's DAC delay.
4. (Decided, D28.) Where the output module lives.
5. (Resolved at closing, step 10.) With `STOP` and a channel playing,
   gb-c reported the changes after the wake-up 4 clocks later than
   SameBoy (independent review of PR #108, S4): the tool's clock for
   SameBoy, not the core. See "Step 10".

## ROM test lists

| List | Tests | Boot ROM | Detector | Notes |
|---|---|---|---|---|
| `blargg.cmake` | `dmg_sound` 12 singles + combined | yes | `memory-byte` `$A000`; combined `framebuffer` (SameBoy's image) | |
| `docboy.cmake` | `apu/*` 320 + `boot/boot_regs_audio`, `_off` | none (D15) | `memory-byte` `$FFF0` | 11 `EXPECT fail` (D25) |
| `gambatte.cmake` (new) | `sound/*dmg08*outaudio*` 89 | none (D15, D23); native also with | `outaudio` | 3 `EXPECT fail` (D19) |
| `same-suite.cmake` | `apu/div_write_trigger`, `_10` | yes | `mooneye-registers` | |
| `mooneye.cmake` | `bits/unused_hwio-GS`, `boot_hwio-dmgABCmgb` | yes | `mooneye-registers` | |
| `sameboy-compare` | `7-timing_effect` 10,000,000; synthetic `NR43`/`NR42` and CH3 retrigger ROMs; `dmg_sound` singles (`audio`) | | | |
| local | Zelda 6,500, Donkey Kong 4,000, Metroid II 8,000, Super Mario Land 4,000 with Start at frame 700 (D26) | yes | `sameboy-compare audio` | `skipped` in CI |
| held-out | Gambatte `sound/*dmg08*_out<hex>` with a DMG screen result | as Gambatte | `framebuffer` against Gambatte's digit patterns | disabled until closing |

The held-out count is fixed when the list is written: the roadmap says 50,
the notes "about 53"; the list takes every ROM whose name gives a DMG
screen result.

Written in D22's first step (measured on SameBoy ea667ad7,
`GB_MODEL_DMG_B`):

- Gambatte: 89 `outaudio` ROMs with a DMG result, two of them with a CGB
  `xout` result beside it (`ch1_init_reset_sweep_counter_timing_8`, `_11`);
  50 held-out `_out<hex>` ROMs. With this detector SameBoy passes 86 of the
  89 through the boot ROM; the three failures are D19's.
- docboy: 320 `apu/` ROMs, of which `tests/config/dmg.json` lists 307; the
  thirteen `ch1_period_sweep_delay*` and `*_while_off_delay*` ROMs have no
  entry but write the same result byte, and SameBoy passes them. SameBoy
  passes 311 of the 322 with the two `boot_regs_audio` ROMs; the eleven are
  D25's. Each writes its result at most 62 frames after the handoff, so the
  budget is 180 frames, not the 1,424 of the other docboy suites.
- Blargg: the singles write their result between frames 370 and 1,344 from
  power-on; the combined ROM matches SameBoy's image from about frame
  2,450, so it is judged at 2,700. `sameboy-compare audio` compares each
  single up to its result frame, rounded up to 50.
- SameSuite `div_write_trigger*` reach `LD B,B` at frames 396 and 397,
  Mooneye's two `hwio` ROMs at 345: 600 frames.
- Before the APU, the gate tests that pass already (Gambatte's
  `outaudio0` ROMs, Mooneye `unused_hwio-GS`, 39 docboy `ch3_read_wave*`
  ROMs that expect `$FF`) stay gate tests; the other 368 are pending,
  grouped by the D22 step that lands them (`tests/roms/pending.cmake`).
- CI (D23): the cross jobs skip Gambatte's `boot-variant` copies; the
  native jobs run them in every preset, not only `asan-ubsan`, since
  natively they take seconds, and the nightly run keeps them everywhere.

## Development log

### Step 2: registers and power

`src/core/apu.c` holds `$FF10`–`$FF3F` as SameBoy's `io_registers[]` do,
wave RAM included: reads OR in the read masks (`GB_apu_read()`), `NR52` is
built from the power bit and four channel flags, power-off clears
`NR10`–`NR51` and the flags and keeps wave RAM, and a DMG powered off
still takes `NR11`, `NR21`, `NR31` and `NR41`, minus the duty bits
(`GB_apu_write()`). Wave RAM is drawn after OAM (D14): bytes 0–14 only,
since SameBoy's loop (`Core/gb.c:1612`, `reset_ram()`, bound
`GB_IO_WAV_END - GB_IO_WAV_START`) stops one short and `$FF3F` keeps the 0
of `GB_reset()`'s memset (`:1715`). The committed dumps cannot show it: with
seed 0 a drawn byte 15 would be `$00` too. A unit test writes `$FF3F` and
checks that `gb_reset()` clears it. The
post-boot registers are the boot ROM's writes (`NR52 = $80`,
`NR11 = $80`, `NR12 = NR51 = $F3`, `NR50 = $77`, `NR13 = $C1`,
`NR14 = $87`), CH1 on (D15).

`NR52`'s flags need the two register-level edges that set and clear them:
a DAC turned off turns its channel off, and a trigger turns its channel on
when its DAC is on. The rest of each trigger, and everything else that
turns a channel off (length, sweep overflow, CH4's delayed start), comes
with its channel's step. While CH3 plays, wave RAM reads `$FF` and drops
writes: the DMG window on CH3's own fetch comes with CH3.

Passing: Blargg `01-registers`, docboy `boot_regs_audio` and `_off`,
Mooneye `boot_hwio-dmgABCmgb` (the chime's trigger turns CH1 on), the
post-boot dump's `$FF10`–`$FF3F` and the power-on wave RAM against
SameBoy. `11-regs after power` needs a trigger, the sweep and CH4's length
(its source, `set_test` 2–4) and moves to the fifth step. With channels
that only a DAC or `NR52` turns off, 91 docboy ROMs that read a flag where
the hardware still has the channel on, and sixteen CH3 ROMs that find wave
RAM as the bus pulled high leaves it, pass before their mechanism: they
leave the pending list and stay gate tests, as phase 3's `timer/div_write`
did. Seven of D25's eleven stop failing the same way until the sweep lands
and are not `EXPECT fail` until the fifth step (`tests/roms/docboy.cmake`).
Maintainer's decision (2026-12-07, D29).

`NR31` and `NR41` written while powered off cannot be observed yet (both
read `$FF`): the length step adds a unit test that powers off, writes them,
powers on and triggers with length enabled, and turns red if the DMG
exception is removed (independent review of PR #103, S1). Done in the third step.

`$FF10`–`$FF3F` in `src/core/apu.c`: 188 lines of 2,500. The bus row:
874 of 1,000.

### Step 3: frame sequencer and length

The DIV-APU event is the falling edge of counter bit 12 that
`gb_timer_set_counter()` already reports to the timer and the serial clock
(SameBoy `GB_set_internal_div_counter()`, `timing.c:283-287`), so a `DIV`
write and `STOP`'s reset step the sequencer on the same path (D12).
`gb_apu_div_event()` is `GB_apu_div_event()`'s divider and length part: the
divider counts the events, the first one skipped when the APU was turned on
with bit 12 set (`GB_apu_init()`), and odd steps clock each enabled length,
which stops its channel at 0. `NRx1` loads 64 − n (256 − n for `NR31`),
powered off too; turning the APU on keeps the four lengths (DMG,
`old_pulse_lengths`), turning it off clears them with the rest of the
state. An `NRx4` write reloads an empty length on a trigger and clocks it
once when it enables length on an odd step, reloading the maximum minus one
if a trigger empties it that way. The post-boot divider is SameBoy's `$11`
and CH1's length `$40` (D15).

Left to their steps: the secondary event (the rising edge of bit 12) only
arms the envelope, so it comes with the envelope (fourth step); the APU
cycle count and `lf_div` with the first channel that counts them (fourth
step); CH4's trigger reloads its length at once, and moves with its DMG
delayed start (seventh step): SameBoy writes `NR44` again six APU cycles
after the trigger (`GB_apu_run()`, `start_ch4`), so the reload and the
extra clock can fall on the other side of a DIV-APU event (independent
review of PR #105, S3). The `NR31`/`NR41` writes while off now have their
unit test (PR #103 review, S1). `test_post_boot` compares the divider, the
skip state and the four lengths with the committed SameBoy dumps' "APU"
lines, and a unit test checks that power-off clears the lengths (PR #105
review, S1, S2).

Passing: Blargg `02-len ctr`, `03-trigger`, `08-len ctr during power`,
docboy's `ch1_length_timer*`, the second rounds of the four
`change_length_timer` pairs and `ch1_turn_on_div_0F`, `_10`. SameSuite's
`div_write_trigger` and `_10`, grouped with the fourth step, check
`NR52`'s CH1 flag after `DIV` writes clock its length (their source) and
pass with this step; Blargg's `11-regs after power` passes before the sweep
lands. All three leave the pending list (D29). Gambatte's four
`ch2_init_reset_length_counter_timing` ROMs that expect sound need CH2's
output and move to the fourth step's group.

Mutations of `src/core/apu.c` (dev preset, phase 8 label): dropping the
DMG `NR31`/`NR41` writes while off, the extra clock, the lengths kept
through power-on, the trigger's maximum-minus-one or the post-boot divider
each turns tests red; dropping the skipped first event did not until a unit
test powered the APU on with bit 12 set.

`src/core/apu.c`: 301 lines of 2,500. The bus row: 874 of 1,000.

### Step 4: pulse channels and envelope

The APU now counts its cycles. Each counter step of 4 clocks owes it 2
APU cycles (SameBoy `timers_run()`, `timing.c:315-316`, after the
counter's own events), none while the CPU is stopped, and
`gb_apu_run()` spends what it owes lazily: before every APU write, before
the DIV-APU and secondary events, at `STOP`'s entry, and at the end of
`gb_step()` and `gb_run_frame()` (`GB_apu_run()`, 885-1160). `lf_div`
only changes on an odd count, which a single-speed DMG never owes: it is
1 after power-on and the boot ROM, 0 after power-off (D12). The secondary
event, the rising edge of counter bit 12 when there is no falling edge,
reloads the envelope countdowns and arms their steps
(`GB_apu_div_secondary_event()`, 799-822); the DIV-APU event counts the
unarmed ones down on its eighth step and ticks the armed ones.

The pulse channels follow `GB_apu_run()`'s square loop: a countdown of
`(period ^ $7FF) * 2 + 1` APU cycles per duty step, `6 - lf_div` after a
trigger from off and `4 - lf_div` while playing; a channel triggered from
off feeds nothing new until its first step; a period written on the cycle
of a step reloads that step's countdown (`just_reloaded`). PR #790's DMG
mechanisms come with them: the duty clock keeps running after the length
expires until the DAC is turned off (`square_clock_active`), and the duty
bit is latched at each step (`square_duty_output`). An `NRx2` write while
the channel plays takes SameBoy's DMG zombie variant, two passes of
`nrx2_glitch()` (old value to `$FF`, then `$FF` to the new one), with no
case of its own (D16). SameBoy's `NRx4` step-back hack (D17) is not
needed by any gate test so far and stays out.

Report clock (D13): a change inside a run is reported at the first clock
of the APU cycle that makes it, as `tools/sameboy-compare audio` labels
SameBoy's samples; a write's change at the write's clock. One run steps
both pulse channels in time order, so the callback still sees clocks in
order. `gb_reset()` and `gb_load_rom()` report the whole mix from clock 0.

Bench: `tools/sameboy-compare` gains a synthetic ROM, `apu-pulse`, which
triggers, retriggers and writes `NRx1`, `NRx3` and `NRx4` at every M-cycle
of a duty step on CH1 and CH2, restarts CH2 after its length expires, and
writes `NR22` while CH2 plays for 16 envelopes against 16 at three
delays, and across one 64 Hz period after pace 1 triggers, so some writes
land while the envelope's step is armed. `sameboy_audio_apu-pulse` finds
no difference in 780 frames (210,012 changes). Dropping the second glitch
pass, the duty latch, the duty clock after expiry, the shorter retrigger
delay, `just_reloaded`, the trigger's silence or the glitch's countdown
reload while armed each turns it red (the last one only since the
independent review of PR #108, S2). The write report shows the last
16 APU writes before a difference, from a ring of 4,096.

Passing: Gambatte's CH1 duty and position ROMs, CH2's envelope and length
ROMs (the four that waited for CH2 to sound) and four of CH1's
`init_reset_sweep_counter_timing` ROMs, whose sweep stays silent
(`1`, `7`, `8`, `9`); the step's pending group is empty.
`ch1_init_reset_sweep_counter_timing_4` expects sound that SameBoy's sweep
silences, so it passes now and is not `EXPECT fail` until the fifth step
(`gb_gambatte_until_sweep`, D29); `3`, `6`, `10`, `11` and `12` move to
the fifth step's group. `sameboy-compare audio` on Blargg `03-trigger` and
`08-len ctr during power` finds no difference; the other singles first
differ where a later step's mechanism acts: the sweep (`01`, `04`–`07`,
`11`), CH4 (`02`) and CH3 (`09`, `10`, `12`). Unit tests
(`test_apu_pulse`) check the first step after a trigger and a retrigger,
the duty waveforms, the envelope, a zombie write, the silent mix at
power-off and the callback's clock order. Without the secondary event,
Gambatte's CH2 envelope ROMs turn red.

Independent review of PR #108: turning the APU off after a DAC was
turned off left that channel's last level unreported, since a DAC that
is off holds its level, while SameBoy's `memset` clears `samples[]`; the
power-off now reports 0 for the four levels after clearing the state,
with a unit test that failed before (B1). `test_post_boot` compares the
pulse channels' and the envelope's fields, `lf_div`, `samples[]` and
PR #790's latches with the dump (S1); a unit test checks that
`gb_reset()` and `gb_load_rom()` report the mix again (S3). Open for the
closing review (S4): with `STOP` and a channel playing, gb-c reports the
changes after the wake-up 4 clocks later than SameBoy in the reviewer's
ROM, which may be the tool's clock in `STOP` rather than the core.

Left to their steps: `gb_apu_read()` is still `const` and runs nothing;
reading CH3's wave RAM while it plays needs the APU up to date (sixth
step). The sweep (fifth step) must also remove `gb_gambatte_until_sweep`;
CH4's envelope, the same unit, comes with CH4 (seventh step).

`src/core/apu.c`: 691 lines of 2,500.

### Step 5: CH1's sweep

CH1's sweep follows SameBoy's model (M4) with SameBoy's state: the pace
count, a delayed calculation whose timer (`1 + lf_div` 1 MiHz steps at a
tick, 2 or 3 at a trigger and one more from off) runs before the shift's
countdown, the shadow period and the addend, the trigger's hold of
`2 - lf_div` APU cycles, and the addend of the last calculation for the
negate lock (`sweep_calculation_done()`, 642-656;
`trigger_sweep_calculation()`, 658-684; `GB_apu_run()`, 979-1014; the
`NR14` trigger, 1995-2020; `NR10`, 1852-1869). A trigger with a shift
checks for overflow; every fourth DIV-APU step counts the pace and a tick
at 7 writes the new period and arms the next check; with shift 0 the
period stays and the check lands as soon as the timer ends; clearing
negate after a subtraction turns CH1 off, the old negate counting as set
on a DMG. An `NR10` write while a calculation waits takes SameBoy's DMG
single-speed glitch (`nr10_write_glitch()`, 1223-1291): with the shift at
0, the countdown paused, it steps once and lands at 1 or less; the other
cases are the CGB's double speed. SameBoy's sweep timer during a `DIV`
write (673-677, the line it calls a hack) is not needed by any gate test
and stays out (D17).

Two changes outside the sweep's own code. While a calculation or the
hold is pending, SameBoy runs the APU at every advance (898), so an
overflow silences the duty steps after it and not those before:
`gb_apu_run()` then runs in steps of 2 APU cycles, one counter step, and
`sameboy-compare audio` differs on Blargg `04`–`07` without it. And a
CPU read of `$FF10`–`$FF3F` runs the owed APU cycles first, as
`GB_apu_read()` does (1181), so `NR52` shows a calculation that landed
earlier in the same instruction (80 docboy sweep ROMs and the four
`sameboy_audio` singles turn red without it). `gb_apu_read()` itself stays `const`; `gb_peek()` reads the state as
the last run left it.

Passing: Blargg `04-sweep`, `05-sweep details`, `06-overflow on
trigger`, `07-len sweep period sync`, docboy's 104 sweep ROMs that waited
in `pending`, and Gambatte's `ch1_init_reset_sweep_counter_timing` `3`,
`6`, `10`, `11`, `12` (each with and without the boot ROM). D25's eleven
docboy ROMs and Gambatte's `timing_4` fail again as SameBoy does: the
temporary lists `gb_docboy_apu_until_sweep` and `gb_gambatte_until_sweep`
(D29) are removed and their `EXPECT fail` stands. `sameboy-compare audio`
finds no difference on `04`–`07`; `01` and `11` now first differ at
CH3's first level (sixth step), not at the sweep. Unit tests
(`test_apu_sweep`) check the overflow on trigger, a tick raising the
period, the overflow at a tick, the check with shift 0 and the negate
lock; `test_post_boot` compares the sweep's nine fields with the dump.

Each mechanism turns a gate test red when taken out: the hold (docboy
`change_period_nr14_during_recalc_step0_delay14285_round1`), the `NR10`
glitch (four `change_step_7_to_0_during_recalc` ROMs), the countdown's
pause at shift 0 (three more of them), the extra timer step from off
(16 docboy ROMs), the instant check at shift 0 (52 tests: Blargg `04`,
`05`, `07`, Gambatte's sweep counter ROMs, 33 docboy ROMs), the negate
lock (16: Blargg `05`, 13 docboy ROMs), a pace written at count 7
starting a calculation (four `change_pace_0_to_*`), the 2-cycle steps
(the four `sameboy_audio` singles) and the run before a read (84). The
docboy and Blargg coverage made a synthetic sweep ROM for `sameboy-compare
audio` unnecessary at this step.

Independent review of PR #110, no blocking findings. S1: random ROMs
writing NR10–NR14 match SameBoy over 3,000 frames, but one that also
writes `DIV` differs: a `DIV` write whose extra DIV-APU step lands on a
sweep tick after a trigger with `NR10` `$90` turns CH1 off at clock
40,724,100 on SameBoy and 40,724,104 on gb-c, SameBoy's timer of 1
during a `DIV` write (673-677) against gb-c's `1 + lf_div`. D17 keeps
it out while no gate test needs it; it is reachable by a game that
writes `DIV` while a sweep plays, so it is the first candidate if a
commercial ROM of the closing step differs after a `DIV` write. S2:
three SameBoy details have no test that turns red without them, and no
random ROM tells them apart: the hold's guard in `sweep_done()`, the
hold's `2 - lf_div`, and the glitch landing at 1 or less. They follow
SameBoy's base model, not a glitch variant (D16), and stay untested.
S3: the odd-count branch and `sweep_unshifted` with a running
countdown never act on a single-speed DMG; they are kept for the CGB
(phase 18) and the comment says so. S4: a countdown paused by
`NR10`'s shift cleared mid-calculation kept the 2-cycle steps until
the next trigger (13 % slower in the reviewer's measure); the steps
now run only while the sweep can change (`sweep_busy()`), which gives
the same result.

`src/core/apu.c`: 901 lines of 2,500; `src/core/bus.c`: 879 of 1,000.

### Step 6: CH3

CH3 follows SameBoy's model (M7) with its state (`wave_channel`): the
period, the countdown, the sample index, the sample buffer, NR32's
shift, `wave_form_just_read`, `pulsed` and `bugged_read_countdown`. A
read reloads the period, steps the index and reads the byte holding the
sample, whose nibble, shifted by NR32, feeds the DAC (`GB_apu_run()`,
1060-1080; `update_wave_sample()`, 484-496); CH3 steps in the same time
order as the pulse channels, so the callback stays in clock order. The
trigger keeps the sample buffer, feeds its high nibble at once, and
reads 3 APU cycles after a period (2082-2133). While CH3 plays, the CPU
reaches wave RAM only when the last run ended on a read, and then the
byte CH3 read (1209-1218, 1790-1796); the bus already runs the APU
before a read of `$FF10`-`$FF3F` (fifth step) and a write runs it
itself, so `gb_apu_read()` stays `const`. The run ends where SameBoy's
last run before the access ends, so `wave_form_just_read` is the same
however gb-c cuts its runs.

Three DMG-only mechanisms, each SameBoy's: the retrigger corruption,
DMG-B's majority variant from PR #790 (2084-2117; D16); `NR30` turning a
playing CH3 off, which reads the byte the CPU's `PC` selects if a read was
due and the byte `$FF1A` selects if one had just landed (2045-2061); and,
after the length runs out with the DAC on, reads against the wave bus
pulled high (PR #790, `read_wave_sample_bus()`, 873-883). A read on a
run's last cycle, or due on the next, lands at the next run
(`bugged_read_countdown`, 944-956, 1081-1099): while the bus is still
pulled high it reads `$FF`; after a write that ends it (a retrigger,
`NR30` off) it reads the byte of wave RAM the last write's address
selects, SameBoy's `address_bus` at that point, since SameBoy's next run
comes at the next memory access, before the bus takes its address. gb-c
keeps that nibble in the APU (`wave.bus`) rather than a CPU address
bus. An `NR33` write reloads a countdown a read has just reloaded
(2074-2077). The late read cuts gb-c's run at its cycle, so the level it
feeds is reported after the pulse steps before it. Unlike the sweep, CH3
needs no 2-cycle steps: SameBoy forces runs while CH3 is triggered (897),
but what they decide depends only on where the last one ends.

Passing: Blargg `09-wave read while on`, `10-wave trigger while on`,
`12-wave write while on`, and docboy's 33 CH3 ROMs that waited in
`pending`. Blargg's combined ROM, listed with the eighth step, now
matches SameBoy's image too, CH4's length being enough for it; it
leaves the list and stays a gate test (D29), so `pending.cmake` is
empty. `sameboy-compare audio` finds no difference on the singles `01`,
`09`, `10`, `11` and `12`; `02` still differs at CH4 (seventh step). A
synthetic ROM, `apu-wave`, runs a retrigger, a wave RAM read fed into
`NR32`, a wave RAM write, `NR30` off and on before a retrigger, and,
after the length ran out, an `NR33` write and a retrigger, each at every
M-cycle of 24 after a trigger, for reads every 1, 2 and 7 APU cycles:
no difference in 450 frames. Unit tests (`test_apu_wave`) check the
order of the samples, `NR32`'s shift, the read and write window, the
corruption's shape, the length of 256 and the bus pulled high after
expiry; `test_post_boot` compares CH3's fields with the dump.

Each mechanism turns a gate test red when taken out: the corruption
(docboy `ch3_corrupt_wave_*`, Blargg `10`, `apu-wave`), the majority
over a plain block copy, the trigger's read of byte 0 when due, `NR32`'s
update of a playing CH3, both `NR30` cases, the `NR33` reload, the reads
against the high bus, the late read and its address (`apu-wave`), the
read window (Blargg `09`, docboy `ch3_read_wave_*` and
`ch3_retrigger_read_wave_*`) and the write window (Blargg
`12`, docboy `ch3_write_wave_*`).

Independent review of PR #111, no blocking findings (29 mutations, 31
random ROMs through `sameboy-compare audio --rom`). S1: with period
`$7FF` and CH3 off but triggered with its DAC on (after its length ran
out, or triggered with the DAC off and the DAC then turned on), the
countdown is 0 after every read, so every run leaves a late read due on
its next run's second cycle. SameBoy's result then depends on how it
cuts its runs: `sameboy-compare` renders one sample per APU cycle, so
SameBoy runs one cycle at a time, the late read is reloaded before it
lands and the buffer keeps the last byte read while CH3 played; at 48 kHz
its runs are 2 cycles, the late read lands and the buffer is `$FF`, as
in gb-c. The reviewer's random ROMs differ there and only there (6 of
31; none without `NR33` `$FF`). The sentence above ("what they decide
depends only on where the last one ends") does not hold for SameBoy in
that case; gb-c follows SameBoy at its usual rates, and a difference
`sameboy-compare audio` reports with CH3 at period `$7FF` on the high bus
is the bench's, not gb-c's (harness: `/mnt/project-files/pr111-review/`,
`sb.c`, `gbc.c`). Period `$7FF` is an ultrasonic note, so no commercial
ROM of the gate is expected to reach it. S2: the late read's countdown
stepping by a shorter run is only reached with odd counts, the CGB's
double speed; the code says so. S3: a unit test now puts the high bus's
first read inside a run, which fills the buffer with `$FF` without the
late read (it turns red without it). S4: a unit test checks that the
callback's clocks never go back with a late read and CH1 stepping; on a
single-speed DMG both fall on the second APU cycle of a counter step, so
their order within a run shows in no clock and the reviewer's mutation
that swaps it cannot turn red. While checking it, a late read due on a
run's first cycle cut a 1-cycle run, which flips `lf_div` for the rest
of it; it now lands before the channels without cutting.

`src/core/apu.c`: 1,108 lines of 2,500.

### Step 7: CH4

CH4 follows SameBoy's model (M8) with SameBoy's state (`noise_channel`
and the `noise_*` flags of `GB_apu_t`, now `gb_apu_noise`). Its envelope
is the pulse channels' unit: the envelope fields moved into a shared
`gb_apu_envelope`, so the DIV-APU countdown, the step, the secondary
event's reload and the DMG `NRx2` zombie writes (`nrx2_glitch()`,
555-569) act on CH4 as on CH1 and CH2 (`tick_noise_envelope()`,
615-639; `GB_apu_div_event()`, 722-748; `GB_apu_div_secondary_event()`,
812-821; `NR42`, 2184-2192). A step of CH4's envelope feeds the LFSR's
bit 0 as it is, an `NR42` write the sample its last shift latched, as
SameBoy does.

The counter (`GB_apu_run()`, 1100-1146) is a 14-bit count stepped every
`NR43` divisor × 4 APU cycles (2 for divisor 0), from a countdown that a
run starting at 0 loads. It runs from a trigger while the DAC is on
(`noise_counter_active`), and on a DMG in the background past length
expiry until the DAC or the APU is turned off (PR #790). The bit
`NR43`'s shift selects clocks the LFSR on its rising edge and, on a DMG,
latches the feedback on its falling edge ("JOTO", `clock_lfsr()`,
865-871, PR #790); shifts 14 and 15 select a bit the counter never sets.
The LFSR (`shift_lfsr_with_feedback()`, 840-856) takes the latch into bit
14, and bit 6 in the 7-bit mode. A run that ends on a counter step leaves
`countdown_reloaded` set, as the pulse channels' `just_reloaded`.
`run_channels()` steps CH4's counter with the other three channels in
time order.

The trigger (`NR44`, 2233-2277): on a DMG whose CH4 alignment, the 2 MiHz
cycles counted since power-on mod 4, is not 0, it is held back 6 APU
cycles (`dmg_delayed_start`), and `gb_apu_run()` cuts its run where the
6 cycles end and writes `NR44` again with its trigger bit, as SameBoy's
run does (960-973, 1157-1159); the trigger's length reload moves with it
(the step 3 note). Then `prepare_noise_start()` (1293-1430) sets the
counter's first countdown from the divisor, the counter's state and the
background counting. A single-speed DMG counts APU cycles in pairs and
starts CH4 only on an alignment of 0 mod 4, so SameBoy's branches for an
odd alignment, an alignment of 2, a countdown of 1 and double speed are
the CGB's and are left out (phase 18); the comment says so.

The `NR43` write (2196-2231, `nr43_write()` 1441-1775) is SameBoy's
fixed DMG variant (D16): just after a counter step the countdown reloads
from the new divisor and the alignment, and a rising selection that fell
across the previous count clocks the LFSR; then the write passes through
`$FF`, and each pass moves the selected bit through an intermediate
selection, the old value with the new bit 7, whose edges latch the
feedback or clock the LFSR, with SameBoy's two "step twice" cases for low
shifts. SameBoy's categories 1 and 2 for the CGB-D and CGB-E, and the
AGB's, are left out. `NR42` turning the DAC off stops CH4 and its
counter (and its background counting), taking a step due within 2 cycles
(2164-2183).

Passing: `sameboy-compare audio` finds no difference on Blargg's `02`,
the last single, which leaves `gb_sc_audio_pending` (now empty).
`test_post_boot` compares CH4's 19 fields with the dump (alignment `$C6`
and the envelope countdown 6 at the handoff). A synthetic ROM,
`apu-noise`, runs retriggers 0-7 M-cycles after a trigger from both
alignments; `NR43` written at each of 16 M-cycles after a trigger for
the 132 ordered pairs of 12 values, then `NR43` `$00` so the LFSR's state
shows; `NR42` at each of 8 M-cycles for the 110 pairs of 11 values, then
a retrigger; retriggers at each of 24 M-cycles with the DAC on and off;
length 1 with each trigger; then, at a slow `NR43`, a trigger with the
envelope locked at 0 and at 15, a retrigger whose sample may be 1
followed by an `NR42` write before the LFSR's first shift, and a length-0
retrigger swept over 16 M-cycles across a DIV-APU length step: no
difference in 700 frames (81,634 changes). Unit tests (`test_apu_noise`) check the 15-bit and 7-bit
sequences against Pan Docs' XNOR LFSR, shifts 14 and 15, the DAC, the
delayed start, the envelope and the length.

Each mechanism turns a gate test red when taken out (24 mutations, each
against `apu-noise` and Blargg `02`): the trigger's envelope unlock, the
sample the trigger clears, the length reload at the delayed start (the
last three added after the independent review), the `NR43` glitch as a whole, its
`$FF` pass, the intermediate selection's feedback latch after the write,
the OR with the previous count, the narrow clock of a rising selection,
both "step twice" cases, the reload's rising step across the previous
count, the countdown reload just after a step, the `NR42` zombie writes,
the delayed start (also Blargg `02`), the feedback latch, the divisor-0
retrigger's countdown of 38, the divisor-1 retrigger's step and its two
countdown corrections, the background counter stopped by `NR42` (also
Blargg `02`), its three countdown corrections, and the step `NR42` takes
when it turns the DAC off. docboy's two
`ch4_change_length_timer_apu_off` ROMs passed before and still pass.
Some code mirrors SameBoy but is dead or equivalent on a DMG (the
`did_step` set at a start, the `active` guards on the counter's edges,
the envelope feeding the LFSR's bit 0, the countdown load before
counting); it carries a comment saying so.

`src/core/apu.c`: 1,499 lines of 2,500.

### Step 8: the mix and the external data bus

The mix needed no new code: D13's callback has reported `NR50`, `NR51`
and the DAC mask with their clocks since the first step, and
`sameboy-compare audio` compares them with SameBoy's on every audio test.
Gambatte's 89 `outaudio` ROMs and Blargg's combined ROM already pass
(steps 4 to 7). A synthetic ROM, `apu-mix`, locks the mix down: with the
four channels playing, `NR51` and then `NR50` written with each of their
256 values, 20 to 26 M-cycles apart; each channel's DAC turned off and on
and the channel retriggered, at four spacings; and four power cycles with
`NR50` and `NR51` set, both written while the APU is off (ignored) and
again after it is on. No difference in 360 frames (69,122 changes in 500).
Five mutations turn it red: `NR50` reported without its VIN bits, `NR51`
with a bit forced, CH3's DAC always on, `NR50`/`NR51` writable while off,
and an `NR51` write left unreported (the last one at the boot ROM's own
`NR51` write, so every audio comparison sees it).

`7-timing_effect` (phase 6, D8) could not reach its 10,000,000
instructions for two reasons, neither the APU's. From the `$0100`
handoff, its runaway code pops `$8010` at entry 6,832,542 and reads the
boot ROM's logo, which gb-c's post-boot path does not draw (phase 4, D9):
VRAM, WRAM and HRAM are otherwise equal on both cores up to there. From
power-on, with the boot ROM on both, everything matches up to entry
9,111,755, a `POP DE` from `$A000` with the MBC1's RAM disabled: SameBoy
gives E `$D1`, the `POP` opcode its own fetch left on the external bus,
and D `$FF`, the bus having decayed; gb-c read `$FF` for both (phase 7,
D24). The maintainer chose to model SameBoy's bus (D30, 2026-12-08; phase 7's
D24, reopened):

- ROM, cartridge RAM, WRAM and, on a DMG, OAM are on the external bus;
  VRAM has its own, and I/O and HRAM are inside the SoC (`bus_for_addr()`,
  `Core/memory.c:15-27`, and `addr < $FF00`).
- Every CPU read something answers, and every CPU write, leaves its value
  on it (`GB_read_memory()`, 805-818; `GB_write_memory()`, 1828-1832,
  before any lock or conflict); the OAM bug's `$FF` reads too.
- A read nothing answers returns that value and leaves it be: disabled or
  absent cartridge RAM, MBC2's disabled RAM and the MBC3's clock
  selectors `$0D`-`$0F` (`read_mbc_ram()`, 396-433). Each mapper says
  where its RAM answers (`gb_mbcN_ram_drives()`), `gb_cart_drives()`
  dispatches. ROM+RAM's RAM always answers (phase 7, D23).
- The value decays to `$FF` 12 of SameBoy's 8 MiHz ticks, 6 clocks, after
  it was driven (`GB_advance_cycles()`, `Core/timing.c:543-551`, after its
  `cycles <<= 1`): the next M-cycle still sees it, the one after does not.
- The OAM DMA's reads drive it and, where nothing answers, read it, as
  SameBoy's go through `GB_read_memory()` too (`GB_dma_run()`,
  1899-1906). SameBoy decays the bus at the start of
  `GB_advance_cycles()`, before `GB_dma_run()` (`timing.c:543-558`), so a
  DMA read sees and drives the bus as it stands at the end of the time
  being run, the next access, not at its own 2-clock phase: a byte the
  DMA copied is still on the bus one M-cycle later than a CPU's would be.
  This came from the independent review (B1): with the DMA left out, a
  read of `$A000` right after a transfer from ROM gave `$FF` where SameBoy
  gives the last byte copied.

`test_ext_bus` checks each point but the DMA's (7 cases, red before);
the DMA's is the synthetic ROM `dma-bus` (`tools/sameboy-compare/
dma_rom.h`), compared with SameBoy instruction by instruction: during and
after a transfer from ROM, WRAM, `$A0` with no RAM and VRAM, swept one
M-cycle at a time, it writes WRAM (which drives the bus even when the DMA
takes the write) and reads `$A000` twice, then sums OAM. It was red before
(entry 248,899) and turns red if the DMA stops driving the bus, reads
`$FF` from it, drives it from VRAM or stamps it 4 clocks early. With it,
`7-timing_effect` runs from power-on with the boot ROM: the boot ROM takes
2,205,106 entries, and 12,205,200 entries, 10,000,000 past the handoff,
show no divergence. Mooneye's `bits_ramg` and the phase 7 MBC tests still
pass.

`src/core/apu.c`: 1,499 lines of 2,500 (unchanged); `src/core/bus.c`: 942
of 1,000; cartridge and mappers: 880 of 1,000.

### Step 9: the output module

`src/audio/audio.c` with `include/gb/gb_audio.h` (D20, D28): a library of
its own, `gb::audio`, built and tested on every CI target with the core's
rules (C17, integer arithmetic, no `malloc`, no clock, no global state).
The caller allocates `gb_audio_t`, feeds it every change of
`gb_callbacks.audio` with `gb_audio_change()`, calls `gb_audio_advance()`
with `gb_clock_count()` after each run of the core, and gets signed 16-bit
stereo samples through a callback at the rate it chose (1,000 Hz to half
the clock rate). Its stages, in order:

- The mix, as SameBoy's `update_sample_internal()`: a DAC maps level `v`
  to `15 - 2v`, `NR51` routes it to each side and that side's `NR50`
  volume + 1 scales it, times SameBoy's `CH_STEP` (34, `Core/apu.h`), so
  four channels at full volume stay inside 16 bits.
- Each DAC's fade, as SameBoy's `render()`: the charge rises while the DAC
  is on and falls while it is off by 20,000 per second
  (`DAC_ATTACK_SPEED`, `DAC_DECAY_SPEED`), and the gain is `smooth(x) =
  3x^2 - 2x^3` of it, read once per output sample at the sample's end.
  The level a DAC holds while off comes from the core (D13).
- Resampling by area (D31, the maintainer's choice over SameBoy's
  band-limited synthesis): each output sample is the exact mean of the
  mix over its share of clocks. Time is counted in units of 1 / (clock
  rate x sample rate) of a second, so a clock and a sample are both whole
  numbers of units and nothing is rounded between calls: the samples do
  not depend on how `gb_audio_change()` and `gb_audio_advance()` calls are
  split. The resampler has no latency, so D27's DAC delay is zero: a DAC
  change and the level change it gates fall in the same output sample.
- Pan Docs' high-pass filter ("Audio Details", "Mixer"): `out = in -
  capacitor; capacitor = in - out x charge`, with `charge = 0.999958 ^
  (4194304 / rate)`, computed once as `exp(-y)` by its series in fixed
  point from `-ln(0.999958) x 4194304` (D5: no floating point). It can be
  turned off, as SameBoy's `GB_HIGHPASS_OFF`.
- The DMG mixer disconnect (SameBoy `render()`, PR #790; Pan Docs'
  `high_pass()` with no DAC enabled): while every DAC is off the output is
  silence and the capacitor is held. Its other half is the reconnect
  (SameBoy `GB_apu_write()`, `reconnect_dac`, the same PR): an `NRx2` or
  `NR30` write that turns a DAC on while every DAC is off sets the DACs on
  after it to full charge, since an attack from 0 against the held
  capacitor would be a false negative pulse. The module does it when the
  DAC mask leaves 0, which only those writes do (`NR52`'s power-on turns
  no DAC on). Found by the independent review (B1): with an attack from 0
  the first samples after a reconnect were -2,577 where SameBoy gives 3.

`gb_audio_reset()` must be called before `gb_reset()` and
`gb_load_rom()`, with clock 0: those report the post-boot values at once,
at clock 0, and the core reports only changes afterwards, so a reset after
them would lose `NR50`, `NR51` and CH1's DAC for good (review, S1). Both
headers say so, and `test_audio` resets mid-session in that order.

The module is 32 samples at 48 kHz ahead of SameBoy's output on every
change: SameBoy's band-limited synthesis delays its output by half its
kernel, and D27 drops that delay. The closing step's PCM comparison aligns
the two streams before measuring (review, S4).

Left out, as SameBoy's own resampler artefacts or as decided: the
band-limited synthesis and its silence heuristic, the half-kernel DAC
delay (D27), SameBoy's gain rounded to whole steps of `CH_STEP`, the
interference (decision 10) and the per-channel mute (phase 9, decision 1).

`test_audio` checks the mix (levels, routing, both volumes, two channels),
the resampling by area (a change a quarter into a sample), the DAC fade
on and off against SameBoy's curve computed in floating point (within 1),
with another DAC on; the reconnect (full level at once with the filter off,
no pulse with it on); a reset mid-sample forgetting every value, the
charge, the phase, the area and the capacitor; turning the filter off and
on emptying the capacitor;
silence with every DAC off, D27 (a DAC and its level at one clock, in
either order, start sounding in the sample that holds that clock), the
filter against Pan Docs' formula in floating point on a pseudo-random
stream of 2,000 changes with disconnects (within 1), the samples being
identical when the module advances only at the end, at every change, or
at every change and halfway between, and, fed by the core through
`gb_callbacks.audio`, a CH2 tone giving the same samples whether the
module advances after every instruction or after every frame, and again
after a reset. Twenty-five mutations of the module turn it red (the
disconnect, the capacitor held while disconnected, the reconnect, the
fade's curve and speed, the charge factor off by 1%, the DAC's mapping, the
routing and volume bits, `CH_STEP`, the area weighting, the filter's
charge, each statement of `gb_audio_reset()` and the capacitor emptied by
`gb_audio_set_highpass()`). Two survive as equivalent: the levels' `& $0F`
and `clamp16()`, guards no input from the core reaches.

The PCM of both cores for listening (D21) is written with the closing
step's commercial ROMs, where it is listened to: SameBoy's side needs a
second run at a host rate, since the comparison runs it at one sample per
APU cycle.

`src/audio/audio.c`: 242 lines and `include/gb/gb_audio.h`: 105, 347 of
600; `src/core/apu.c` unchanged at 1,499 of 2,500.

### Step 10: closing

**Open question 5, `STOP`.** The 4 clocks were the tool's. SameBoy counts
its samples in `timers_run()`, one 4-clock step per turn of its DIV state
machine and, while stopped, one per call (`Core/timing.c:297-317`), and
`sameboy-compare audio` labels SameBoy's changes with that count.
Entering `STOP` with IME clear sets the machine 4 clocks behind, the
CPU-side `DIV` reset held (`enter_stop_mode()`, `div_cycles = -4`,
`Core/sm83_cpu.c:357-362`), and it pays them back after the wake-up: `DIV`,
the APU and the sample count stand still for those 4 clocks while time
goes on. gb-c holds `DIV` and the APU the same 4 clocks (phase 6,
`src/core/timer.c`, `held`) and reports at the real clock. Measured on the
review's ROM: SameBoy's sample count falls exactly 4 clocks behind its own
clock after such a `STOP`, and not after one entered with IME set, where
the two cores already agreed. The tool now adds the debt, read from
`div_cycles` while stopped, to the labels after the wake-up
(`sameboy_side.c`, `on_sample()`). A synthetic ROM, `apu-stop`, plays CH2
and CH4 through a `STOP` entered with IME clear and one with IME set, each
ended by a press, then retriggers CH2 and writes `NR43`: no difference in
360 frames; 4 clocks without the tool's fix; red if gb-c holds the APU 4
clocks after both `STOP`s or after neither.

**PCM for listening (D21).** `sameboy-compare audio --output PREFIX` runs
both cores again from power-on for the same frames and writes
`PREFIX-gb-c.wav`, from the output module, and `PREFIX-sameboy.wav`, from
SameBoy's own resampler, both at 48 kHz with the high-pass filter on and
SameBoy's interference off (decision 10). SameBoy's band-limited synthesis
is late by half its kernel (D27); the lag that brings the streams closest
is measured rather than assumed, searched within 64 samples over the
loudest second of gb-c's stream, and the peak and RMS of the difference
are written per frame to `PREFIX-diff.csv`. They are measured, never
judged (decision 6): two resamplers never give the same samples, and a
square wave's edges alone make the peak large. The search first started
at the first sample that is not silent, which with the boot ROM is the
DAC's pop at frame 3 followed by silence, and gave 33 on every ROM; wherever
there is sound 32 fits about six times better, as the review of PR #114
counted (independent review of PR #115, B1). On Blargg's `03-trigger` the
lag is 32 samples and the difference's RMS over 700 frames is 167 on a
full scale of 32,767. `pcm.c` (buffers, the WAV writer byte by byte, the
lag search and the measure) is unit-tested on synthetic streams, one of
them a pop, a silence and then the sound.

**The commercial ROMs** are registered as local audio comparisons from
power-on (`sameboy_audio_zelda`, `_donkey_kong`, `_metroid_ii`,
`_super_mario_land`), named by their SHA-256 and skipped without
`GB_LOCAL_ROMS` (`AGENTS.md`, rule 10). Super Mario Land's Start press
(D26) is a script, `tests/sameboy-compare/scripts/super-mario-land.txt`,
in clocks from the handoff. Results: "Commercial ROMs" below.

## Held-out run

Run on 2026-12-09, at closing, with `GB_RUN_HELD_OUT=ON` (`asan-ubsan`,
GCC, SameBoy `ea667ad7` on, official boot ROM): Gambatte's 50 `sound/`
ROMs with a DMG hexadecimal result (`*_out<hex>`), 349 frames with the
boot ROM, judged on the last complete frame against Gambatte's digits.

**49 of 50 pass on the first run**, with no change to the core; nothing
was debugged. The one failure, `ch2_late_reset_nr52_2b` (expects `0`),
fails as SameBoy fails it: `sameboy-compare` finds no difference in its
audio stream (3,100 changes) or its 349 frames, and no divergence in
5,000,000 instructions from power-on, so SameBoy shows the same digit.
The ROM (Gambatte's `test/hwtests/sound/
ch2_late_reset_nr52_2b_dmg08_cgb04c_out0.asm`) writes `DIV`, turns the APU
off and on, triggers CH2 with a length of 3 and reads `NR52` where the
length runs out; its neighbour `2a` turns the APU on one M-cycle earlier
and expects `2`, and passes. A one-cycle edge of the length clock after
`NR52` is turned on, measured on a DMG-CPU-08 of unknown revision
(`AGENTS.md`: such failures are compared with SameBoy first). Kept
`EXPECT fail`, as SameBoy fails it (maintainer's decision, D32). The
held-out tests of earlier phases, which run as gate tests, pass in the
same run.

## Commercial ROMs (D21, D26)

On the maintainer's machine, 2026-12-09 (`asan-ubsan`, Apple Clang,
SameBoy `ea667ad7`), from power-on with the boot ROM. **No difference in
any of the four**, every change of every channel's level, `NR50`, `NR51`
and the DAC mask equal at its clock:

| ROM | Frames | Input | Changes | Hash (both) |
|---|---|---|---|---|
| Zelda: Link's Awakening (Rev 2) | 6,500 | none | 1,016,709 | `C633CA7D71C2723C` |
| Donkey Kong (Rev 1) | 4,000 | none | 1,296,627 | `D11E55D6FE43EAFA` |
| Metroid II | 8,000 | none | 629,397 | `D92B48A7E2FFF3CE` |
| Super Mario Land (V1.1) | 4,000 | Start, frame 700 (D26) | 2,457,968 | `3E99E1858971A4E0` |

Zelda's count and hash are the ones step 7 measured on CH4 alone. The
frame comparisons of phases 6 and 7 (Alleyway, F-1 Race, Pokémon Gold,
Pokémon Pinball) still show no differing frame in the same run.

The PCM for listening (D21), 48 kHz, written with `--output`: both cores
give the same number of samples, and SameBoy's is 32 samples behind on
all four. The difference after aligning, measured and not judged
(decision 6):

| ROM | Samples | Peak | RMS |
|---|---|---|---|
| Zelda | 5,217,850 | 4,488 | 257 |
| Donkey Kong | 3,213,141 | 9,800 | 386 |
| Metroid II | 6,428,350 | 7,080 | 346 |
| Super Mario Land | 3,213,287 | 5,225 | 317 |

The peaks are the edges of square waves, where a band-limited synthesis
and an exact mean over the sample differ most; the RMS stays near 1% of
full scale. The streams the two resamplers are fed are equal, as the
table above shows, so what remains is the resampler's (D31). A first
measure aligned on the power-on pop at 33 samples and gave about twice
these figures (review of PR #115, B1; "Step 10"). The WAV files stay on
the maintainer's machine, never in the repository (`AGENTS.md`, rule 10).

## Closing review

Every mechanism in this dossier against the code, 2026-12-09:

| Mechanism | Where | State |
|---|---|---|
| M1, APU clock and DIV-APU | `src/core/apu.c` (`gb_apu_run()`, `gb_apu_div_event()`, `gb_apu_div_secondary_event()`), `src/core/timer.c` | 2 MiHz APU cycles with `lf_div` and CH4's `alignment` from the system counter, the falling and rising edges of bit 12, the skipped first event at power-on, the APU still in `STOP` (D12) |
| M2, `NR52` and reads | `apu.c` (`power_on()`, `clear_state()`, `gb_apu_read()`) | power-off clears all but wave RAM and the DMG lengths, DMG length writes while off, the read masks, `NR52` from the active flags (D29) |
| M3, pulse channels | `apu.c` (`step_square()`, `trigger_square()`, `write_period()`) | the reload keeping the low bits, the trigger delay, PR #790's running duty clock and duty latch; the `NRx4` step-back hack out (D17) |
| M4, CH1 sweep | `apu.c` (`start_sweep()`, `run_sweep()`, `sweep_done()`, `nr10_glitch()`) | SameBoy's delayed calculation, the restart hold, the negate lock, the DMG `NR10` glitch; the `DIV`-write timer hack out (D17); docboy's eleven `EXPECT fail` (D25) |
| M5, lengths | `apu.c` (`clock_length()`, `write_length_enable()`) | odd steps, extra length clocking, the trigger's reload |
| M6, envelope and zombie writes | `apu.c` (`set_envelope_clock()`, `tick_envelope()`, `nrx2_glitch()`) | the two-half tick, the lock, SameBoy's DMG two-pass variant (D16) |
| M7, CH3 | `apu.c` (`step_wave()`, `trigger_wave()`, `corrupt_wave_ram()`, `run_wave_bus()`, `land_bugged_read()`) | the sample buffer, the DMG access window, the bus pulled high, DMG-B's majority corruption (D16) |
| M8, CH4 | `apu.c` (`step_noise()`, `clock_lfsr()`, `prepare_noise()`, `start_noise()`, `nr43_glitch()`) | the 14-bit counter, shifts 14 and 15, the JOTO latch, the DMG delayed start, SameBoy's live `NR43` variant (D16) |
| M9, DACs and mix | `apu.c` (`report()`, `report_mix()`), `gb_callbacks.audio` | every level, `NR50`, `NR51` and the DAC mask with its clock, integer, the channels apart until the mix (D13) |
| M10, post-boot state | `apu.c` (`gb_apu_reset()`) | SameBoy's state at `$0100`, checked field by field against the dump (D15) |
| M11, output stage | `src/audio/audio.c` | outside the core: the mix, the DAC fade, resampling by area with no latency, so no DAC delay (D27, D31), Pan Docs' filter in fixed point, the mixer's disconnect and reconnect (D20, D28) |
| Bus (D30) | `src/core/bus.c`, `dma.c`, the mappers | SameBoy's external data bus for CPU accesses and OAM DMA reads, decaying after 6 clocks |

The gate, criterion by criterion:

| Criterion | State |
|---|---|
| Blargg `dmg_sound`: twelve singles and the combined ROM | pass (steps 4 to 8) |
| docboy `apu/*` and `boot_regs_audio*` | pass, the eleven of D25 `EXPECT fail` |
| Gambatte `outaudio` (89) | pass, the three of D19 `EXPECT fail` |
| SameSuite `div_write_trigger*`, Mooneye `unused_hwio-GS`, `boot_hwio-dmgABCmgb` | pass |
| `7-timing_effect`, 10,000,000 instructions | no divergence from power-on (step 8, D30) |
| `sameboy-compare audio` on the singles and the `NR43`/`NR42` ROM | no difference (steps 4 to 8; `apu-noise`, D16) |
| The four commercial ROMs | above |
| Unit tests per mechanism and for the output module | `test_apu`, `test_audio`, `test_ext_bus`, `test_post_boot` |
| Dossier review | this section |
| Held-out | 49 of 50, one `EXPECT fail` as SameBoy (D32) |
| Line budgets | below |

Open questions and loose ends, each resolved or deferred:

- Q1–Q4: decided (D25–D28); Q5: the tool's clock, fixed (step 10).
- SameBoy's two APU hacks (D17): neither is needed by a gate test, so
  neither is in gb-c and `docs/HACKS.md` gains nothing. The sweep timer
  during a `DIV` write is reachable by a game that writes `DIV` while a
  sweep plays (review of PR #110, S1); none of the four commercial ROMs
  differs because of it.
- The external data bus (D30) copies SameBoy's model, which SameBoy
  itself calls naïve: the value decays after 12 of its 8 MiHz ticks. No
  hardware test pins the decay time, and gb-c has none either; it stays
  SameBoy's until a hardware capture or a ROM tells otherwise.
- Hardware revisions: Gambatte's references are a DMG-CPU-08 of unknown
  revision; its four misses (D19, D32) are all ones SameBoy shares.
- The per-channel mute and the debug layers: phase 9 (decision 1); the
  channels stay apart up to the mix for it.
- The CGB APU (`PCM12`/`PCM34`, wave RAM access, double speed): phase 18.

## Amendments to the roadmap (made with this dossier)

- Commercial ROMs: Super Mario Land with one Start press at frame 700
  (D26): "no input" becomes "no input but one Start press for Super Mario
  Land".
- Frame counts: Zelda 6,500, Donkey Kong 4,000, Metroid II 8,000, Super
  Mario Land 4,000.
- docboy: the eleven are named `EXPECT fail` (D25).
- Output contract: `gb_callbacks.audio_sample` replaced by D13's change
  callback; the output module in `src/audio/` (D28) with its DAC delay
  (D27).
- Gambatte's three SameBoy misses `EXPECT fail` (D19).
- Budget: the output module's 600 lines beside the APU's 2,500 (D24, and a
  row in `AGENTS.md`).

## Line budget

APU 2,500 (`src/core/apu.c`) and audio output 600 (`src/audio/`); measured
at each step and at closing.

At closing (2026-12-09): `src/core/apu.c` 1,499 of 2,500; the output
module 347 of 600 (`src/audio/audio.c` 242, `include/gb/gb_audio.h` 105).
Bus 942 of 1,000; cartridge and mappers 880 of 1,000. All within
budget.

## Decision log

| # | Decision | Who, when |
|---|---|---|
| D1–D10 | As listed above | Maintainer, 2026-12-03 to 2026-12-07 (PR #94) |
| D11–D24 | Accepted at the review (D13: a change callback, not an event buffer; D24: `src/audio/` budget 600) | Maintainer, 2026-12-07 |
| D25 | docboy's eleven CH1 sweep ROMs `EXPECT fail`, as SameBoy (Q1) | Maintainer, 2026-12-07 |
| D26 | Super Mario Land with one Start press at frame 700 (Q2) | Maintainer, 2026-12-07 |
| D27 | The DAC delay is the output module's own resampler latency (Q3) | Maintainer, 2026-12-07 |
| D28 | The output module is a library of its own, `src/audio/` (Q4) | Maintainer, 2026-12-07 |
| D29 | Tests a step makes pass before their mechanism leave the pending list and stay gate tests (precedent: phase 3's `timer/div_write`); D25's ROMs that stop failing that way are not `EXPECT fail` until the sweep lands (step 2) | Maintainer, 2026-12-07 |
| D30 | `7-timing_effect` runs from power-on with the boot ROM, 10,000,000 instructions past the handoff, and SameBoy's external data bus is modelled for CPU accesses and the OAM DMA's reads (step 8; phase 7's D24 reopened) | Maintainer, 2026-12-08 |
| D31 | The output module resamples by area: the exact mean of the mix over each sample, integer, with no latency, so D27's DAC delay is zero (step 9) | Maintainer, 2026-12-09 |
| D32 | Gambatte's held-out `ch2_late_reset_nr52_2b`, failed as SameBoy fails it, is kept `EXPECT fail` (closing, held-out run) | Maintainer, 2026-12-09 |
| Closing | Phase 8 closed by the maintainer: every gate criterion met (PR #115); phase 9 active. Gambatte's 50 held-out `sound/` ROMs now run as gate tests, `ch2_late_reset_nr52_2b` `EXPECT fail` (D32) | Maintainer, 2026-12-09 |

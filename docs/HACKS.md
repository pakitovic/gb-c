# Hacks register

Every hack in gb-c is listed here (`AGENTS.md`, anti-hack rule 8). A hack is
the last resort: allowed only after the mechanism has been researched in
depth and compared against SameBoy, docboy and other open-source emulators,
and only with the maintainer's explicit approval. This register exists so
that someone can remove each hack once the real mechanism is understood.

Every hack is compiled only when `GB_HACKS` is defined, the build's default,
so the core also builds without them and CI measures what passes by
mechanism alone (`AGENTS.md`, rule 8; maintainer's decision, 2026-12-10).
CMake's option `GB_HACKS` (on by default) defines it for the core, and a
build that compiles `src/core/sources.mk` without CMake must pass
`-DGB_HACKS` itself, or it gets the core without hacks; the
preset `release-no-hacks` turns it off, and the CI job "Linux x86-64 GCC,
no hacks" runs every test in it in the full tier; on a pull request, "Linux
x86-64 GCC, no hacks, hack guards" runs every test but the SameBoy
comparisons, then the comparisons labelled `needs-hack`. Each test that needs a hack carries the
CTest label `needs-hack` and, without the switch, is registered as an
expected failure: a ROM test with `EXPECT fail`, a SameBoy comparison
with the first difference measured without its hack, so it stays red if
it agrees or fails another way. A four-console game (`tests/roms/dmg07.cmake`)
has nothing to compare with, so it is the third form: without the switch it
must give the other result kept after `NO_HACKS`, another digest or the
sentence that says how the session fails, and it then reads as a pass, which
does not mean that the game is right without the hack. A new hack adds its guard tests to those
lists in the same change. To see the core by mechanism alone:

```sh
cmake --preset release-no-hacks
cmake --build --preset release-no-hacks
ctest --preset release-no-hacks -L needs-hack
```

**Current hacks: 9** (H1, H2, H3, H4, H5, H6, H7, H8, H9).

## Template

Copy this block for each new hack, newest last.

```markdown
### H<n>. <short name>

- **Where:** `<file>:<function>` (the code carries a `HACK:` comment).
- **Motivating test:** `<test name>` (never a held-out test before its phase closes).
- **Approved:** <date>, by the maintainer; decision log of `docs/research/phase-<N>.md`.
- **Behaviour:** what the hack does, in hardware terms (latch, delay, phase).
- **Source it follows:** SameBoy `<file:line>` / docboy `<file:line>` / none.
- **What was tried:** the mechanisms considered and why each failed.
- **Emulators read:** SameBoy, docboy, …, with what each does.
- **Guard test:** the test that turns red if the hack is removed.
- **Switch:** behind `GB_HACKS` (always, from the change that adds it).
- **What would remove it:** the evidence or experiment that would explain the mechanism.
```

### H1. LCDC.1 cleared one clock early during an object fetch or at pixel 0

- **Where:** `src/core/ppu.c:gb_ppu_obj_clear_lands_early`, used by
  `src/core/write_land.c:gb_land_write` (both carry a `HACK:` comment).
- **Motivating test:** Mealybug `m3_lcdc_obj_en_change` and
  `m3_lcdc_obj_en_change_variant`, phase 4 held-out tests moved to the gate
  by the maintainer's decision so that this could be modelled.
- **Approved:** 2026-12-04, by the maintainer; decision log of
  `docs/research/phase-4.md`.
- **Behaviour:** a DMG `LCDC` write reaches the PPU in two steps, 2 clocks
  before its M-cycle (the old value with the new bit 0) and 1 clock before
  (the whole value) (`phase-4.md`, D8). Clearing `LCDC.1` lands with the
  first step instead of the second when, at that clock, an object is being
  fetched (from the fetch's first dot until its high tile byte is read,
  and not for an object stacked at the X of one fetched since the last
  pixel left, as SameBoy's `during_object_fetch`) or the pixel about to
  leave is pixel 0. In the first case it aborts the fetch one clock
  earlier (`phase-4.md`, D8, the object fetch abort). The pixel 0
  condition is not limited to mode 3: `x_pos` is 0 after a reset too, as
  SameBoy's `position_in_line` can be, but nothing reads `LCDC.1` at that
  clock outside mode 3, so it is invisible in both.
- **Source it follows:** SameBoy `ea667ad7`, `Core/sm83_cpu.c:218-235`
  (`GB_CONFLICT_DMG_LCDC`): it clears `GB_LCDC_OBJ_EN` from the earlier
  write when `position_in_line == 0` (all models but the MGB) or
  `during_object_fetch`. SameBoy leaves the MGB out of the pixel 0 case
  (`gb->model != GB_MODEL_MGB`, `sm83_cpu.c:230`): gb-c runs the DMG-B and,
  from phase 12, the DMG-0, which takes H1 and H2 whole as the DMG-B does
  (`docs/research/phase-12.md`, D11), and the MGB, which takes H1 without
  its pixel 0 case, as SameBoy, and H2 whole
  (`gb_ppu_obj_clear_lands_early()`; `sameboy_frames_objects-lcdc1-e16` to
  `-e20` on the MGB turn red with the pixel 0 case). Its comment: "LCDC.1 is very nasty because it is
  read both by the FIFO when popping pixels, and the object-fetching state
  machine, and both behave differently when it comes to access conflicts.
  Hacks ahead."
- **What was tried:** the fetch abort alone (SameBoy `memory.c:1551-1557`)
  leaves `m3_lcdc_obj_en_change` 2 pixels off and `_variant` 18 off
  (98 before); adding the early clear during a fetch leaves both 2 pixels
  off; adding the pixel 0 case passes both. Since phase 12 the first
  pixel's rule (`docs/research/phase-12.md`, D19) gives those 2 pixels of
  `m3_lcdc_obj_en_change`, its column 0, without the pixel 0 case, which
  stays because the comparisons with SameBoy below still need it
  (maintainer's decision, D19). No hardware explanation of why
  the two readers see the clear at different clocks was found in Pan Docs,
  GBCTR or the dossier's sources.
- **Emulators read:** SameBoy (the model above, which passes both Mealybug
  tests: SameBoy's `GB_MODEL_DMG_B` matches their `*_dmg_blob.png`
  references, so the DMG-B rule of `AGENTS.md` is met); docboy passes both too (GBEmulatorShootout) with its own
  T-cycle PPU, not yet compared case by case.
- **Guard test:** `sameboy_frames_objects-lcdc1-2`, `-3` and `-e14` to
  `-e20` turn red without the fetch case, and so does Mealybug
  `m3_lcdc_obj_en_change_variant`; `-e16` to `-e20` without the pixel 0
  case (and both Mealybug tests, before the first pixel's rule). `-p21`
  to `-p30` turn red if stacked objects are not left out.
- **Switch:** behind `GB_HACKS`. Without it, Mealybug
  `m3_lcdc_obj_en_change_variant` fails (`m3_lcdc_obj_en_change` passes
  by the first pixel's rule) and
  `sameboy_frames_objects-lcdc1-2`, `-3`, `-e14` to `-e20` and `-p21` to
  `-p30` differ (`tests/sameboy-compare/CMakeLists.txt`, the frames
  measured on 2026-12-11); `-1` passes either way.
- **What would remove it:** a T-cycle account of where the object fetch
  and the pixel mixer sample `LCDC.1` (for example from docboy's model or
  a die-level reading of the DMG PPU) that yields both cases as one
  latch timing.

### H2. A DMG STAT write leaves the mode 2 select clear at the HBlank to OAM edge

- **Where:** `src/core/ppu.c:gb_ppu_stat_write_conflict`, used by
  `src/core/write_land.c:gb_land_write` (both carry a `HACK:` comment).
- **Motivating test:** `sameboy_frames_f1_race` (F-1 Race, a local
  commercial ROM of the phase 7 gate), which differed from SameBoy at
  frame 914 with its script and at frame 1,459 with no input.
- **Approved:** 2026-12-07, by the maintainer; decision log of
  `docs/research/phase-7.md` (D26).
- **Behaviour:** a DMG `STAT` write is `$FF` for one clock and then the
  value (Pan Docs, "Spurious STAT interrupts"; `phase-4.md`, D8). In the
  dot where a visible line's LY has changed and STAT still reads mode 0,
  after the mode 2 condition has been evaluated, that first clock keeps
  the mode 2 select clear when the mode 0 select is set and the mode 2
  select is clear, so the STAT line, which the mode 2 condition dropped,
  does not rise and no STAT interrupt is requested. Only visible lines
  take it, and not the first line after the LCD is turned on, which
  SameBoy runs apart from `display_state` 7.
- **Source it follows:** SameBoy `ea667ad7`, `Core/sm83_cpu.c:153-159`
  (`GB_CONFLICT_STAT_DMG`): at `display_state` 7 with `STAT & $28` equal
  to `$08` it writes `~$20` instead of `$FF`. Its comment: "The OAM
  interrupt seems to be blocked by HBlank interrupts in that case, despite
  the timing not making much sense for that. This is a hack to simulate
  this effect."
- **What was tried:** phase 4's D8 copied the conflict's `$FF` clock and
  none of SameBoy's per-state cases; F-1 Race was the first listed ROM to
  write STAT at that clock. No hardware account of why the mode 0 select
  would block the mode 2 one there was found in Pan Docs, GBCTR or the
  dossiers' sources.
- **Emulators read:** SameBoy (the case above); docboy gets the same
  result with another model: it does not lower the STAT line at the OAM
  transition unless LYC matches the next line
  (`Ppu::update_stat_irq_for_oam_mode`, `ppu.cpp:751-771`), so the `$FF`
  clock finds the line already high.
- **Guard test:** `sameboy_compare_stat-write-edge`
  (`tools/sameboy-compare/stat_rom.c`) diverges at entry 2,097 without
  the case, and so it does with the select test narrowed to leave out
  the LYC or the mode 1 select (its `$58` pass). Its `$68` pass, with
  LYC matching the next line so that the STAT line rises again after
  the dropped clock, diverges at entry 11,265 if the case is applied
  with the mode 2 select set too (the PR #98 review, B1, S1).
  `sameboy_frames_f1_race` (local) differs again at frame 914. Not
  pinned by any test, and equivalent by reading the PPU (the review,
  S2, S3): `line < VISIBLE_LINES` (on lines 144-153 the mode 1 select
  keeps the line up in both values), `!first_line` (that line starts at
  dot 6, so `DOT_LY` never comes on it) and line 0, which the sweep
  never reaches; they stay for parity with SameBoy's `display_state` 7.
- **Switch:** behind `GB_HACKS`. Without it,
  `sameboy_compare_stat-write-edge` diverges at entry 2,097, and F-1 Race
  is expected to differ at frame 914.
  Of the four-console sessions (`tests/roms/dmg07.cmake`), F-1 Race's shows
  other pictures, and in F1 Pole Position's the consoles stop before the
  race.
- **What would remove it:** a T-cycle account of the STAT line at the
  start of a visible line (for example docboy's, whose line is not
  lowered there) that yields SameBoy's case and the other STAT write
  conflicts as one mechanism, or a hardware test of a STAT write at that
  clock.

### H3. The CGB-E's `NR43` write with the new bit 7 set

- **Where:** `src/core/apu.c:nr43_high_pulse` and `nr43_low_pulse`,
  called from `nr43_glitch` (each carries a `HACK:` comment).
- **Motivating test:** `sameboy_audio_apu-noise@cgb-e`, phase 8's
  synthetic `NR43`/`NR42` ROM run on the CGB-E, which the phase 15 gate
  names (`docs/ROADMAP-closed.md`, "CGB-E, APU").
- **Approved:** 2026-12-20, by the maintainer; decision log of
  `docs/research/phase-15.md` (D18, "Step 11 as built").
- **Behaviour:** an `NR43` write on the CGB-D and E moves the counter
  bit that clocks the LFSR from the old shift to the new through one
  selection between, the old shift with the new bit 7. When that
  selection makes a pulse, the same level before and after and the other
  between, and the new bit 7 is clear, the pulse steps the LFSR: that
  part is a mechanism and is outside the switch. With the new bit 7 set,
  the hack follows SameBoy's two cases on the CGB-E; the CGB-D's writes
  whose selection ends high follow its own maps instead (H8). A high
  pulse, unless the two shifts are a pair that does nothing, copies bit
  8 of the LFSR to bit 7, for some pairs clears bits whose neighbour
  above is clear, gives bit 6 the bit 7 the last clock found when the
  width has gone from 7 bits to 15 since, and sets the LFSR's input bit.
  A low pulse does what a 6 by 6 map of the old and the new shift says:
  a step, a step with some bits cleared afterwards, or bit 0 taking bit
  1 with no step.
- **Source it follows:** SameBoy `ea667ad7`, `Core/apu.c:1536-1575`
  (the high pulse) and `:1668-1750` (the low pulse and its map), which
  it marks as measured on its author's CGB-E.
- **What was tried:** the write as edges alone, a rising edge and
  either pulse stepping the LFSR with the feedback of the instant,
  which is what the code does with the new bit 7 clear; it matches
  SameBoy on SameSuite's `channel_4_*` ROMs and Blargg's `cgb_sound`,
  and differs on the synthetic ROM at the first write with bit 7 set
  that lands on a pulse.
- **Emulators read:** SameBoy (the two cases above). docboy stores the
  new shift, width and divisor and takes them when CH4's counter next
  reloads, with no case for the write itself (`63fba7b0`,
  `src/docboy/docboy/audio/apu.cpp`, `Apu::update_nr43`, `:2154-2161`,
  and `:1320-1342`).
- **Guard test:** `sameboy_audio_apu-noise@cgb-e`: without the two
  cases the audio differs at change 5,987 (frame 188).
- **Switch:** behind `GB_HACKS`. Without it the comparison is
  registered with that first difference expected.
- **What would remove it:** an account of the CGB-E's noise counter and
  LFSR clocking, from the schematics or a hardware test of `NR43`
  writes at each counter phase, that gives the two cases as one
  mechanism; or such a test showing that they are particular to one
  unit.

### H4. A CGB's `LYC` write in a line's first two dots

- **Where:** `src/core/ppu.c:gb_ppu_write`, case `$45` (the code
  carries a `HACK:` comment).
- **Motivating test:** `sameboy_compare_ds-lyc-write@cgb-e`, step 13's
  synthetic sweep of `LYC` writes at every M-cycle of a line in double
  speed, which the phase 15 gate names (`docs/ROADMAP-closed.md`, "Double
  speed": "no divergence on a synthetic ROM", "the synthetic sweeps in
  double speed"). Two of phase 15's held-out tests, run at its closing,
  pass only with it: wilbertpol's `ly_lyc_0_write-C` and `ly_lyc_write-C`.
- **Approved:** 2026-12-20, by the maintainer; decision log of
  `docs/research/phase-15.md` (D18, "Step 13 as built").
- **Behaviour:** on a CGB, and on the AGB, where SameBoy does not ask
  the model either, a write to `LYC` that lands in a line's first two
  dots, 0 and 1, stores the value and evaluates nothing: the `STAT`
  interrupt line neither rises nor falls for it. The comparison
  is next evaluated by another write on dot 2, or as `LY` changes on
  dot 3, where a CGB's comparator sees no line and keeps the bit it had,
  and then as mode 2 starts. Until step 17 gb-c took dots 1 and 2, one
  late: Gambatte's `lycEnable/ff45_enable_weirdpoint_2` and four more of
  its ROMs tell the two apart on the hardware (`docs/research/
  phase-15.md`, "Step 17, Gambatte: the line's edges").
- **Source it follows:** SameBoy `ea667ad7`, `Core/memory.c:1474-1480`:
  the write skips `GB_STAT_update` in `display_state` 35, the first two
  dots of a visible line (`display.c:1770`), "the states when LY
  changes, let the display routine call GB_STAT_update". That state is
  a visible line's; gb-c does not ask the line, since on the other
  lines the comparator sees no line on those dots and a CGB's
  evaluation changes nothing (`display.c:532`). SameBoy's
  comment above it reads "Probably completely wrong in double speed
  mode".
- **What was tried:** the write evaluated where it lands, as every
  other one is (`GB_CONFLICT_READ_OLD` in double speed,
  `GB_CONFLICT_WRITE_CPU` in single speed): the sweep diverges at entry
  1,150,027, the first `LYC` write that lands on those dots with the
  comparison changing. The case is not tied to the speed, as SameBoy's
  is not: the same sweep in single speed shows no divergence with it.
- **Emulators read:** SameBoy (above; its other states with the same
  treatment, 26, 15 and 16, and its two cases at states 14 and 29,
  which it calls "disgusting", are not reached by a registered test and
  stay out, D18). docboy compares the `LYC` and `LY` of the T-cycle
  before on every T-cycle, and turns the comparison off for some dots,
  one before `LY` changes among them, where its CGB keeps the flag it
  had: "My hypothesis, mostly to make things works" (`63fba7b0`,
  `src/docboy/docboy/ppu/ppu.cpp:536-542`, `:634-651`). The two agree
  that a CGB's comparator holds its state around the change of `LY`
  and differ in how long.
- **Guard test:** `sameboy_compare_ds-lyc-write@cgb-e`, and
  `test_cgb_line`'s `lyc_write_as_the_line_starts`, which pins both
  dots and the two around them.
  Six of Gambatte's `lycEnable` results on a CGB-CPU-04, in both
  speeds, pass only with it (`gb_gambatte_cgb_hack_passes`,
  `tests/roms/gambatte-cgb.cmake`).
- **Switch:** behind `GB_HACKS`. Without it the comparison is
  registered with that first divergence expected.
- **What would remove it:** a hardware test of `LYC` writes at every
  T-cycle around a line's start, in double speed, that shows where the
  comparator's input is sampled.

### H5. A double-speed `STAT` write a dot after the OAM scan starts

- **Where:** `src/core/ppu.c:gb_ppu_write`, case `$41` (the code
  carries a `HACK:` comment).
- **Motivating test:** `sameboy_compare_ds-stat-write@cgb-e`, step
  13's synthetic sweep of `STAT` writes at every M-cycle of a line in
  double speed (`docs/ROADMAP-closed.md`, "Double speed").
- **Approved:** 2026-12-20, by the maintainer; decision log of
  `docs/research/phase-15.md` (D18, "Step 13 as built").
- **Behaviour:** in double speed (the AGB's too: SameBoy does not ask the
  model), a `STAT` write with the mode 2
  select set that lands a dot after a visible line's OAM scan starts
  requests the mode 2 interrupt, though the condition fell on the
  scan's first dot, and the interrupt line stays up until the PPU's
  next update, as mode 3 starts. The first line after the LCD is
  turned on starts past that dot. The dot must be whole: with its
  second tick still to come (`half_dot`, SameBoy's `display_cycles` of
  -1) the case is not met, as Gambatte's
  `m2enable/late_enable_ds_lcdoffset1_2` shows on the hardware; its
  `late_enable_ly0_ds_lcdoffset1_1` then fails as it does on SameBoy.
- **Source it follows:** SameBoy `ea667ad7`, `Core/memory.c:1568-1577`,
  "Annoying edge timing case": with `cgb_double_speed`, the new bit 5
  set, `display_state` 8, `oam_search_index` 0 and `display_cycles` 0,
  it runs `GB_STAT_update` with `mode_for_interrupt` 2 in place of the
  write's own (`else`).
- **What was tried:** the mode 2 condition held one dot longer in
  double speed, which a `STAT` read and the interrupt's own time then
  show (the sweep diverges earlier); the write landing a T-cycle
  sooner, which moves every other write of the sweep. Without the case
  the sweep diverges at entry 1,155,565.
- **Emulators read:** SameBoy (above). docboy's CGB stores the four
  selects as the write lands and evaluates the line on each T-cycle
  (`63fba7b0`, `src/docboy/docboy/ppu/ppu.cpp:805-810`, `:3772-3774`),
  with no such case.
- **Guard test:** `sameboy_compare_ds-stat-write@cgb-e`, and
  `test_cgb_line`'s `stat_write_as_the_scan_starts`,
  `stat_write_half_a_dot_sooner` and `stat_write_keeps_the_line_up`.
  Five of Gambatte's `m2enable` results on a CGB-CPU-04 pass only
  with it, and one, `m2_late_m1disable_ly0_ds_2`, only without
  (`tests/roms/gambatte-cgb.cmake`), so on the hardware the case is
  narrower than SameBoy's.
- **Switch:** behind `GB_HACKS`. Without it the comparison is
  registered with that first divergence expected.
- **What would remove it:** a hardware test of `STAT` writes at every
  T-cycle of a line's first dots in double speed, or an account of the
  mode 2 condition's fall as two signals a T-cycle apart.

### H6. A CGB's `NRx4` write that leaves period `$7xx` beside a duty step

- **Where:** `src/core/apu.c:nrx4_step_back`, called from the `NR14`
  and `NR24` write (the code carries a `HACK:` comment).
- **Motivating test:** SameSuite
  `apu/channel_1/channel_1_freq_change_timing-cgbDE` on the CGB-E, one
  of the gate's SameSuite `apu/` ROMs (`docs/ROADMAP-closed.md`, "CGB-E,
  APU").
- **Approved:** 2026-12-21, by the maintainer; decision log of
  `docs/research/phase-15.md` (D18, "Step 14 as built").
- **Behaviour:** on a CGB-D and E, an `NR14` or `NR24` write with no
  trigger, to a playing channel, that takes the period's high bits
  from 7 to less, when the channel's duty step has come since its
  trigger and its countdown still holds the whole old period: the duty
  position goes back one and the output is no longer suppressed, as if
  the step had not come. The countdown the step loaded stands. On the
  CGB-C the same, only when that countdown is odd, SameBoy's condition
  for the C and older and for the AGB. Writes in either speed reach it.
- **Source it follows:** SameBoy `ea667ad7`, `Core/apu.c:1913-1929`,
  whose comment says what the hardware does (the countdown changes to
  the old period and the sample does not) and that it "hacks around"
  its write timing, which is not exact to the T-cycle, by stepping the
  sample index back.
- **On the CGB-C:** approved 2026-12-22, by the maintainer; decision log
  of `docs/research/phase-15.md` ("Step 17 as built"). Motivating test:
  `sameboy_audio_apu-nrx4@cgb-c`, a comparison with SameBoy, which says
  it tested the case on a CGB-0, B and C (`:1919-1920`). SameSuite's
  `channel_1_freq_change_timing-cgb0BC` passes with it and without.
- **On the AGB:** as on the CGB-C, with an odd countdown alone, which
  SameBoy's comment says of the AGB too (`:1919-1920`);
  `docs/research/phase-16.md` has it in the dossier the maintainer
  approved on 2026-12-24 ("The hacks on an AGB"). SameSuite's
  `channel_1_freq_change_timing-A`, verified on an AGB, fails with the
  CGB-D's and E's any countdown.
- **What was tried:** the write as a mechanism alone: the new period
  for the next reload, and a reload redone when the run ended on it
  (`write_period()`, 1899-1938). SameSuite's ROM then passes its
  single-speed rows and fails the double-speed one.
- **Emulators read:** SameBoy (above). docboy has no such case: its
  `NR14` write takes the new period at once, but when the sweep has
  just reloaded it (`63fba7b0`, `src/docboy/docboy/audio/apu.cpp`,
  `Apu::update_nr14`, `:1757-1770`). Its own ROMs
  `double_speed_apu_ch1_change_period_nr14_no_retrigger_75_*` disagree
  with the hack on three and agree on two: with it gb-c gives
  SameBoy's verdict on all five, two that pass and three that fail,
  and without it the reverse (`tests/roms/docboy-cgb.cmake`,
  `gb_docboy_cgb_hack_passes` and `gb_docboy_cgb_hack_fails`).
- **Guard test:** SameSuite's ROM on the CGB-E and the CGB-D, the five
  docboy ROMs, `test_cgb_apu_ds`'s `nrx4_step_back` and `did_tick`,
  `test_agb_apu`'s `step_back_on_an_odd_count`, and
  the synthetic `sameboy_audio_apu-nrx4` ROMs on the CGB-E, D and C.
- **Switch:** behind `GB_HACKS`. Without it SameSuite's ROM and
  docboy's two are registered `EXPECT fail`, and docboy's three pass.
- **What would remove it:** the write placed to the T-cycle against
  the duty step, from a hardware test of `NRx4` writes at each T-cycle
  around a reload in double speed, which is what SameBoy's comment asks
  for; docboy's three ROMs passing by it would confirm it.

### H7. CH4 started on the fourth alignment of its clock with divisor 0

- **Where:** `src/core/apu.c:prepare_noise` (the code carries a
  `HACK:` comment).
- **Motivating test:** `sameboy_audio_apu-noise-ds@cgb-e`, the
  synthetic `NR43`/`NR42` ROM in double speed, which the gate names
  ("no ... audio difference on the synthetic sweeps in double speed").
- **Approved:** 2026-12-21, by the maintainer, twice: the second time
  with the docboy figures below corrected; decision log of
  `docs/research/phase-15.md` (D18, "Step 14 as built").
- **Behaviour:** on every CGB (the CGB-C since step 17, as SameBoy
  gives it no model check) and on the AGB, a trigger of CH4 while it plays,
  with `NR43`'s divisor 0, on alignment 3 of the channel's 2 MiHz
  clock, leaves the LFSR at `$0055` where every other start leaves it
  0. In single speed the APU's cycles come in pairs and a start is
  never on that alignment.
- **Source it follows:** SameBoy `ea667ad7`, `Core/apu.c:1428-1432`,
  whose comment says the number is confirmed for the case and that its
  author has "no clue" where it comes from.
- **What was tried:** the start as the rest of
  `prepare_noise_start()` gives it, with the LFSR cleared: the
  countdown by divisor, alignment and the counter's last state is a
  mechanism and is outside the switch. With the LFSR cleared the
  comparison differs at the first such start.
- **Emulators read:** SameBoy (above). docboy clears the LFSR on every
  trigger (`63fba7b0`, `src/docboy/docboy/audio/apu.cpp`,
  `Apu::update_nr44`, `:2270-2271`). Its ROMs
  `double_speed_apu_ch4_retrigger_shift*_divider0_*` come in pairs: 14
  `round1` ROMs pass with the hack and 14 `round2` ROMs without it, as
  on SameBoy, so the hack gains none of docboy's ROMs and the two
  emulators disagree on what those ROMs read.
- **Guard test:** `sameboy_audio_apu-noise-ds@cgb-e` and
  `sameboy_audio_apu-noise-rt@cgb-e`, the same two `@cgb-c` and, held to
  a later difference, `@agb-a`, the 28 docboy ROMs, and
  `test_cgb_apu_ds`'s `noise_start_alignment`.
- **Switch:** behind `GB_HACKS`. Without it the two comparisons are
  registered with the first difference measured without hacks, and
  docboy's ROMs with their verdicts swapped.
- **What would remove it:** an account of what CH4's counter and LFSR
  do when a trigger meets a step on that alignment, or a hardware
  capture of `PCM34` after such a start at each shift that tells
  SameBoy's value from docboy's.

### H8. The CGB-D's `NR43` write whose selection ends high

- **Where:** `src/core/apu.c:nr43_d_glitch`, called from `nr43_glitch`
  (the code carries a `HACK:` comment).
- **Motivating test:** `sameboy_audio_apu-noise@cgb-d`, phase 8's
  synthetic `NR43`/`NR42` ROM run on the CGB-D, which the gate's CGB-D
  criterion reads as the E's verdicts carried to the D ("each difference
  from the E with a test that turns red without it").
- **Approved:** 2026-12-21, by the maintainer, against the recommendation
  to leave the D on H3's mechanism part; decision log of
  `docs/research/phase-15.md` (D18, "Step 16 as built").
- **Behaviour:** on the CGB-D, an `NR43` write that changes the shift,
  whose counter selection pulses high, low, high, or stays high while
  the shift's bits 6-4 change (SameBoy's `force_glitch`, which the D
  alone takes as a glitch), does to the LFSR what a map of the old and
  new shift says, 8 by 8 with the old bit 7 clear and 6 by 8 with it
  set: a step, a step that keeps the old LFSR's bits or its top bit, the
  top bit set, or bit 1 cleared beside a step. A pulse that ends low
  keeps H3's mechanism part, the E's.
- **Source it follows:** SameBoy `ea667ad7`, `Core/apu.c:1487-1493`
  (`force_glitch`) and `:1578-1666` ("Category 1", the D's maps), which
  its author measured on a CGB-D and notes "samples a second
  intermediate value" that it does not emulate (`:1454-1455`).
- **What was tried:** the D as the E: H3's mechanism part, a pulse or
  a rising edge stepping the LFSR, and the D without the E's two cases.
  The comparison differs at change 5,925 (frame 188) on the synthetic
  ROM, 3,031 (frame 186) in double speed and 3,039 (frame 188) with the
  restarts; every other comparison of the E's run on the D (237 in all)
  keeps its verdict either way.
- **Emulators read:** SameBoy (above). docboy models no CGB-D, and its
  `NR43` write has no case for the write itself (H3).
- **Guard test:** `sameboy_audio_apu-noise@cgb-d`, `-ds@cgb-d` and
  `-rt@cgb-d`: without the maps each differs at the change above. They
  do not reach two of the maps' cases, both from the map with the old
  bit 7 set and a high, low, high pulse: case 7 (a step that keeps the
  old top bit) and case 8 (a step, then the top bit kept or set as the
  old LFSR's bits 1 and 0 say); with either removed they stay green, so
  those two follow SameBoy unchecked (review of PR #294, S1).
- **Switch:** behind `GB_HACKS`. Without it the three comparisons are
  registered with those first differences expected.
- **What would remove it:** what removes H3, measured on a CGB-D: an
  account of the noise counter's selection through the write that
  gives the maps as one mechanism, or a hardware test of `NR43` writes
  at each counter phase on a CGB-D.

### H9. The CGB-B's channel 3 stops one length clock late

- **Where:** `src/core/apu.c:length_ends`, called from
  `write_length_enable`, and `length_spent`, called from it and from the
  frame sequencer's event (both carry a `HACK:` comment).
- **Motivating test:** SameSuite's
  `channel_3_extra_length_clocking-cgbB`, one of the three
  `extra_length_clocking` ROMs the gate's CGB-B criterion names.
- **Approved:** 2026-12-23, by the maintainer; decision log of
  `docs/research/phase-15.md` (D18, "Step 18 as built").
- **Behaviour:** on the CGB-B, a write to `NR34` with bits 6 and 7 clear
  that finds the length disabled and empties CH3's counter does not stop
  CH3; its next length clock, with the counter already at 0, does, be it
  another such write's or, with the length enabled since, a step of the
  frame sequencer's. A write that enables the length or triggers is as
  on the other models. The clock such writes give, on the CGB-B, A and
  0, is a mechanism and stays without the hack.
- **Source it follows:** the ROM's own account, "On CPU CGB B, CH3
  requires TWO writes to disable the channel when the length counter is
  1", where its twin for the CGB-0 says one. It gives the count and no
  reason. SameBoy has no such case and fails the ROM on every revision.
- **What was tried:** the CGB-0's rule on the CGB-B, which stops CH3 at
  the first write. No source read says what in the CGB-B delays CH3's
  stop and not CH1's, CH2's or CH4's, whose ROM of the same rows passes
  with one write.
- **Emulators read:** SameBoy `ea667ad7`, `Core/apu.c:2128-2153` (no
  case); vibeEmu `ecee9df`, `apu.rs:3438-3454` (`delayed_expiry`: "the
  channel observes its *previous* terminal count"); nubo `208abe8`,
  `apu/length.rs:132-148` (`turns_off_late`). Both cite only SameSuite
  and agree on what its ROM measures, not beyond it. With the counter at
  0 and the length enabled afterwards, vibeEmu stops CH3 at the next
  length step (`apu.rs:636-643`) and nubo never does; a write with bit 6
  set that empties the counter stops CH3 in vibeEmu and not in nubo. The
  ROM writes only `$03` to `NR34`, so no test decides; gb-c follows
  vibeEmu in both, since it keeps the hack to one clock late and never
  leaves CH3 playing for ever (review of PR #312, B1). docboy models no
  CGB-B.
- **Guard test:** `same-suite-apu-channel-3-extra-length-clocking-cgbb`
  and `test_cgb_apu`'s `extra_length_clock_ch3_b`; the difference from
  SameBoy is held by `sameboy_compare_channel_3_extra_length_clocking-
  cgb0@cgb-b` and `-cgbB@cgb-b`.
- **Switch:** behind `GB_HACKS`. Without it the ROM is registered
  `EXPECT fail` and the two comparisons with no divergence.
- **What would remove it:** an account of how CH3's length counter
  reaches its stop on a CGB-B (a decapped CPU CGB B beside a CPU CGB),
  or a hardware test that reads the counter's state between the two
  writes.

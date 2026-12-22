# DMG SoC revisions — collected notes

**This is a research note, not a dossier.** gb-c emulates one DMG today,
the DMG-B (`AGENTS.md`; SameBoy's `GB_MODEL_DMG_B`). This file collects what
the project has learnt about the other DMG revisions and the MGB. On
2026-12-10 the maintainer decided to emulate the MGB, the DMG-0 and the
DMG-C in phase 12 (see "Decisions of 2026-12-10" at the end); this note
seeds that phase's dossier. Every entry says where it comes from and how
sure it is.

## The revisions

The DMG system on a chip was made in four revisions, printed on the package
as `DMG-CPU`, `DMG-CPU A`, `DMG-CPU B` and `DMG-CPU C` (the names
gbhwdb records, below).

**DMG-0** is the name test suites give the first revision (`DMG-CPU`, no
letter, early Japanese units). It runs a different boot ROM, so the
registers and `DIV` at `$0100` differ: Mooneye has `boot_div-dmg0`,
`boot_hwio-dmg0` and `boot_regs-dmg0` for it, against the `-dmgABC` and
`-dmgABCmgb` versions gb-c runs. SameBoy names `GB_MODEL_DMG_0`,
`_DMG_A` and `_DMG_C` in its model enum, commented out, and implements
only `GB_MODEL_DMG_B` (`Core/model.h:12-15`); it names a DMG-0 boot ROM
type (`GB_BOOT_ROM_DMG_0`, `Core/gb.h:247`).

**"Blob" is a way to mount the chip, not a revision.** The cost-reduced
mainboards at the end of production, `DMG-CPU-07` and `-08`, carry the SoC,
VRAM and WRAM as bare dies glued to the board under epoxy ("glob top"), so
the revision is not printed
([ConsoleMods, "Game Boy Model Differences"](https://consolemods.org/wiki/Game_Boy:Game_Boy_Model_Differences)).
Gekkio's hardware database records the die under the blob, and both B and
C appear: "DMG-CPU B (blob)" on `-07` and `-08` boards from 1994 and early
1995, "DMG-CPU C (blob)" on a `-08` board from November 1995
([gbhwdb, DMG](https://gbhwdb.gekkio.fi/consoles/dmg/)).

## Which revision each suite's references come from

| Suite | Reference | Revision | Source |
|---|---|---|---|
| Mooneye | test name suffix (`-dmg0`, `-dmgABC`, `-dmgABCmgb`, `-GS`) | the revisions named | Mooneye README; gb-c leaves out `-dmg0`, `-mgb`, `-S`, `-sgb`, `-sgb2` and `-C` as a category (`tests/roms/mooneye.cmake`) |
| Mealybug Tearoom | `*_dmg_b.png` (2 tests) | DMG-CPU B, photographed | `photos/DMG-CPU B/`, commit `44fad6b` |
| Mealybug Tearoom | `*_dmg_blob.png` (24 tests) | "a DMG with a blob top CPU", revision not stated; probably DMG-CPU C (see below) | commit `a295030`, `photos/DMG-blob/` |
| AGE | `*-dmgC.png`, `-dmgC` names | DMG-CPU C blob, on a `DMG-CPU-08` board | c-sp v7.0, `age-test-roms/game-boy-test-roms-howto.md` |
| c-sp v7.0 (Blargg images) | `*-dmg.png` | DMG-CPU C blob (`DMG-CPU-08`) | c-sp v7.0, `blargg/game-boy-test-roms-howto.md` |
| gbmicrotest | pass/fail byte | `DMG-CPU-08`, "a DMG-CPU B or a DMG-CPU C" | c-sp v7.0, `gbmicrotest/game-boy-test-roms-howto.md` |
| Gambatte | `_dmg08` names | `DMG-CPU-08`, revision unknown | c-sp v7.0, `gambatte/game-boy-test-roms-howto.md` |
| docboy | result byte, pictures | its author's DMG, revision not published | docboy `63fba7b` (no statement found) |
| GBEmulatorShootout | Mealybug: `*_dmg_blob.png` for all 24 DMG tests, the two with a DMG-B reference included, under one "DMG" model | blob | `testroms/mealybug.py` |
| daid `ppu_scanline_bgp` | three DMG pictures | "hardware and instance dependent" | shootout `testroms/daid.py`; `docs/research/phase-4.md`, D5 |

Mealybug's images in `expected/` come from its author's emulator ("which I
believe to be correct"); the photos in `photos/` are real hardware. On the
three tests photographed on both devices, the images agree with the photos.

**Why the Mealybug blob is probably a DMG-CPU C** (inference, not a
fact): its author's packaged DMG-CPU B gives a different picture on
`m3_lcdc_bg_en_change` (photos differ; the blob's expected image was
corrected the day its photos were added, commit `a295030`), and the only
dies recorded under a DMG blob are B and C.

## Differences observed

Each entry: what differs, between which revisions, the evidence, and what
gb-c does today.

### 1. `LCDC.0` set: the OR step (DMG-B has it, the blob does not)

- **What:** setting `LCDC.0` in mode 3 is seen 1 dot later on the blob
  than on the DMG-B; clearing it is seen at the same dot. On the DMG-B the
  new bit reaches the pixel 2 clocks before the write's M-cycle, ORed with
  the old value, as SameBoy models it (`GB_CONFLICT_DMG_LCDC`, SameBoy
  `ea667ad7` `Core/sm83_cpu.c:237`).
- **Evidence:** Mealybug `m3_lcdc_bg_en_change`, DMG-B and blob photos and
  images: 228 pixels differ, every one a set edge 1 pixel apart.
- **Note:** SameBoy says the opposite in a comment ("Both my DMG (B, blob)
  and Game Boy Light behave this way", `sm83_cpu.c:220-221`). The Mealybug
  photos contradict it for this bit, and it is not known which die
  SameBoy's author's blob has.
- **gb-c:** DMG-B behaviour (phase 4, rung 5). 4 pixels still differ from
  the DMG-B image (column 0, rows 19-22), not a revision difference:
  see 4.
- **docboy** (`63fba7b`) models the blob here: no OR, `LCDC.0` and `.1`
  read 1 dot late at the pixel (`last_lcdc`, `ppu/ppu.cpp:535`, `1092`).

### 2. `LCDC.2`, `.3`, `.4`, `.6` and `SCY` reach the fetcher 1 clock earlier (blob)

- **What:** the `LCDC` bits the fetcher reads (object size, BG map, tile
  data, window map) and `SCY` reach it 2 clocks before the write's M-cycle
  on the blob, the clock SameBoy and gb-c already use for `SCX`; SameBoy and
  gb-c land them 1 clock before (`GB_CONFLICT_DMG_LCDC`,
  `GB_CONFLICT_READ_NEW`, `sm83_cpu.c:137-141`, `219-243`). `SCX` and
  `LCDC.3` are read on the same fetcher dot (the map address).
- **Evidence:** 7 Mealybug tests with blob references only:
  `m3_lcdc_bg_map_change`, `m3_lcdc_obj_size_change`,
  `m3_lcdc_obj_size_change_scx`, `m3_lcdc_tile_sel_change`,
  `m3_lcdc_tile_sel_win_change`, `m3_lcdc_win_map_change`, `m3_scy_change`.
  gb-c and SameBoy (DMG-B) differ from them by 15 to 627 pixels; docboy
  passes them. Measured on 2026-12-04 by logging every `LCDC` write and map
  address in gb-c and docboy: relative to the write, docboy's fetcher reads
  1 dot later on every line.
- **No DMG-B or DMG-C evidence either way.** AGE `m3-bg-lcdc` (DMG-C,
  toggles `LCDC.3` and `.4` in mode 3) passes with both landings: it rules
  out `LCDC` landing 0-1 or 4 clocks early, not 2 against 3.
- **Experimental model** (never committed; patch kept outside the
  repository, `/mnt/project-files/docboy-mealybug/variante-experimental.diff`):
  `SCY` lands 2 clocks early, and `LCDC.2`, `.3`, `.4` and `.6` land with
  the OR step. The 7 tests pass with 0 differing pixels, the two DMG-B
  images do not change, and every phase 4 gate ROM still passes; only
  `test_ppu` ("scroll writes land early") and
  `sameboy_frames_objects-scy`, which pin SameBoy's model, fail.
  Moving `LCDC.0` or `.5` too breaks the DMG-B images.
- **gb-c:** DMG-B per SameBoy (maintainer's decision, 2026-12-04); the 7
  tests stay red, recorded as a revision difference. Adopted for the DMG-C
  in phase 12 ("Decisions of 2026-12-10", 2).

### 3. Window enable toggled several times in a line (blob vs DMG-B)

- **What / evidence:** `m3_lcdc_win_en_change_multiple_wx`, blob and DMG-B
  images differ by 3 pixels (rows 16 and 44). Not analysed further.
- **gb-c:** 40 pixels from the DMG-B image (and SameBoy too); a gb-c and
  SameBoy question independent of the revision. Researched in phase 12
  (`phase-12.md`, D25): the 40 pixels are where clearing `LCDC.5` lands,
  a clock earlier on both photographs than in SameBoy, and the 3 pixels
  between the revisions are the column a late window start loses on the
  DMG-B and keeps on the blob. Both pictures pass.

### 4. The first visible pixel of a line (not a revision difference)

- **What:** in two tests, gb-c, SameBoy and docboy draw column 0 of some
  lines dark where the hardware shows it light: Mealybug
  `m3_lcdc_bg_en_change` (DMG-B, 4 pixels, rows 19-22) and AGE `m3-bg-bgp`
  (DMG-C, 2 pixels, rows 9 and 21). Only column 0 differs; pixel 1, on the
  same clock, behaves as gb-c and SameBoy model it.
- **Not a revision difference:** the DMG-B photo and image (Mealybug), the
  DMG-C image (AGE) and Mealybug's blob image all show the light column 0.
- **Measured (2026-12-04, gb-c instrumented outside the repository):** the
  informative cases are a register changing between pixel 0's dot and the
  next one. `BGP` `$FF` to `$E4` (AGE rows 9, 21): the hardware shows the
  new, light value. `BGP` `$E4` to `$FF` (AGE rows 32, 44): it shows the
  old, light value. `LCDC.0` cleared (Mealybug rows 19-22): it shows the
  new value, background off. With the register unchanged over both dots,
  column 0 is dark as expected (AGE rows 8, 16-20; Mealybug row 27).
  "Pixel 0 reads the registers one dot later" fixes rows 9, 21 and 19-22
  but breaks AGE rows 32 and 44, so it is ruled out.
- **Candidate rule (not adopted):** pixel 0 leaves with the bitwise AND of
  its two colour bits (the `LD0`/`LD1` pins) on its own dot and on the next
  one: it is dark only if it is dark on both. Tried outside the repository,
  both tests pass with 0 differing pixels and every non-held-out test
  passes except `sameboy_frames_objects-tall`, a synthetic ROM pinned to
  SameBoy that toggles `LCDC.0` at pixel 0. The same rule covers the
  pixel 0 part of SameBoy's `LCDC.1` case (`sm83_cpu.c:230-232`, part of
  `docs/HACKS.md`, H1): without that part, Mealybug `m3_lcdc_obj_en_change`
  and `_variant` still pass, and only the SameBoy-pinned
  `sameboy_frames_objects-lcdc1-*` ROMs fail.
- **Hint from the die, not proof:** in GateBoy (aappleby/metroboy
  `36797ad`, gate-level from DMG-CPU B die shots), the LCD clock (`CP`,
  pin 53) has two sources: one pulse when the fine scroll ends (`POVA`,
  page 27) and the regular clock from pixel count 9 on (`TOBA`, gated by
  the `WUSA` latch, page 21), so column 0 is captured by a different pulse
  from the other 159 (`src/GateBoyLib/GateBoyLCD.cpp:275-282`). The data
  pins are the palette output inverted, with no register
  (`GateBoyPixPipe.cpp:640-702`); the panel model its author left commented
  out samples them with a NOR latch (`GateBoyLCD.cpp:284-295`), which over
  a window would give the AND above. Run on both ROMs, GateBoy does not
  reproduce the hardware's column 0 (it captures it about 8 dots early),
  and its CPU, a guess by its author, lands writes 1 dot off in places: it
  cannot settle the question.
- **Evidence gap:** four boundary cases, all with shades 0 and 3; the AND
  is not told apart from "the lighter shade wins", and no document (Pan
  Docs, GBCTR) describes the rule. A test changing `BGP` to shades 1 and 2
  at pixel 0's boundary would.
- **gb-c:** SameBoy's model until phase 12 (maintainer's decision,
  2026-12-04). Adopted in phase 12 for the DMG-0, the DMG-B and the DMG-C,
  after it was measured again on `main` and on the local commercial ROMs
  (maintainer's decision, 2026-12-11; `docs/research/phase-12.md`, M7,
  D19).

### 5. Palette writes in the middle of a line (instance dependent)

- daid `ppu_scanline_bgp`: the shootout accepts three DMG pictures,
  "hardware and instance dependent". gb-c is judged by the one SameBoy
  (DMG-B) produces, `_1` (`docs/research/phase-4.md`, D5); docboy produces
  the same one. Which revision or unit produced `_0` and `_2` is not known.
- Gambatte `dmgpalette_during_m3` (2026-12-14 and 2026-12-21): seven ROMs
  (`dmgpalette_during_m3_3`, `_4`, `_5`, `lycint_dmgpalette_during_m3_3`
  and `_4`, `scx3/dmgpalette_during_m3_4` and `_5`) fail on every DMG
  model gb-c has, as on SameBoy, and are registered `EXPECT fail`
  (`tests/roms/gambatte.cmake`). Each writes `BGP` `$00` and then `$FF`
  from the mode 2 interrupt, one M-cycle later in each ROM. Gambatte's
  console (a DMG-CPU-08) shows the `$FF` to `$00` change one dot earlier
  than gb-c in the first ten or so columns, always on the dot where gb-c,
  as SameBoy, shows the old value ORed with the new one
  (`GB_CONFLICT_PALETTE_DMG`); the `$00` to `$FF` change at the end of the
  line matches. Tried outside the repository: without the OR, five of the
  seven pass, but Mealybug `m3_bgp_change` and `m3_bgp_change_sprites` (on
  the DMG-B and the DMG-C), AGE `m3-bg-bgp` (DMG-C), daid
  `ppu_scanline_bgp` and the four `sameboy_frames_palette-*` comparisons
  break; keeping the OR and landing the write one clock earlier passes the
  seven but breaks the eight Gambatte ROMs of the family that pass today
  and the same Mealybug and AGE pictures. The DMG-B and DMG-C references
  show the OR dot and Gambatte's unit does not, so what the LCD samples on
  the write's dot varies from one console to another, as the three
  accepted pictures of `ppu_scanline_bgp` above already suggest. **No
  mechanism: the seven stay `EXPECT fail` and are not to be tried again**
  without a new reference that tells the units apart, such as a DMG-B
  capture of one of these ROMs.
- vibeEmu (`vulcandth/vibeEmu` `ecee9df`) passes all of them, and its
  pass is no evidence against the above: it has a per-instance setting,
  `DmgBgpWriteSample` (`BitwiseOr`, its default, `Previous` and `Written`;
  `crates/vibe-emu-core/src/hardware.rs:26-52`, whose own comment says
  "the relative latch timing varies between individual Game Boys"), and
  its Gambatte runner alone switches it to `Written` and loads the
  DMG-08's WRAM dump before each DMG ROM
  (`tests/roms/gambatte/catalog.rs:290-299`), while its AGE runner keeps
  the OR. It chooses the sample by test suite, which anti-hack rules 2 and
  3 rule out in gb-c.

### 6. Echo RAM and power-on RAM (BullyGB)

- c-sp reports that its own DMG-C fails BullyGB's echo RAM test
  (`docs/research/phase-4.md`, findings). gb-c passes it as SameBoy's DMG-B.
  Power-on RAM contents also vary per unit (D6).
- gbmicrotest `poweron_oam_000`, `_005`, `_070`, `_119`, `_184` and `_233`
  (2026-12-21): each reads `$FE35` at a cycle where OAM is not locked and
  fails if the byte is `$FF`, so it judges the power-on contents of its
  author's OAM, which no boot ROM writes. gb-c draws SameBoy's DMG-B
  power-on pattern (`src/core/gb.c`, `power_on_ram()`), which leaves `$FF`
  there; the seven `poweron_oam` ROMs at locked cycles expect `$FF` and
  pass. Like power-on RAM, the OAM's contents belong to one console and
  no mechanism explains them, so the six **stay `EXPECT fail`**
  (`tests/roms/gbmicrotest.cmake`), as AGE's two OAM tests do
  (`docs/research/phase-12.md`, D18), and are not to be tried again.
  vibeEmu (`ecee9df`) and nubo (`208abe8`) pass them only because they
  start with the OAM all zeros (vibeEmu: `Ppu::new`,
  `crates/vibe-emu-core/src/ppu.rs:618`): a choice of contents, not a
  mechanism, and one that SameBoy's DMG-B pattern does not share.

### 7. Not a revision difference: the OAM corruption bug

- It affects every DMG revision, the MGB and the SGB, and not the CGB or
  the AGB, even in DMG mode (`docs/ROADMAP.md`, phase 5). It is a model
  difference, not a DMG revision one; listed here so it is not mistaken
  for one.

### 8. `SCX` lands in two steps (DMG-C)

- **What / evidence** (2026-12-22): Gambatte
  `scx_during_m3/scx_0761c0/scx_during_m3_2` and `_3`, judged on its
  DMG-CPU-08 pictures. The mode 2 interrupt writes `SCX` = `$07`, `$61`
  and `$C0`; in `_3` (and on line 0 in `_2`) the `$61` lands on the first
  dot the pixel pipeline throws a pixel of the first tile away. With `SCX`
  landing whole 2 clocks before the M-cycle, as SameBoy's DMG has it
  (`GB_CONFLICT_SCX_DMG_AND_CGB_DOUBLE`, `Core/sm83_cpu.c:302-306`), the
  comparison of that dot already reads fine scroll 1 where the counter
  holds 1, the discard ends there and the row starts 6 pixels early. The
  picture shows no such row.
- **Mechanism:** `SCX` has two readers. The fetcher reads bits 3 to 7 for
  the map column when it fetches a tile's map entry; the pixel pipeline
  compares bits 0 to 2 with its counter on every pixel it throws away.
  The two lands a clock apart: bits 3 to 7 two clocks before the M-cycle
  and bits 0 to 2 one clock before. nubo (`208abe8`) models its only DMG
  this way (`WriteTiming::DmgScx`, `write_timing.rs:244`), and the
  project's own research of 2026-12-14 reached the same split.
- **Why the DMG-C only:** landing the whole of `SCX` a clock later passes
  the two ROMs but breaks Mealybug `m3_scx_high_5_bits`, photographed on
  a DMG-B and on the blob, so the high bits stay. For the low bits the
  only reference is Gambatte's console, which lands `LCDC`'s fetcher bits
  and `SCY` as gb-c's DMG-C does (2, above); Mealybug's
  `m3_scx_low_3_bits` passes on both models with either landing, so no
  DMG-B reference shows it, and the DMG-B changes only with evidence from
  a DMG-B (`AGENTS.md`). A difference from SameBoy of kind (b), on a
  model SameBoy does not have.
- **gb-c:** `src/core/write_land.c`, the DMG-C's `SCX`; the unit test
  "DMG-C SCX fine bits land a clock later" and the two ROMs' `@dmg-c`
  rows turn red without it. No test registered on the DMG-C before
  changes its verdict.

### 9. The window at `WX` = 166 carried to the next line (DMG-C)

- **What / evidence** (2026-12-22): Gambatte's six
  `window/on_screen/wxA6_*` ROMs that turn `LCDC.5` off and on again
  (`late_we_reenable_1` to `_3`, `weoff_at_xposA6`, `wy01_weoff_ly02`,
  `wy01_weoff_ly02_weon_ly60`), on its DMG-CPU-08 pictures. With `WX` =
  166 the window never starts inside a line; SameBoy starts the next line
  on it if `LCDC.5` is set as mode 3 ends (`Core/display.c:2077-2087`),
  and marks the case with a TODO (`:1874-1878`, "seems to activate the
  window during HBlank"). In the pictures a line whose mode 3 ended with
  `LCDC.5` clear still starts the next one on the window when the bit is
  set again in HBlank or mode 2, and the window's line counter then
  advances by 2 a line.
- **Mechanism,** as Gambatte holds it (`win_draw_start` against
  `win_draw_started`, `libgambatte/src/video/ppu.cpp`, `plotPixel()`,
  `PPU::setLcdc()`, `M3Start::f0()`) and vibeEmu after it
  (`dmg_window_start_pending`, `crates/vibe-emu-core/src/ppu.rs:3297-3308`,
  `:5015-5025`, `:5219-5224`; `ecee9df`): the match at `WX` = 166 leaves a
  request whatever `LCDC.5` holds; the next mode 3 reads `LCDC.5` as its
  fetch starts, and with the bit set the line is the window's from its
  first pixel and the counter advances, while with it clear the request
  is lost; setting `LCDC.5` while a request waits clocks the counter
  once more; the counter starts over as line 0 starts, so a request that
  crosses VBlank shows the window's row 0 whatever was clocked in
  between (`weoff_at_xposA6`'s handler also runs on line 144).
- **Against SameBoy:** with `LCDC.5` left alone the two agree on every
  line, since SameBoy's advance as mode 3 ends is the request's advance as
  the next fetch starts. SameBoy's extra advance at the match itself on
  the first line, with `LCDC.5` set and the window not yet started
  (`display.c:1874-1878`), stays on every model: Gambatte's `wxA6_3`,
  `wxA6_scx7` and `wxA6_wy01` show it. The project's research of
  2026-12-14 read that as Gambatte and SameBoy disagreeing on the counter;
  they do not, their counters only start from different values.
- **Why the DMG-C only:** the evidence is Gambatte's console again, and
  SameBoy's DMG, the DMG-B's oracle, fails the six. The MGB, the SGB and
  the SGB2 keep SameBoy's too. A difference from SameBoy of kind (b), on
  a model SameBoy does not have.
- **gb-c:** `src/core/ppu.c`, `mode3_end()`, `window_carry()`,
  `write_lcdc()` and `start_frame()`; the request is a third value of
  `wx_triggered` (`PPU_WX_REQUESTED`, `ppu.h`), so a state keeps its
  bytes; a state holds a request only outside mode 3, and a load
  refuses one inside it. Unit tests "DMG-C WX 166 request", "... after
  the match", "... steady" and "... crosses VBlank", and the six ROMs'
  `@dmg-c` rows.
- **Left out:** the DMG-C's 2-dot gap between the mode 2 and the `LYC`
  requests (gbmicrotest `lyc1_int_if_edge_c`), a change of its own (10).

With 8 and 9, the only Gambatte pictures gb-c's DMG-C fails are the
eight `dmgpalette_during_m3` ROMs of 5.

### 10. The `LYC` comparator 2 dots after the mode 2 condition (DMG-C)

- **What / evidence** (2026-12-21): gbmicrotest's `lyc1_int_if_edge_a`
  to `_d` sweep the clear of `IF` a cycle at a time across the `STAT`
  request of `LYC` = 1, and `oam_int_if_edge_a` to `_d` the same sweep
  across line 2's mode 2 request, with the same clear and the same read,
  so the `IF` write's landing cancels out between them. Counted within
  each line, the `LYC` request lands one write M-cycle later than the
  mode 2 one. SameBoy compares `LY` 1 dot after the mode 2 condition
  rises (`Core/display.c:1774-1798`), so the two land in the same
  M-cycle and it fails `lyc1_int_if_edge_c`, as the DMG-B and the CGB-E
  of gb-c do. The suite was checked on a `DMG-CPU-08`, "a DMG-CPU B or a
  DMG-CPU C" (the table above).
- **Mechanism,** as nubo (`208abe8`, `gpu/stat.rs`, `LYC_COMPARE_DOT`
  and `DMG_OAM_SOURCE_LAST_DOT`) and vibeEmu (`ecee9df`, `ppu.rs`,
  `oam_irq_lead`) hold it, the two emulators that pass the sweep: the
  comparator has no value for 2 dots as the line changes, and the mode 2
  condition holds until it has one, so the `STAT` line does not drop
  between the two. Delaying the comparator alone breaks Mooneye
  `stat_irq_blocking` on every DMG model: with every select bit set and
  `LYC` = next line, the line dropped in the gap and rose again with a new
  request. `STAT.2` moves with the comparator. How long the mode 2 pulse
  lasts beyond the comparator no registered test tells (nubo holds it 5
  dots, vibeEmu 3); gb-c drops it as the comparator sees the line, as
  SameBoy does a dot earlier.
- **Why the DMG-C only:** the suite's console is a B or a C and the
  DMG-B changes only with evidence from a DMG-B (`AGENTS.md`); the other
  `DMG-CPU-08` reference of the table, AGE's, carries a C, and gb-c's
  DMG-C is the model of what the `DMG-CPU-08` references show, as in 2, 8
  and 9 (maintainer's decision, 2026-12-21, option B of the project's
  research). The DMG-B, the DMG-0, the MGB, the SGB and the SGB2 keep
  SameBoy's gap of 1, and `sameboy_compare_stat-write-edge` (DMG-B) is
  unchanged. A difference from SameBoy of kind (b), on a model SameBoy
  does not have.
- **Line 0:** the comparator already holds 0 from line 153, so the mode
  2 condition has nothing to wait for and keeps the DMG-B's single dot.
  The sweeps reach lines 1 and 2 only and no registered test tells the
  two apart; this follows the mechanism, not a measurement (maintainer's
  decision, 2026-12-22).
- **gb-c:** `src/core/ppu.c`, `DOT_DMG_C_LYC` and `dmg_c_late_lyc()` in
  `visible_event()`; the comparator and the end of the mode 2 condition
  move a dot later on the DMG-C's lines 1 to 143. The unit test "DMG-C
  LYC gap of 2 dots" and
  `gbmicrotest-lyc1-int-if-edge-c@dmg-c` turn red without it; the other
  seven `@dmg-c` rows of the two sweeps (`tests/roms/gbmicrotest.cmake`)
  pass either way and stand as the control. On the DMG-B
  `lyc1_int_if_edge_c` stays `EXPECT fail`.
- **Left out:** the CGB-E fails `lyc1_int_if_edge_c` too, and nubo and
  vibeEmu use a gap of 2 on the CGB as well; the test names "dmg, ags",
  and an AGS is an AGB, so that waits for phase 16's dossier. No CGB
  reference allows touching the CGB now.

## The MGB's OAM DMA held by HALT

A model difference, not a DMG revision one: the MGB alone has it.

- **Test:** Mooneye `madness/mgb_oam_dma_halt_sprites`, verified on an MGB
  only, with a picture taken on one. It starts an OAM DMA, halts with no
  interrupt enabled while the transfer writes OAM byte 2, and leaves the
  PPU drawing. Its source says a DMG shows "a different sprite", a CGB
  none and an AGB another one.
- **What the MGB shows:** one object whose Y and tile are
  `(old | new) & $FC` and whose X and attributes are `next | new`: `new` is
  the byte the transfer brings (`$1A`), `old` the byte it replaces (`$30`)
  and `next` the one after it (`$40`).
- **How gb-c models it** (`src/core/ppu.c`, `dma_held`; maintainer's
  decisions, 2026-12-21 and 2026-12-22): `HALT` stops the transfer's clock
  inside a copy, so the word being written stays selected and the byte the
  transfer brings stays on the OAM's lines with it. While it lasts, the
  PPU's every OAM read gives that word, the even byte for Y and the tile,
  the odd one for X and the attributes, each ORed with the byte brought,
  and the even byte's two low bits read 0. The scan selects from what it
  reads, as it does with no transfer. Nothing is written to OAM: the copy
  ends when the CPU wakes, as before. The word is the one SameBoy's
  `oam_read` already gives during a transfer (`Core/display.c:595-609`);
  the OR and the selection are new. Only a transfer between its first
  copy and its last (`dest` 1 to `$9F`) is held, since the test shows no
  other case. `STOP` has none: a DMG family's PPU does not run in STOP
  mode, so it reads no OAM there. The ROM halts on an even byte, byte
  2, alone. Halted on an odd byte the model takes the bytes by their
  place in the word, so the even one is the byte just copied; the
  author's terms, "the byte that was supposed to be replaced" and "the
  next byte", could be read otherwise there, and nothing shows which is
  right: that case is the model's own, not verified on hardware.
- **Source read:** vibeEmu (`crates/vibe-emu-core/src/mmu.rs`,
  `set_dma_halted`, and `ppu.rs`, `oam_read_for_ppu`, at `ecee9df`), which
  passes the test with this model; read as a source by the maintainer's
  decision of 2026-12-21, never copied.
- **Difference from SameBoy, kind (b):** SameBoy's MGB selects no object
  while a halted CPU freezes a transfer (`Core/display.c:621-629`, "unit
  specific" on a DMG) and fails the test; gb-c's did the same until this
  change. The other models keep SameBoy's behaviour. The comparison
  `sameboy_frames_mooneye_mgb_oam_dma_halt_sprites@mgb` is held to the
  first frame that differs.
- **What is not modelled, and why.** The test's source says the object
  shows only when some OAM entry holds four bytes in the ranges
  `$98`-`$9F`, `$00`-`$A7`, `$09`-`$9F` and `$00`-`$A7`, wherever it is in
  OAM, and that with none "the data will have no effect". Its author gives
  no mechanism, the picture has such an entry and so shows only that case,
  and no test turns red without the condition. vibeEmu copies the four
  ranges as a check of OAM's contents. gb-c leaves them out (maintainer's
  decision, 2026-12-22): they would be a table of observed results (anti-hack
  rule 2). So gb-c's MGB draws the object where, by the author's notes, an
  MGB with no such entry draws none. One reading of the ranges, not
  checked on hardware: with 8-line objects, `$98`-`$9F` are the Y values
  that reach line 143, the last one drawn before the transfer starts in
  the vertical blank, `$09`-`$9F` the Y values that reach any visible line,
  and `$00`-`$A7` the X values on the screen. The mask `$FC` is as the
  author observed it ("Why & $FC? I have no idea") and the picture shows
  it: without it the object would be 2 lines lower, with tile `$3A`.
- **What would change it:** a test, or a capture of an MGB, that shows the
  case with no enabling entry, or the DMG's "different sprite" with its
  values.

## Mooneye: the four revisions and the MGB behave alike

Gekkio runs every Mooneye test by hand on one DMG of each revision
(DMG-CPU, A, B and C), an MGB, an SGB and an SGB2 (Mooneye README,
"Hardware testing"). Only three tests tell DMG revisions apart, all of the
boot: `boot_div-dmg0`, `boot_hwio-dmg0` and `boot_regs-dmg0` against the
`-dmgABC` and `-dmgABCmgb` versions. No test tells A, B and C apart; the
rest of `acceptance/` (`-GS` or no suffix) passes on all four. The MGB has
`boot_regs-mgb` (A = `$FF`, Pan Docs "Power Up Sequence") and
`madness/mgb_oam_dma_halt_sprites`, verified on an MGB only (the section
above). Gekkio's
emulator, mooneye-gb, models `Dmg0`, `Dmg` and `Mgb` by swapping the boot
ROM and nothing else (`core/src/config/model.rs`). The differences found so
far are finer than Mooneye measures: the PPU edges above, and SameBoy's MGB
cases (`Core/memory.c:207`, `:245`, `:1607-1615`; `Core/sm83_cpu.c:230`;
`Core/apu.c:2101`; power-on RAM in `Core/gb.c`, `reset_ram()`). SameBoy's
author emulates his Game Boy Light as the MGB (`Core/apu.c:2097`).

## Decisions of 2026-12-10

The maintainer decided, question by question:

1. **Scope:** a phase of its own, phase 12, with the model as state the
   core holds (`gb_model`) and test lists that name the models their
   references were verified on. It adds the MGB and the DMG-0 (boot ROM
   and post-boot state). The DMG-A is a name for the DMG-B, since no test
   tells them apart.
2. **DMG-C:** in phase 12, with differences 1 and 2 above. It must pass
   every reference taken on a DMG-C device at once (AGE `-dmgC`, c-sp's
   Blargg images, Mealybug's blob images), and the DMG-B does not change.
   The open risk: if a DMG-B is ever shown to behave as difference 2, the
   case belongs to the DMG-B and SameBoy's model is wrong there.
3. **Rule for models** (`AGENTS.md`): a behaviour enters a model other
   than the DMG-B only when a hardware reference of that model shows it,
   as a mechanism that depends on the model. The DMG-B changes only with
   DMG-B evidence. Oracles: SameBoy for the DMG-B and the MGB; Pan Docs and
   mooneye-gb for the DMG-0; for the DMG-C its hardware references, with
   docboy for information only.
4. **Order:** models and revisions in phase 12, SGB and SGB2 in phase 13,
   then Game Link, the Four Player Adapter, the Printer and the Camera
   (14–17; on 2026-12-12 the CGB and the AGB moved ahead of the last three, `docs/ROADMAP.md`). The SGB2's link connector gets its peer in phase 14.
5. **Hacks and the shootout:** the aim is to pass as much of
   GBEmulatorShootout as possible: a mechanism first, a model second, and
   a rule 8 hack only as the last step, every hack behind one `GB_HACKS`
   switch so CI measures what passes without them (`AGENTS.md`, rule 8).

Evidence still worth gathering for phase 12's dossier: the die under
Mealybug's blob; a DMG-B capture of one of difference 2's seven tests; the
revision of docboy's test device; AGE's `oam-read-dmgC-cgbBC` and
`oam-write-dmgC`, which gb-c and SameBoy fail and SameBoy calls
"extremely revision and instance specific" (`Core/memory.c:206`), as a
DMG-C candidate.

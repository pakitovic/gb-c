# DMG SoC revisions — collected notes

**This is a research note, not a dossier decision and not a phase.** gb-c
emulates one DMG, the DMG-B (`AGENTS.md`; SameBoy's `GB_MODEL_DMG_B`). This
file collects what the project has learnt about the other DMG revisions, so
that the evidence is in one place if the maintainer ever decides to emulate
them (maintainer's note of 2026-12-04: maybe as research once the emulator
is mature, after the frontend, checking first which tests exist). Every
entry says where it comes from and how sure it is.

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
| AGE | `*-dmgC.png`, `-dmgC` names | DMG-CPU C, on a `DMG-CPU-08` board | c-sp; `docs/ROADMAP.md`, phase 5 |
| c-sp v7.0 (Blargg images) | `*-dmg.png` | DMG-C (`DMG-CPU-08`) | `docs/ROADMAP.md`, phase 5 |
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
  tests stay red, recorded as a revision difference. Candidate model for a
  DMG-C if it is ever emulated.

### 3. Window enable toggled several times in a line (blob vs DMG-B)

- **What / evidence:** `m3_lcdc_win_en_change_multiple_wx`, blob and DMG-B
  images differ by 3 pixels (rows 16 and 44). Not analysed further.
- **gb-c:** 40 pixels from the DMG-B image (and SameBoy too); a gb-c and
  SameBoy question independent of the revision.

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
- **gb-c:** SameBoy's model (maintainer's decision, 2026-12-04); the two
  tests stay red. The rule is a candidate mechanism if new evidence
  appears.

### 5. Palette writes in the middle of a line (instance dependent)

- daid `ppu_scanline_bgp`: the shootout accepts three DMG pictures,
  "hardware and instance dependent". gb-c is judged by the one SameBoy
  (DMG-B) produces, `_1` (`docs/research/phase-4.md`, D5); docboy produces
  the same one. Which revision or unit produced `_0` and `_2` is not known.

### 6. Echo RAM and power-on RAM (BullyGB)

- c-sp reports that its own DMG-C fails BullyGB's echo RAM test
  (`docs/research/phase-4.md`, findings). gb-c passes it as SameBoy's DMG-B.
  Power-on RAM contents also vary per unit (D6).

### 7. Not a revision difference: the OAM corruption bug

- It affects every DMG revision, the MGB and the SGB, and not the CGB or
  the AGB, even in DMG mode (`docs/ROADMAP.md`, phase 5). It is a model
  difference, not a DMG revision one; listed here so it is not mistaken
  for one.

## If revisions are ever emulated

- **When:** not now (maintainer, 2026-12-04). Maybe as research once the
  emulator is mature, after the frontend (phase 9), starting with an
  inventory of the tests that exist per revision.

- **Model first, tests second:** the revision is state the hardware has (a
  `gb_model` value), and each difference is a landing point or a step that
  depends on it, never on the test.
- **Evidence to gather first:** which die each reference device has (the
  Mealybug blob, the AGE and c-sp DMG-C boards); photos or captures of the
  Mealybug `m3_lcdc_*` tests on a packaged DMG-CPU B or C; Mooneye's
  revision-suffixed tests.
- **Oracles:** SameBoy models one DMG (`GB_MODEL_DMG_B`); docboy matches the
  Mealybug blob; neither models more than one DMG revision.
  `tools/docboy-compare` runs docboy beside gb-c on demand, instruction by
  instruction or frame by frame (informative only; its README).

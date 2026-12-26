# Phase 12 research dossier — Models and revisions

This is the phase 12 dossier required by the phase cycle in `AGENTS.md`. It
is written before any phase 12 code and reviewed by the maintainer first.
It describes how the model becomes state the core holds, what each of the
three new models (the DMG-0, the DMG-C and the MGB) changes and on what
evidence, how the test lists name the models their references were verified
on, the measurements taken for this dossier, and the decisions proposed to
the maintainer (D-numbers, decision log at the end). It builds on the
collected notes `docs/research/dmg-revisions.md`, which stay in place as the
record of what is known about each revision; this dossier cites them and
does not repeat their evidence.

**Status: reviewed, 2026-12-11.** D1–D6 were taken by the maintainer on
2026-12-10 and 2026-12-11. Q1–Q7 were put to the maintainer one at a time
and are decided (D18–D24). D7–D17 were proposed here and confirmed one at
a time when the phase 12 code started, D15 with an amendment (decision
log). The held-out run and the closing review are at the end ("Held-out
run", "Closing review"). Phase 12 closed by the maintainer, 2026-12-12.

Metaphor: until now gb-c was one instrument, tuned to one reference
recording (SameBoy's DMG-B). This phase turns it into a small family of
instruments built on the same body. Each new one differs by a few named
parts (a boot ROM, a landing point, a delay), and each part is fitted only
when a recording made on that very instrument shows it. The first
instrument is not retuned to make the others easier to build.

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| SameBoy | `ea667ad79aa28409f034b1fd6da7304e1844750d` | The DMG-B and the MGB (`GB_MODEL_MGB`); every use of `gb->model` in `Core/` was read for this dossier |
| docboy | `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | Information only for the DMG-C (`AGENTS.md`, rule for models); its `tests/config/dmg.json` |
| c-sp game-boy-test-roms | v7.0 (SHA-256 `b9a9d7a1…3832c`) | Mooneye, AGE, Mealybug, Blargg images, each suite's `game-boy-test-roms-howto.md` |
| GBEmulatorShootout | `e7e6d80768bfea8139bfe1fb51e53acb508ab27a` | Which models it judges (`test.py`, `testroms/mooneye.py`, `testroms/mealybug.py`) |
| Pan Docs | "Power Up Sequence" | The DMG-0's and the MGB's registers at `$0100` |
| Mooneye README | "Test naming", "Hardware testing" | Which revisions each test passes on |
| mooneye-gb | `core/src/config/model.rs` | `Dmg0`, `Dmg`, `Mgb` as a boot ROM swap |
| Boot ROMs | `dmg0_boot.bin` SHA-256 `26e71cf01e301e5dc40e987cd2ecbf6d0276245890ac829db2a25323da86818e`; `mgb_boot.bin` SHA-256 `a8cb5f4f1f16f2573ed2ecd8daedb9c5d1dd2c30a481f9b179b5d725d95eafe2` | Fetched, never stored (`AGENTS.md`, rule 10); the gbdev URLs are checked when the lists are written |

## Where gb-c stands

Measured on `main` at `b4e8586`, preset `dev` with the SameBoy comparisons
on, 2,014 tests registered.

- **One model.** `gb_model` has one value, `GB_MODEL_DMG_B`
  (`include/gb/gb.h`); `gb_init()` refuses any other and `gb_core_t` keeps
  no model. `gb-romtest --model` and `gb_rom_test(MODEL …)` exist and
  accept only `dmg-b`. A save state writes the model as a constant and
  refuses another (`src/core/state.c`; `docs/research/phase-11.md`, D9).
  `tools/sameboy-compare` builds both cores as DMG-B.
- **The boot ROM alone carries the DMG-0 and the MGB's registers.** Run on
  today's core, unchanged, with `dmg0_boot.bin`: Mooneye `boot_regs-dmg0`,
  `boot_div-dmg0` and `boot_hwio-dmg0` pass. With `mgb_boot.bin`:
  `boot_regs-mgb` passes. This is what mooneye-gb models and nothing more.
- **`mgb_oam_dma_halt_sprites`** (Mooneye `madness/`, verified on an MGB
  only, no `LD B,B`): judged by frame with the MGB boot ROM on today's
  core, 18 pixels from its `_expected.png`. Not analysed; a held-out
  candidate (Q7).
- **The DMG-C variant, tried outside the repository** (5 lines in
  `bus.c`: `SCY` lands 2 clocks early; `LCDC.2`, `.3`, `.4` and `.6` land
  with the first of `LCDC`'s two steps; that first step no longer ORs
  bit 0, so `LCDC.0` lands whole with the second):

  | | DMG-B (main) | DMG-C variant |
  |---|---|---|
  | Mealybug, 24 `*_dmg_blob.png` references | 15 pass | **22 pass** |
  | The 7 tests of difference 2 | fail | pass, 0 pixels |
  | `m3_lcdc_bg_en_change` against the blob image | 228 pixels (the DMG-B picture) | 4 pixels, column 0, rows 19–22 |
  | `m3_lcdc_bg_en_change` against the DMG-B image | 4 pixels | 232 pixels |
  | `m3_lcdc_win_en_change_multiple_wx` | 40 pixels from the DMG-B image | 43 pixels from the blob image, 40 from the DMG-B one |
  | AGE (14), Blargg (43), gbmicrotest, Gambatte, docboy (679), Mooneye (95) | pass as registered | no change |
  | Tests pinned to SameBoy's DMG-B | pass | 12 fail: `test_ppu`, `sameboy_frames_window-sweep-8` to `-11`, `objects-lcdc0-1` to `-3`, `objects-scy`, `objects-tall`, `objects-window-1`, `-2` |

  Two readings. The variant is the blob's picture: with differences 1 and
  2 it reproduces 22 of 24 references, and the two left are the first
  pixel of a line and the unanalysed window case, neither a revision
  difference (`dmg-revisions.md`, 3, 4). And the two models are already
  told apart by tests on both sides: 12 SameBoy-pinned tests turn red if
  the DMG-C's landing leaks into the DMG-B, and 7 Mealybug tests turn red
  if it is missing from the DMG-C.
- **The first pixel of a line, tried outside the repository** on the
  DMG-B (`dmg-revisions.md`, 4: column 0 leaves with the AND of its shade
  on its own dot and on the next one), H1 left as it is:

  | | main | with the rule |
  |---|---|---|
  | Mealybug `m3_lcdc_bg_en_change` (DMG-B image) | 4 pixels | pass, 0 pixels |
  | AGE `m3-bg-bgp` | 2 pixels | pass, 0 pixels |
  | `sameboy_frames_objects-tall` | pass | differs from SameBoy at frame 1,009 |
  | The other 2,011 tests (ROMs, unit tests, states, audio, 84 frame comparisons) | pass as registered | no change |
  | Local commercial ROMs against SameBoy, on the maintainer's machine: 14 frame, 4 battery and 4 audio comparisons | pass | no change |

  Taking the pixel 0 case out of H1 as well, which the rule would cover
  for Mealybug's two `LCDC.1` tests, turns 13 more SameBoy comparisons red
  (`objects-lcdc1-e16` to `-e20`, `-p22` to `-p29`) and gains no test, so
  H1 stays whole. Not measured: the M161 Mani 4 in 1, compared with
  docboy by a tool that is off by default.
- **No comparison writes the fetcher's `LCDC` bits in mode 3.** The 12
  pinned tests see `SCY` and `LCDC.0`; none writes `LCDC.2`, `.3`, `.4` or
  `.6` in the middle of a line, so that part of the DMG-B's landing is
  pinned by no test today (`mealybug-docboy-experiment`, 2026-12-07). D6
  closes it.
- **Budgets.** `bus.c` and its header hold 970 of 1,000 lines, 215 of them
  the OAM corruption bug. The MGB's OAM cases and the DMG-C's landing both
  belong there and do not fit (Q5). PPU 1,757 of 4,000, APU 1,640 of
  2,500, joypad 192 of 250, `state.c` 571 of 600.

## Mechanisms in scope

### M1. The model as state

The model is chosen once, at `gb_init()`, by the frontend or the test
runner, and never changes while the core lives; it is never guessed from
the ROM (`AGENTS.md`). `gb_core_t` holds it, a save state writes it and a
state of another model is refused (`phase-11.md`, D9). SameBoy does the
same with `gb->model` (`Core/model.h`), and reads it at the point of each
mechanism.

### M2. Boot ROMs and the state at `$0100`

| Model | Boot ROM | At `$0100` (Pan Docs, "Power Up Sequence") |
|---|---|---|
| DMG-0 | `dmg0_boot.bin`: checks the logo and the header checksum before it shows anything, blinks on failure, no ® | A `$01`, F `$00`, BC `$FF13`, DE `$00C1`, HL `$8403`; `DIV` `$18` |
| DMG-A, -B, -C | `dmg_boot.bin` | A `$01`, F from the header checksum, BC `$0013`, DE `$00D8`, HL `$014D`; `DIV` `$AB` |
| MGB | `mgb_boot.bin`: `dmg_boot.bin` with A `$FF` (SameBoy `BootROMs/dmg_boot.asm:122`, `BOOTUP_A_MGB`) | as the DMG but A `$FF` |

gb-c runs the official boot ROM itself and also starts at `$0100` without
one, in a committed post-boot state taken from SameBoy and regenerated by
a test (`docs/research/phase-1.md`, D5; `phase-3.md`, D6; `phase-4.md`,
D9). SameBoy can give that state for the MGB; it has no DMG-0 (Q3).

### M3. The MGB, as SameBoy models it

Every use of `gb->model` in SameBoy's `Core/` that tells the MGB from the
DMG-B, found by reading all of them. Two were not in the notes (marked
new).

| # | Mechanism | DMG-B | MGB | SameBoy |
|---|---|---|---|---|
| a | Power-on WRAM | random, ANDed or ORed by address bit 8 | plain random | `Core/gb.c`, `reset_ram()` |
| b | Power-on wave RAM | three draws ANDed or ORed | two draws | same |
| c | OAM bug, read, rows with `(row & $18) == 0` | a pattern per row (`$20`, `$40`, `$60`, the rest) | one pattern for all (`tertiary_read_3`), "rather simplified" | `Core/memory.c:207` |
| d | OAM bug, read, row `$40` | — | also copies the row to row 0 | `Core/memory.c:245` |
| e | OAM bug, read at the row `$A0` edge, address `& 7` in 0–1 (new) | bitwise majority | the read formula | `Core/memory.c:583` |
| f | `JOYP` selection switch delay | 24 or 48 clocks, by transition | 16 clocks fewer on every transition, after one of them (SameBoy's case `$6`) takes 56 instead of 48 | `Core/memory.c:1607-1615` |
| g | `LCDC.1` cleared at pixel 0 | lands one clock early (`docs/HACKS.md`, H1) | no pixel 0 case | `Core/sm83_cpu.c:230` |
| h | CH3 retrigger corruption | first byte copied when the offset is below 4 | always the source-byte corruption | `Core/apu.c:2101` |
| i | Window started at `WX` = pixel + 6: the screen loses a column ("LCD-PPU horizontal desync") (new) | yes | no | `Core/display.c:1904` |

Power-on HRAM and OAM are the same on both. SameBoy's author emulates his
Game Boy Light as the MGB (`Core/apu.c:2097`) and calls (c) and (h)
instance dependent; they enter as phase 5's and phase 8's fixed variants
did (`phase-5.md`, D7, D11; `phase-8.md`, decision 9). The MGB's border
(`Core/gb.c:131`) belongs to SameBoy's frontend and is out.

### M4. The DMG-0

No evidence of any difference from the DMG-B besides the boot ROM: Gekkio
runs every Mooneye test on a DMG-CPU, and only the three `boot_*-dmg0`
tests tell it apart (`dmg-revisions.md`, "Mooneye"). mooneye-gb's `Dmg0`
is a boot ROM swap. So the DMG-0 is the DMG-B's mechanisms with its own
boot ROM and post-boot state, and nothing else enters without a DMG-0
reference (`AGENTS.md`, rule for models).

### M5. The DMG-C

Two differences from the DMG-B, both shown by photographs of the blob
(`dmg-revisions.md`, 1 and 2; maintainer's decision, 2026-12-10):

1. **`LCDC.0` set without the OR step.** On the DMG-B a write to `LCDC`
   reaches the PPU in two steps: 2 clocks before its M-cycle the old value
   ORed with the new bit 0, and 1 clock before the whole value
   (`phase-4.md`, D8). On the DMG-C the first step does not carry bit 0:
   setting it is seen one dot later, clearing it at the same dot.
2. **The fetcher's bits one clock earlier.** `LCDC.2`, `.3`, `.4`, `.6`
   and `SCY` reach the fetcher 2 clocks before the M-cycle, where `SCX`
   already lands on both models, instead of 1.

Read together they are one statement about `LCDC`'s first step: on the
DMG-B it carries bit 0 (set only), on the DMG-C it carries bits 2, 3, 4
and 6. `LCDC.1` (with H1), `.5` and `.7` land alike on both, and Mealybug's
two `LCDC.1` tests, whose references are blob images, pass with H1
unchanged. Everything else is the DMG-B's, the boot ROM included.

Still failing on the variant, with a DMG-C reference: the first pixel of a
line (Mealybug `m3_lcdc_bg_en_change`, AGE `m3-bg-bgp`;
`dmg-revisions.md`, 4), `m3_lcdc_win_en_change_multiple_wx`, and AGE
`oam-read-dmgC-cgbBC` and `oam-write-dmgC` (Q1, Q2; D18, D19).

### M7. The first pixel of a line

Not a revision difference (`dmg-revisions.md`, 4): a DMG-B photograph
(Mealybug), a DMG-C device (AGE) and the blob all show column 0 light
where SameBoy and docboy draw it dark, when a register changes between
pixel 0's dot and the next one. The rule that fits the four boundary
cases: pixel 0 leaves with the bitwise AND of its two colour bits on its
own dot and on the next, so it is dark only if it is dark on both. A hint
from the die: the LCD clock's first pulse has a source of its own
(GateBoy, `POVA` against `TOBA`), so column 0 is captured differently
from the other 159. The gap: every case uses shades 0 and 3, so the AND
is not told apart from "the lighter shade wins".

### M6. Test lists that name their models

Each reference was taken on some device. Three kinds:

- **Verified on several models, named by the test** (Mooneye): the suffix
  says where it passes.
- **Verified on one known device:** Mealybug's `*_dmg_b.png` (DMG-B),
  AGE and c-sp's Blargg images (DMG-C), Mealybug's `*_dmg_blob.png`
  (a blob, read as a DMG-C by the maintainer's decision of 2026-12-10),
  Mooneye `-mgb` (MGB).
- **One device of unknown revision:** gbmicrotest (`DMG-CPU-08`, B or C),
  Gambatte (`dmg08`), docboy (not published).

Today the second and third kinds all run on the DMG-B under `AGENTS.md`'s
"compared with SameBoy first" rule. With models, a reference taken on a
DMG-C is judged on the DMG-C (Q4).

## How SameBoy, docboy and the shootout handle models

- **SameBoy:** one enum, `GB_MODEL_DMG_B` and `GB_MODEL_MGB` among the
  pre-CGB models, `DMG_0`, `DMG_A` and `DMG_C` named and commented out
  (`Core/model.h:12-15`). The model is read where each mechanism lives,
  as a comparison or a `switch`. A state of another revision of the same
  family is converted (`Core/save_state.c:366-374`).
- **docboy:** no model switch; one DMG, which reproduces the blob's
  pictures (it fails Mealybug's two DMG-B images). Its `dmg.json` runs
  Mealybug with the blob references and the `-dmgABCmgb` Mooneye tests,
  and no AGE test.
- **GBEmulatorShootout:** three models, DMG, CGB and SGB (`test.py`). Its
  Mooneye list comments out every `-dmg0`, `-mgb`, `-S`, `-sgb` and `-sgb2`
  test, and it judges all 24 Mealybug DMG tests by the blob images. So
  its "DMG" is closest to gb-c's DMG-C; which gb-c model is entered there
  is settled with the integrations, not here.

## Pitfalls gb-cycle hit (lessons only)

gb-cycle has one DMG and no model switch; it tuned that DMG against
references from different devices at once, which is how it came to patch
(`phase-4.md`, gb-cycle's lessons). The lesson taken: a reference is
judged on the model it was taken on, and a fix for one model's reference
never moves another model.

## Decisions

D1–D6 were taken by the maintainer before this dossier
(`dmg-revisions.md`, "Decisions of 2026-12-10"; `docs/ROADMAP.md`).

### D1. Scope

The model as state (`gb_model`), test lists that name their models, and
three models beside the DMG-B: the MGB, the DMG-0 and the DMG-C. The
DMG-A is a name for the DMG-B.

### D2. The DMG-C carries differences 1 and 2

M5. It must pass the references taken on DMG-C devices; the DMG-B does not
change.

### D3. Rule for models

`AGENTS.md`: a behaviour enters a model other than the DMG-B only when a
hardware reference taken on that model shows it, as a mechanism that
depends on the model, with a test that turns red without it. The DMG-B
changes only with evidence from a DMG-B.

### D4. Oracles per model

SameBoy for the DMG-B and the MGB; Pan Docs and mooneye-gb for the DMG-0;
the DMG-C's hardware references for the DMG-C, docboy for information.

### D5. Mechanism, then model, then hack

A test is made to pass by a mechanism first, by a model whose reference
shows the case second, and by a rule 8 hack behind `GB_HACKS` last. H1 and
H2 move behind the switch in a change of their own, outside this phase's
steps.

### D6. A synthetic ROM pins the DMG-B's fetcher bits against SameBoy

Maintainer's decision, 2026-12-11. `tools/sameboy-compare`'s synthetic PPU
ROMs (`ppu_rom.c`) gain a family that writes `LCDC.2`, `.3`, `.4` and `.6`
in the middle of mode 3, one ROM per bit, each toggling its bit and
setting it back at the write handler's sliding delay, over the object
picture so that the bit shows (8×16 objects for `.2`, two tile maps with
different tiles for `.3` and `.6`, the window on for `.6`, both tile data
areas filled differently for `.4`). They run as `sameboy_frames_*` on the
DMG-B, 1,700 frames from power-on, and must pass before any model code is
written: they pin SameBoy's landing, 1 clock before the M-cycle. They are
the DMG-B's guard for difference 2, as `objects-scy` already is for `SCY`:
with the DMG-C's landing on the DMG-B they turn red.

Proposed by this dossier:

### D7. `gb_model` in the API

`gb_model` gains `GB_MODEL_DMG_0`, `GB_MODEL_DMG_C` and `GB_MODEL_MGB`;
`GB_MODEL_DMG_B` keeps its value 1 and 0 stays invalid. `GB_MODEL_DMG_A`
is declared as an enumerator equal to `GB_MODEL_DMG_B`, so the alias costs
no code and a state saved under either name is the same state.
`GB_MODEL_MGL`, the Game Boy Light, is an enumerator equal to
`GB_MODEL_MGB` in the same way (D15, amended). The tools accept `dmg-0`,
`dmg-a`, `dmg-b`, `dmg-c`, `mgb` and `mgl`; the test lists name the four
models only, never an alias.

### D8. The model is read where the mechanism lives

`gb_core_t` holds the model (in `core.h`'s existing struct, one field) and
each unit compares it at the point of its mechanism, as SameBoy does. No
table of per-model parameters and no function pointers: the differences
are nine small cases for the MGB and one for the DMG-C, and a table would
hide which line of SameBoy each follows. None sits in a per-dot path
except (i), which is already inside the rare `WX` + 6 branch.

### D9. The core does not check which boot ROM it is given

`gb_load_boot_rom()` stays as it is: 256 bytes, any content. Pairing the
model with its boot ROM by SHA-256 is the frontend's and the test lists',
as in phase 9. A core given another model's boot ROM runs it, as the
hardware would with another chip's ROM.

### D10. Power-on RAM for the DMG-0 and the DMG-C

The DMG-B's pattern for both. Nothing shows another, and BullyGB's echo
RAM failure on c-sp's DMG-C is one unit's (`dmg-revisions.md`, 6). The MGB
takes SameBoy's (M3, a and b), checked by `sameboy_power_on_ram` run on
that model.

### D11. The hacks on the new models

H1 and H2 apply to the DMG-0 and the DMG-C as to the DMG-B: the DMG-0 has
no evidence of its own, and the DMG-C's own references (Mealybug's two
`LCDC.1` tests, blob images) pass with H1. The MGB takes H1 without its
pixel 0 case (M3, g) and H2 as SameBoy applies it. `docs/HACKS.md` records
this per model.

### D12. Every MGB case with a comparison against SameBoy's MGB

`tools/sameboy-compare` gains `--model`, building both cores as that model
with its boot ROM. Each case of M3 gets the test that turns red without
it, reusing what its phase built: the power-on RAM comparison (a, b);
phase 5's synthetic ROM that reads OAM and runs IDU cycles at every
M-cycle of mode 2, and the Blargg `oam_bug` singles (c, d, e); a unit test
for the selection delay citing its line, as phase 6's (f);
`sameboy_frames_objects-lcdc1-e16` to `-e20` (g); `sameboy-compare audio`
on Blargg `dmg_sound` 10 and a unit test (h); `sameboy_frames_window-*`
(i). Where an existing ROM does not reach a case, the synthetic ROM is
extended, never the mechanism guessed.

### D13. The DMG-C's landing as one step

M5's single statement, in `bus.c`'s `land_write()`: which bits of `LCDC`
the first step carries depends on the model, and `SCY` lands with `SCX`
on the DMG-C. No new state, so the save state's format and version do not
change, and the committed DMG-B state digests must not move.

### D14. Save states

The state's model field becomes the core's model; a state of another model
is refused (`GB_ERR_BAD_STATE`), a DMG-A state being a DMG-B state (D7).
The round trip of `phase-11.md`, D22, runs on one ROM per new model, with
its SHA-256 committed for the seven CI targets (`docs/ROADMAP.md`, phase
11: every later phase serialises what it adds).

### D15. What stays out

- A DMG-A with any behaviour of its own.
- The Game Boy Light with any behaviour of its own: SameBoy emulates it
  as the MGB. Amended when the code started (maintainer's decision,
  2026-12-11): it enters as a name for the MGB, `GB_MODEL_MGL` equal to
  `GB_MODEL_MGB` (`mgl` in the tools), with a unit test in the gate as
  the DMG-A's.
- The MGB's and the DMG's LCD colours beyond phase 9's four palettes.
- The SGB and SGB2 (phase 13), although SameBoy's `reset_ram()` and OAM
  cases name them beside the MGB.
- daid `ppu_scanline_bgp`'s other two pictures, instance dependent
  (`dmg-revisions.md`, 5).
- Which model is entered in GBEmulatorShootout (phase 22).

### D16. The frontend

Decided as D23.

### D17. Order of the work

1. **Lists and bench:** `gb_rom_test()` takes the models a reference was
   verified on (Q4); `--model` in `gb-romtest`, `gb-headless` and
   `sameboy-compare`; the two boot ROM sources; D6's synthetic ROMs,
   passing on the DMG-B; every new-model test registered pending.
2. **Room in the bus** (Q5), a `refactor:` with no behaviour change.
3. **The model in the core:** D7, D8, D14, the DMG-A alias, and the DMG-0
   (boot ROM, post-boot state, Q3).
4. **The MGB:** M3's nine cases, each behind its test (D12), and its
   post-boot state from SameBoy.
5. **The DMG-C:** D13, then the research of D18's three cases.
6. **The first pixel** (D19), on the DMG-0, the DMG-B and the DMG-C.
7. **Frontend** (D23).
8. **Closing:** dossier review, held-out run.

Steps 4, 5 and 6 are independent once 3 has landed, and 7 depends only on
3; they may run in parallel with the maintainer's permission. Step 2 is
`oam_bug.c` (D22).

### Step 1 as built

The lists and the bench, before any model runs:

- `gb.h` already declares the enumerators (D7), so the tools can name a
  model; `gb_init()` refuses all but the DMG-B until step 3.
- `tools/common/model.h` holds the names for the three tools.
  `sameboy-compare --model` takes only the models SameBoy has (the DMG-B
  and the MGB, with their aliases).
- `gb_rom_test()` takes `MODELS` and registers `<name>@<model>` beside
  the DMG-B's test, with that model's boot ROM where the test runs one
  and without the DMG-B's `EXPECT`. Mooneye's models come from each ROM's
  suffix (`gb_mooneye_test()`). `tests/roms/models.cmake` names the
  models whose gate tests are all pending and the held-out tests of D24.
- D12's comparisons are registered as `<name>@mgb` in
  `tests/sameboy-compare/mgb.cmake`; the held-out ones are disabled.
- A test pending by model passes only on the tool's report that the
  core does not run the model, so a usage error or a crash stays red.
- D24's two held-out tests of the DMG-0 are registered apart, from its
  boot ROM (`GB_ROM_MODEL_OWN`). The held-out commercial ROM on
  the MGB is Pokémon Pinball, with phase 7's script.
- D6's four ROMs are `sameboy_frames_objects-lcdc2`, `-lcdc3`, `-lcdc4`
  and `-lcdc6`: with the DMG-C's landing tried on the DMG-B, each differs
  from SameBoy at frame 338 or 339.
- Both boot ROMs are served by gbdev with the SHA-256 above (checked
  2026-12-11).

### Step 2 as built

`src/core/oam_bug.c` holds the write and read patterns and the two mode 2
edge cases, moved from `bus.c` as they were; `bus.c` keeps the decision of
which trigger an access is (the PPU's locks, the OAM DMA, the IDU cycle)
and calls in. Every test and every committed state digest is unchanged.
With their headers, `oam_bug.c` has 242 of its 400 lines and the bus 769
of its 1,000 (976 before). The four functions are no longer `static`, so
a build without link-time optimisation calls them instead of inlining
them: only on a CPU access to `$FE00–$FEFF` or an IDU cycle in that
range.

Left for the MGB's step, which changes this file: the edge write at
`$FEA0` and up with row `$00` is pinned only by `test_oam_bug`; the
synthetic ROM `oam-bug-write-edge` gains that case before the MGB's
cases land (D12; review of this step).

### Step 3 as built

The model is state: `gb_core_t` holds it in one field, set by `gb_init()`
and never changed, and `gb_init()` runs the DMG-B and the DMG-0; the DMG-C
and the MGB stay refused until their steps. A save state writes the
core's model and a state of another model is refused (D14), the format's
version unchanged; `test_state` checks both directions, and that the
DMG-A, the DMG-B's enumerator, saves the DMG-B's bytes and loads them.

The DMG-0 is the DMG-B's mechanisms with its own post-boot state (M4,
D20). `gb-post-boot-dump` runs `dmg0_boot.bin` on gb-c to the fetch at
`$0100` and writes `tests/sameboy-compare/post-boot-dmg0.txt` in the
layout of SameBoy's dumps, with the PPU's position and the serial
clock's stage added; `gbc_post_boot_dmg0` regenerates it and compares.
What it holds, against the DMG-B's:

| | DMG-B | DMG-0 |
|---|---|---|
| Clocks to the end of the fetch at `$0100` | 23,440,328 | 24,844,332 |
| A, F, BC, DE, HL | `$01`, from the checksum, `$0013`, `$00D8`, `$014D` | `$01`, `$00`, `$FF13`, `$00C1`, `$8403` |
| System counter (`DIV`) | `$ABCC` (`$AB`) | `$1830` (`$18`) |
| PPU position | line 153, dot 403 (`LY` 0, `STAT` `$85`) | line 145, dot 99 (`LY` `$91`, `STAT` `$81`) |
| Serial clock's stage | high | low |
| APU | CH1 in the chime's second note | the same note, 1,404,004 clocks on: the frame sequencer's divider, CH1's duty step and countdowns, CH4's alignment |

The registers, `DIV`, `LY` and `STAT` are Pan Docs' DMG0 column ("Power
Up Sequence"), the cross-check D20 asked for. Each unit sets its part of
that state in its reset, by the model, as it sets the DMG-B's.
`test_post_boot` holds `gb_reset()` on the DMG-0 to the dump, and
`test_boot_handoff@dmg-0` holds it, field by field with the PPU's
internals and now the APU's, to the core that has just run the boot ROM.
The header checksum does not reach the DMG-0's handoff (F is `$00`
whatever the header), so one dump serves both synthetic ROMs.

With `dmg-0` out of `GB_ROM_PENDING_MODELS`, its 93 gate tests pass and
none moved to `GB_ROM_PENDING`: the three `boot_*-dmg0` tests by both
paths, the Mooneye tests with no suffix or `-GS`, and the state round
trip of `dmg-acid2` from its boot ROM, whose SHA-256 is committed.
`dmg-acid2` and `intr_2_mode0_timing_sprites` from the boot ROM stay
held-out (D24). H1 and H2 apply to the DMG-0 as to the DMG-B (D11;
`docs/HACKS.md`).

Known and left as it is (review of this step, S2): the frame bookkeeping
of `gb_run_frame()`, which is not emulated state the hardware has, starts
at the reset when there is no boot ROM, so its count of clocks since the
vertical blank is 4 after the first fetch where the core that ran the
boot ROM has 552 on the DMG-0 and 4,504 on the DMG-B. A ROM that turns
the LCD off and on within its first ten lines or so would get a blank
frame on one path and not on the other. The DMG-B has always started so,
and a value per model would change its committed state digests, which
this phase's gate keeps; `test_boot_handoff` does not compare it.

### Step 4 as built

`gb_init()` runs the MGB, and the Game Boy Light under its enumerator
(D7, D15): `test_core` and `test_state` hold that a state saved as either
is the same bytes, loads into the other, and is refused by the DMG-B and
the DMG-0, as theirs are by the MGB. Each case of M3 is read from
`gb->model` where its mechanism lives (D8) and has a test that turns red
without it (D12), checked by taking each one out in turn:

| # | Where | Test that turns red without it |
|---|---|---|
| a, b | `gb.c`, `power_on_ram()` | `sameboy_power_on_ram@mgb`; for (b) also `test_post_boot` |
| c, d | `oam_bug.c`, `gb_oam_bug_read()` | `sameboy_compare_oam-bug-read@mgb`, `-read-inc@mgb`, `-read-edge@mgb` |
| e | `oam_bug.c`, `gb_oam_bug_edge_read()` | `sameboy_compare_oam-bug-read-edge@mgb` |
| f | `joypad.c`, `gb_joypad_write()` | `test_joypad`, "switch_delay_mgb" |
| g | `ppu.c`, `gb_ppu_obj_clear_lands_early()` (H1) | `sameboy_frames_objects-lcdc1-e16@mgb` to `-e20@mgb` |
| h | `apu.c`, `corrupt_wave_ram()` | `test_apu_wave`, "the MGB's retrigger never plain-copies"; `sameboy_audio_blargg_dmg_sound_10@mgb` |
| i | `ppu.c`, `window_check()` | `sameboy_frames_window-lcdc5-1@mgb` to `-6@mgb` |

Two synthetic ROMs were extended first, as D12 asks where a ROM does not
reach a case. Both take a second address on every other sweep, through a
second sled chosen before the `HALT`, so the access keeps its timing:

- `oam-bug-write-edge` also writes `$FEA5`, the write past the 160 bytes
  that lands in row `$00` (`Core/memory.c:1416-1418`), which only
  `test_oam_bug` pinned (step 2's review). It went in before `oam_bug.c`
  changed.
- `oam-bug-read-edge` also reads `$FE50`. Its `$FE13` never reached the
  row `$A0` read whose address bits 2-1 are 00, case (e), on either
  model: with the DMG-B's majority swapped for the MGB's formula the
  DMG-B's test stayed green. Now each model's test turns red with the
  other's formula.

What the cases come to in gb-c's terms:

- (c), (d): the rows with `(row & $18) == 0` all take the formula the
  DMG-B gives row `$60`, row `$40` included, and row `$40` is then copied
  over row `$00` as row `$80` is.
- (f): SameBoy's units are half clocks, so the select lines rise in 16
  clocks (`P14`) and 4 (`P15`) against the DMG-B's 24 and 12, and in 20
  when the write that lets go of `P14` pulls `P15` low (`$20` to `$10`).
  The 4 clocks of `P15` end before the first read a program can make
  after its write, so no test tells them from none; they are SameBoy's
  number.
- (h): in the first block the source-byte corruption takes the majority
  of byte 0, byte 0 and the byte about to be read, and copies the block
  over itself: wave RAM does not change where the DMG-B's byte 0 takes a
  byte.
- (i): the window still starts at `WX` = pixel + 6; only the lost column
  is the DMG family's.

The post-boot state is SameBoy's (M2):
`tests/sameboy-compare/post-boot-mgb-checksum-zero.txt` and
`-nonzero.txt`, regenerated by `sameboy_post_boot_mgb_checksum_*@mgb`.
They differ from the DMG-B's in A, `$FF`, and in wave RAM, which is power-on
RAM the boot ROM does not write; the clock count, `DIV`, the PPU and the
APU are the DMG-B's. `test_post_boot` holds `gb_reset()` to them and
`test_boot_handoff@mgb` to the core that has just run `mgb_boot.bin`.

**Blargg's `cpu_instrs` does not finish on an MGB.** Its runtime keeps
the A the boot ROM hands over and reads bit 4 of it as "this is a CGB"
(`$11`); the MGB's `$FF` has that bit too, so after its first test the
ROM writes `$30` to `JOYP` and `$01` to `KEY1` and runs `STOP` for a
speed switch (`$05EF`–`$060C`), and with no row selected nothing wakes
it. SameBoy and gb-c agree on the 1,392,797 instructions up to that
`STOP` and both stand still after it, which is what
`sameboy_compare_cpu_instrs@mgb` now asks for: the gate's "no
divergence", over the part of the ROM an MGB runs. The Blargg singles
are not in the MGB's lists (D21).

With `mgb` out of `GB_ROM_PENDING_MODELS` and `gb_sc_mgb_pending` empty,
the MGB's 147 gate tests pass and none moved to `GB_ROM_PENDING`: the 100
ROM tests (Mooneye's two `boot_regs-mgb`, the `-dmgABCmgb` tests and
those with no suffix or `-GS`, and `dmg-acid2`), the comparisons against
SameBoy's MGB, and the state round trip of `dmg-acid2`, whose SHA-256 is
committed. The held-out ones stay disabled (D24). Built without
`GB_HACKS`, the MGB's `objects-lcdc1-e16` to `-e20` differ from SameBoy
at the frames the DMG-B's do (338 or 345): they also meet the clear that
lands during an object fetch, the half of H1 the MGB keeps (D11), so they
carry `needs-hack` on the MGB too.
`oam_bug.c` has 253 of its 400 lines, the joypad 207 of 250, the PPU
1,782 of 4,000 and the APU 1,659 of 2,500.

### Step 5 as built

The DMG-C is the DMG-B with another landing for two registers (M5, D13),
and `gb_init()` runs it. In `bus.c`'s `land_write()`, the first of
`LCDC`'s two steps, 2 clocks before the M-cycle, writes the old value
with bits 2, 3, 4 and 6 replaced by the new ones where the DMG-B's writes
the old value ORed with the new bit 0; the second step, the whole value 1
clock before the M-cycle, is the same on both. `SCY` lands 2 clocks
before the M-cycle, with `SCX`. H1 clears `LCDC.1` in that first step on
the DMG-C as on the DMG-B (D11). No state was added: the post-boot state,
the power-on RAM (D10) and the save state's layout are the DMG-B's, and
the DMG-B's and the DMG-0's committed state digests did not move. The bus
has 782 of its 1,000 lines.

The unit tests (`test_ppu`, "DMG-C ...") do not pin pictures. Each draws
one scene on both models with a single register write, at every dot of a
sweep across mode 3 of a line, and asks that the DMG-C at a dot draw what
the DMG-B draws one dot earlier (each of `LCDC.2`, `.3`, `.4` and `.6`,
set and cleared, and `SCY`), one dot later (`LCDC.0` set), or at the same
dot (`LCDC.0` cleared, `LCDC.1`, `.5`, `SCX`, `BGP`), and that the sweep
meets a dot where the bit shows. Removing a bit from the first step's
mask, adding `LCDC.0`, `.1` or `.5` to it, or landing `SCY` 1 clock
before turns one of them red (tried one by one).

With `dmg-c` out of `GB_ROM_PENDING_MODELS`, measured on the `dev` preset
with the SameBoy comparisons on:

| DMG-C registrations | |
|---|---|
| Mealybug, 20 gate tests against `*_dmg_blob.png` | 18 pass, the 7 of difference 2 among them |
| `m3_lcdc_bg_en_change` | fails, 4 pixels (the first pixel, D19): pending until step 6 |
| `m3_lcdc_win_en_change_multiple_wx` | failed, 43 pixels (D18); passes since D25 |
| AGE `m3-bg-lcdc` and the nine register tests other than the two of OAM | pass |
| AGE `m3-bg-bgp` | fails (the first pixel, D19): pending until step 6 |
| AGE `oam-read-dmgC-cgbBC`, `oam-write-dmgC` | fail: `EXPECT fail`, registered apart (D18) |
| c-sp's Blargg picture ROMs, Mooneye (no suffix, `-GS`, `-dmgABC`, `-dmgABCmgb`), `dmg-acid2` | pass |
| State round trip of `dmg-acid2` | passes; its SHA-256 is committed |

Mealybug's four held-out tests on the DMG-C, AGE `m3-bg-scx` and the
`oam_bug` aggregate there were not run (D24). No DMG-B or DMG-0 test
changed its verdict: the twelve tests pinned to SameBoy that the variant
turned red when tried on the DMG-B ("Where gb-c stands") and D6's four
`sameboy_frames_objects-lcdc*` ROMs pass.

Difference 1 has one hardware picture, `m3_lcdc_bg_en_change`, and it is
pending for the first pixel: with the DMG-B's OR of bit 0 kept on the
DMG-C it is 232 pixels from the blob picture instead of 4, and a pending
test accepts any failure. Until step 6 lands, its registration on the
DMG-C passes only on its own failure, 4 pixels from (0,19) (review of
this step, S1). The review also tried `LCDC.5` in the first step's mask:
`m3_lcdc_win_en_change_multiple_wx` goes from 43 pixels to 151.

### Step 5, the research of D18

**`m3_lcdc_win_en_change_multiple_wx`** (explained; D25). The ROM clears
and sets `LCDC.5` several times in a line while `WX` moves. gb-c drew the
same picture on the DMG-B and the DMG-C, SameBoy's: 40 pixels from the
DMG-B photograph (rows 2, 8, 22, 30 and 36 of each band) and 43 from the
blob's, whose three more are (9,16), (33,16) and (37,44). Two mechanisms
account for all of them, measured apart:

| Variant | DMG-B, against `_dmg_b.png` | DMG-C, against `_dmg_blob.png` |
|---|---|---|
| As SameBoy | 40 pixels | 43 pixels |
| A: clearing `LCDC.5` travels in `LCDC`'s first step | passes | 3 pixels |
| B: a late window start loses no column | 40 pixels | 40 pixels |
| A on both, B on the DMG-C | passes | passes |

A is common to both photographs: the window leaves one pixel earlier than
SameBoy draws it, so the clear is seen 2 clocks before the M-cycle, where
`LCDC`'s first step already lands; setting the bit stays with the whole
value, 1 clock before (with bit 5 in the DMG-C's mask, set and cleared,
the picture goes to 151 pixels). B is the three pixels between the
photographs: where the window starts late, at `WX` = pixel + 6, the
DMG-B's screen loses a column (SameBoy's "LCD-PPU horizontal desync",
`display.c:1900-1909`) and the blob's does not, as SameBoy's MGB does not
(`display.c:1904`); the pixel the DMG-B's lost column hides is the
colour 0 one pushed while `LCDC.5` was clear. With both, the only other
tests that move are six of D6's kind, `sameboy_frames_window-lcdc5-1` to
`-5` and `sameboy_frames_objects-window-lcdc5`, which clear `LCDC.5` in
mode 3 and now differ from SameBoy by that clock.

**AGE `oam-write-dmgC` and `oam-read-dmgC-cgbBC`** (kept `EXPECT fail`;
maintainer's decision, 2026-12-11). Neither ROM initialises OAM: they
write `$FE00` only, or 12 bytes, and read back what the corruption bug
leaves of the power-on contents. With gb-c's power-on OAM, SameBoy's
DMG-B pattern (D10), the write test differs in 1 of its 40 rows, the one
its author marks as unstable on hardware, and the read test in 37. With
OAM filled with `$00` both pass with `oam_bug.c` unchanged, and no other
gate test of the DMG-C moves. So they measure the power-on OAM of the
author's device, not the corruption's formulas: no hardware reference
gives a DMG-C's power-on OAM, and choosing `$00` because two tests pass
with it would be a table of observed results (`AGENTS.md`, rule 2). They
stay `EXPECT fail` on the DMG-C, registered apart, and D10 stands.

### Step 6 as built

The first pixel (M7, D19), one mechanism of the DMG-0, the DMG-B and the
DMG-C. As pixel 0 leaves the FIFO it is mixed and written as every pixel
is, and held, its BG colour and its object pixel as the debug layers left
them (`first_pixel_hold()`, `ppu.c`). The next dot of mode 3 starts by
mixing it again, with `LCDC` and the palettes as that dot finds them, and
column 0 becomes the bitwise AND of the two shades
(`first_pixel_capture()`). The next dot is the next dot of mode 3 whatever
it does, a pixel, an object fetch or a window start. The MGB keeps the
first dot's shade: the pixel is held on the DMG-0, the DMG-B and the
DMG-C only, read from the core's model there (D8), so a later model does
not take the rule unseen. A batched line never holds a pixel: nothing changes its registers,
and a write that would first replays its dots one by one, the hold among
them. H1 is untouched.

The held pixel is not in a save state. It belongs to the panel's side,
as the framebuffer it is written to, which a state leaves out too
(`phase-11.md`, M2): a load clears it, so the format's version and every
committed digest stay as they were (D14; maintainer's decision,
2026-12-11, over serialising it). What that costs: on a line
drawn dot by dot, a state loaded between pixel 0's two dots loses the
second one, and column 0 of that one line shows the first dot's shade if
a register changes right there. `test_ppu` pins the rule on both paths,
on each DMG model the core runs, the MGB's exemption, and the load.

What moved, and nothing else did (dev preset with SameBoy, 2,397 tests):

- Mealybug `m3_lcdc_bg_en_change` (its DMG-B photograph) and AGE
  `m3-bg-bgp` pass on the DMG-B and lose their `EXPECT fail`. On the
  DMG-C, landed by step 5, both pass too, against the blob's picture and
  AGE's, and leave `GB_ROM_PENDING`, which is empty again.
- `sameboy_frames_objects-tall`, whose ROM writes `LCDC.0` between pixel
  0's dot and the next one, differs from SameBoy at frame 1,009, line 18,
  column 0: SameBoy's shade 2 against gb-c's 0. It is registered by that
  difference, frame, line and both shades. The tool stops at the first
  frame that differs, so a second test,
  `sameboy_frames_objects-tall_but-column-0`, compares all 1,700 frames
  with column 0 left out (`sameboy-compare frames --skip-columns 1`): the
  rest of the picture agrees with SameBoy in every frame (review of
  PR #177, B1).
- Mealybug `m3_lcdc_obj_en_change` no longer needs H1. Its last 2
  pixels, column 0, were what H1's pixel 0 case gave (`docs/HACKS.md`);
  the rule gives them by itself, so the build without `GB_HACKS` passes
  it, on the DMG-B and on the DMG-C, and its `needs-hack` label is gone. H1 stays whole all the same
  (D19): the comparisons with SameBoy `objects-lcdc1-e16` to `-e20` and
  `-p22` to `-p29` still need the pixel 0 case, and `_variant` the fetch
  case.

D19's condition, on the maintainer's machine (macOS, Apple Clang, dev
preset with SameBoy and the local ROMs, 2026-12-11): 2,397 of 2,397 pass
and none is skipped. Every local commercial comparison with SameBoy
agrees as before, the 14 frame comparisons (Alleyway, F-1 Race, Pokémon
Gold, Pokémon Pinball, the two Momotarou Collections, the four Mani
MMM01 carts, Pokémon Card GB, Pocket Family GB, Pocket Bomberman,
Daikaijuu Monogatari II), the 4 audio ones and the 4 `.sav` ones. The
M161's Mani 4 in 1 against docboy, `docboy-compare frames` for 4,000
frames with each of the four `m161-*.txt` scripts: no difference in any.
No game of the lists changes a register on pixel 0's boundary.

### Step 7 as built

The model in the frontend (D23).

- **The models offered** are a table of the loop with no SDL
  (`src/frontends/sdl3/loop/model.c`): the DMG-0, the DMG-B, the DMG-C and
  the MGB, each with its settings value (`dmg-0`, `dmg-b`, `dmg-c`, `mgb`,
  the benches' names), its menu label, and its boot ROM's file name and
  SHA-256, the ones `tests/roms/bootroms.cmake` pins. The DMG-B and the
  DMG-C share `dmg_boot.bin` (M2). The DMG-A and the Game Boy Light are
  names, not models (D7, D15), so the player does not list them, and
  the settings file does not take `dmg-a` or `mgl` (the DMG-A is listed
  since 2026-12-26: `phase-16.md`, the addendum of D7, A7): any text but the
  four values is the DMG-B, as every option of the file falls back, and the
  menu shows what runs.
- **The settings file** gains `model`, `dmg-b` when missing or unknown,
  and the menu's Emulation page a "Model" line that cycles through the
  four.
- **When it applies.** The model is state the core holds from `gb_init()`
  on (D7), so another model is another core: `gbf_loop_set_model()` names
  the model of the next `gbf_loop_load()`, which first checks the ROM on
  the running core, then sets the core up again and loads the ROM into
  it. A load the core refuses leaves the previous game running as the
  model it ran. The load empties the rewind buffer, as every load does,
  so no snapshot of the other model's core is gone back to.
  `gbf_loop_reset()` alone keeps the model. In the SDL layer a reset with
  another model in the settings is the cartridge taken out and put into
  that model (`gbs_reset()`, `sdl/main.c`): the `.sav` is written, the
  ROM loaded anew with that model's boot ROM and the `.sav` read back, as
  when the ROM is opened again, so the clock takes the time elapsed, none.
  If a cartridge with a battery has no `.sav` written (the write failed,
  or the file is one the player keeps as it is), that reset keeps the
  model and says so, rather than lose the RAM the core holds. Two things
  to know about that path. SameBoy's SDL menu resets at once when its
  model changes (`SDL/gui.c`, `cycle_model()`: `GB_SDL_RESET_COMMAND`,
  taken as the menu closes); gb-c waits for the next reset or ROM, as D23
  decided, so a game is not lost to a line cycled by mistake. And the
  `.sav` holds the MBC3's clock to the second (phase 7), so the reset
  with another model drops the clock's fraction of a second, as closing
  and opening the ROM does. SameBoy writes its battery file on its reset
  command too (`SDL/main.c`, `GB_save_battery()` before
  `GB_switch_model_and_reset()`).
- **Boot ROMs.** `boot_rom_dir` holds one file per model, taken only when
  its SHA-256 is that model's (`gbf_model_boot_check()`); with none, or
  with "Boot ROM" off, the core starts from that model's post-boot state.
  Every reset reads the file anew, also one that keeps the model
  (`gbf_loop_reset_boot()`; `reset_same_model()`, `sdl/main.c`), so the
  folder and the "Boot ROM" setting are those of that reset, as SameBoy's
  reset loads its boot ROM again (`Core/gb.c`, `GB_reset()`,
  `request_boot_rom()`). Phase 9 applied both settings only to the next
  ROM opened (`phase-9.md`, "The player, as built"); the maintainer's
  check of the menu found that a reset with the same model kept the boot
  ROM it had, a file removed or "Boot ROM" set back to on unseen until
  the player was started again (maintainer's decision, 2026-12-11).
- **Slots and the `.sav`.** Both keep their names whatever the model. A
  slot of another model is refused by the core (D14) and the player shows
  the text of a refused state, "Damaged state or other version"; the
  `.sav` is shared.
- **`gb-headless --model`** came with step 1. `gb_headless_test()` now
  takes `MODEL`, and `headless-dmg-acid2@dmg-0`, `@dmg-c` and `@mgb` run
  the frontend's loop as each new model from its boot ROM against
  `gb-romtest --model`, and through the rewind.

Tests: `test_frontend_loop` (the model set starts with the next load and
not before, a failed load keeps it, a state of another model is refused
with the loop as it was, and a game changed to each new model ends, frame
for frame, in the save state of a loop started as that model), `test_frontend_model` (the settings values and
their fallback, every model offered one `gb_init()` takes, wrong bytes
refused for every model), and `frontend-boot-rom@<model>`, which tries
each pinned digest on the boot ROM the build fetched, skipped where it
could not be. The SDL layer has no unit tests, as in phase 9: the gate's
line for it is the maintainer's check with each boot ROM.

The frontend has 5,927 lines (the `.c` and `.h` files under
`src/frontends/sdl3/`) against its indicative 6,500 (`AGENTS.md`), 5,676
before this step.

## Test lists (D21, D24)

**Gate**

- DMG-0: Mooneye `boot_regs-dmg0`, `boot_div-dmg0`, `boot_hwio-dmg0`, with
  the boot ROM and from the post-boot state; the Mooneye tests with no
  suffix or `-GS`.
- MGB: Mooneye `boot_regs-mgb` (both copies), the `-dmgABCmgb` tests, the
  tests with no suffix or `-GS`; D12's comparisons against SameBoy's MGB;
  `sameboy-compare` on the MGB boot ROM from `$0000` and on Blargg
  `cpu_instrs` from `$0100`, as phases 3 and 4 did for the DMG-B.
- DMG-C: Mealybug's 24 tests against `*_dmg_blob.png`; AGE's `m3-*` and
  `-dmgC` tests; c-sp's Blargg ROMs judged by a `*-dmg.png` picture; the
  Mooneye tests
  with no suffix, `-GS`, `-dmgABC` or `-dmgABCmgb`; BullyGB and
  `strikethrough` are left on the DMG-B (D10).
- DMG-B: D6's `sameboy_frames_*` ROMs; every test registered today, with
  no change of verdict; the committed state digests unchanged.
- DMG-A: a unit test that it is the DMG-B (same enumerator, same state).
- Game Boy Light: a unit test that it is the MGB, as the DMG-A's (D15,
  amended).
- Every model: `dmg-acid2` and the state round trip (D14). `dmg-acid2` on
  the DMG-0 is held-out (D24).
- DMG-0, DMG-B and DMG-C: Mealybug `m3_lcdc_bg_en_change` and AGE
  `m3-bg-bgp` (D19), each on the models its reference was taken on.

**Held-out:** D24. Its tests leave the gate list above.

## Open questions (put to the maintainer one at a time; all decided)

### Q1. What the DMG-C's gate asks of its references

With differences 1 and 2 the DMG-C passes 22 of Mealybug's 24 blob
references and everything else it passes today. Five DMG-C references
still fail: `m3_lcdc_bg_en_change` and AGE `m3-bg-bgp` (the first pixel,
Q2), `m3_lcdc_win_en_change_multiple_wx` (43 pixels, the same failure as
on the DMG-B, never analysed), and AGE `oam-read-dmgC-cgbBC` and
`oam-write-dmgC` (the OAM bug on a DMG-C, which SameBoy calls revision
and instance specific). The 2026-12-10 decision says the DMG-C "must pass
every reference taken on a DMG-C device at once".

- **(a) Recommended:** the gate is differences 1 and 2 (the 22, with no
  DMG-B test moving). The other five stay `EXPECT fail` on the DMG-C, and
  the phase researches each as a mechanism in this order: the first pixel
  (Q2), the window case, the two OAM tests. One that is explained enters
  the DMG-C under the rule for models; one that is not stays red and
  documented.
- (b) The gate is all DMG-C references green. The phase cannot close
  until the OAM bug on a DMG-C is understood, with no oracle that models
  it.

### Q2. The first pixel of a line

Column 0 leaves with the AND of its colour on its own dot and on the next
(`dmg-revisions.md`, 4): a candidate rule that makes `m3_lcdc_bg_en_change`
and AGE `m3-bg-bgp` pass, shown by a DMG-B photograph, a DMG-C device and
the blob, and modelled by neither SameBoy nor docboy. Its gap: the four
boundary cases all use shades 0 and 3, so the AND is not told apart from
"the lighter shade wins".

- **(a) Recommended:** adopt it for the DMG-C only, as step 5's second
  part. The DMG-C's oracle is its references and two of them show it; the
  DMG-B's oracle is SameBoy, which does not, so the DMG-B keeps SameBoy's
  column 0 and its two tests stay red there. The comment in the code
  states the shade gap.
- (b) Adopt it for every DMG model: it is the same hardware behaviour and
  a DMG-B photograph shows it. Three SameBoy-pinned ROMs then differ from
  SameBoy on the DMG-B by design, and the pixel 0 part of H1 goes.
- (c) Leave it documented, as on 2026-12-04.

### Q3. The DMG-0 at `$0100` without a boot ROM

SameBoy has no DMG-0 to take the post-boot state from.

- **(a) Recommended:** gb-c's own state after running `dmg0_boot.bin`,
  committed as the DMG-B's is, with a test that regenerates it from the
  boot ROM and the three `boot_*-dmg0` tests run on both paths; Pan Docs'
  table is the cross-check for the registers. The boot ROM run is already
  measured to pass the three tests.
- (b) The DMG-0 always needs its boot ROM (`GB_ERR_UNSUPPORTED` without
  one).

### Q4. Which tests run on which model, and where

- **(a) Recommended:** `gb_rom_test()` gains `MODELS`, the models its
  reference was verified on; the test is registered once per model, named
  with the model. Tests of one known device move to it (AGE, Mealybug's
  blob references and c-sp's Blargg images to the DMG-C) and also keep
  their DMG-B registration exactly as today, so no DMG-B verdict changes
  in this phase. Suites of an unknown revision (gbmicrotest, Gambatte,
  docboy) stay on the DMG-B only. Between 350 and 400 new registrations, nearly all
  Mooneye, which take under a second each; on the cross jobs they follow
  the existing rule (ROM tests in the sanitizer preset only).
- (b) As (a), but tests of a DMG-C device leave the DMG-B: cleaner, and
  the seven `EXPECT fail` entries of difference 2 disappear, at the price of the DMG-B losing
  the 15 Mealybug and 11 AGE tests it passes today.

### Q5. Room in `bus.c`

970 of 1,000 lines; the MGB's OAM cases (M3, c–e) and D13 do not fit.

- **(a) Recommended:** the OAM corruption bug (215 lines) moves to
  `src/core/oam_bug.c` with its header, a strict row of its own of 400
  lines in `AGENTS.md`, in step 2, with no behaviour change. The bus goes
  back to about 760.
- (b) Raise the bus row to 1,200.

### Q6. The model in the SDL3 player

- **(a) Recommended:** a "Model" entry in the settings menu and file
  (DMG-0, DMG-B, DMG-C, MGB; DMG-B by default), applied at the next reset
  or ROM load; one boot ROM file per model, paired by SHA-256 as phase 9
  does for the DMG's; a slot of another model refused with the on-screen
  text phase 11 uses for a refused state; the `.sav` shared between
  models. `gb-headless --model`. Its lines are reported against the
  indicative 6,500.
- (b) Only `gb-headless --model` and a setting in the file, no menu
  entry.

### Q7. The held-out tests

Proposed, none debugged while the phase is developed:

- MGB: Mooneye `madness/mgb_oam_dma_halt_sprites` (18 pixels today, not
  analysed); Blargg `oam_bug` aggregate and `halt_bug` against SameBoy's
  MGB picture; `sameboy-compare audio` on the `dmg_sound` singles other
  than 10.
- DMG-C: Mealybug `m3_window_timing`, `m3_wx_5_change`,
  `m3_bgp_change_sprites` and `m3_scx_high_5_bits`, and AGE `m3-bg-scx`,
  which the DMG-B passes and D13 must not move; c-sp's `oam_bug-dmg.png`.
- DMG-0: `dmg-acid2` and Mooneye `ppu/intr_2_mode0_timing_sprites` from
  the DMG-0 boot ROM.
- Every model: one commercial ROM compared frame by frame with SameBoy on
  the MGB (local, `skipped` in CI), and the state round trip on a ROM not
  in the gate's list.

They leave the gate list above if accepted.

## Decisions taken on the open questions

Maintainer's decisions, 2026-12-11, one at a time.

### D18. The DMG-C's gate is differences 1 and 2 (Q1)

Option (a). The gate asks for the 22 Mealybug blob references and for no
DMG-B verdict to move. `m3_lcdc_win_en_change_multiple_wx` and AGE
`oam-read-dmgC-cgbBC` and `oam-write-dmgC` stay `EXPECT fail` on the
DMG-C and are researched in that order during the phase; one that is
explained enters under the rule for models, one that is not stays red and
documented. The two first-pixel tests are D19's.

### D19. The first pixel enters every DMG model (Q2)

Option (b), after measuring it on `main` and on the maintainer's machine
("Where gb-c stands"): M7's rule is one mechanism of the DMG-0, the DMG-B
and the DMG-C, with no case per model. It is the first place where gb-c's
DMG-B leaves SameBoy, on DMG-B evidence (Mealybug's DMG-B photograph), as
`AGENTS.md`'s rule for models allows. Its conditions:

- H1 stays whole, its pixel 0 case included (measured: removing it gains
  nothing and moves 13 comparisons).
- `sameboy_frames_objects-tall` is registered as a known difference from
  SameBoy at the frame where it first differs, so any other change still
  turns it red.
- The local commercial comparisons against SameBoy show no difference on
  the maintainer's machine, a gate criterion, the M161 one included.
- The code states the shade gap of M7, and what would settle it: a test
  that changes `BGP` to shades 1 and 2 at pixel 0's boundary.
- The MGB does not take the rule: no reference taken on an MGB shows it
  and its oracle is SameBoy (D4).

### D20. The DMG-0's post-boot state is gb-c's own (Q3)

Option (a): the state after running `dmg0_boot.bin` on gb-c, committed as
the DMG-B's is, with a test that regenerates it from the boot ROM; the
three `boot_*-dmg0` tests run with the boot ROM and from that state, and
Pan Docs' table is the cross-check for the registers.

### D21. Lists name their models; the DMG-B keeps its tests (Q4)

Option (a): `gb_rom_test()` takes `MODELS`, the models its reference was
verified on, and registers the test once per model, the model in its
name. Tests of one known device (AGE, Mealybug's blob references, c-sp's
Blargg images) are added on the DMG-C and keep their DMG-B registration
as it is today. Suites of an unknown revision (gbmicrotest, Gambatte,
docboy) stay on the DMG-B only. On the cross jobs the new registrations
follow the existing rule, ROM tests in the sanitizer preset only.

### D22. The OAM corruption bug gets a file of its own (Q5)

Option (a): `src/core/oam_bug.c` and `oam_bug.h`, a strict row of 400
lines in `AGENTS.md`, moved out of `bus.c` in step 2 with no behaviour
change (same machine code where the compiler allows it, every test and
hash unchanged). The bus keeps the two triggers, a CPU access to
`$FE00–$FEFF` and an IDU cycle, and the choice among the four patterns
the file holds (write, read, and the read and write at the edges of mode
2); the file reads the PPU's row through `gb_ppu_oam_row()` ("Step 2 as
built").

### D23. A "Model" entry in the SDL3 player (Q6)

Option (a): the settings menu and file gain "Model" (DMG-0, DMG-B, DMG-C,
MGB; DMG-B by default), applied at the next reset or ROM load; one boot
ROM file per model, paired by SHA-256; a slot of another model is refused
with the on-screen text of a refused state; the `.sav` is shared between
models; `gb-headless --model`. The frontend's size is reported against
its indicative 6,500 at closing.

### D24. The held-out tests (Q7)

Accepted as proposed in Q7, none debugged while the phase is developed.

### D25. The window's `LCDC.5` clear and late start (D18's first case)

After the research of D18 ("Step 5, the research of D18"), two
mechanisms enter, each on the hardware reference that shows it:

- Clearing `LCDC.5` travels in `LCDC`'s first step, 2 clocks before the
  M-cycle, on the DMG-0, the DMG-B and the DMG-C: Mealybug's
  `m3_lcdc_win_en_change_multiple_wx_dmg_b.png` and `_dmg_blob.png` both
  show it. It is the second place where gb-c's DMG-B leaves SameBoy, on
  DMG-B evidence, as D19's. The MGB keeps SameBoy's landing: no reference
  taken on an MGB shows the case (D4). The DMG-0 takes it with no
  reference of its own, as it takes D19's rule: in gb-c it is the DMG-B
  with another boot ROM (M4), and a case per model with no evidence for
  it would be the exception to justify. The early clear also moves, by
  the same clock, the point where the PPU reads whether a window row is
  being fetched, which turns off the one-pixel push for the line
  (SameBoy reads it after the whole value lands, `sm83_cpu.c:241-243`):
  with that read left at SameBoy's clock neither photograph passes
  (review of PR #180, S2).
- On the DMG-C the window's late start, at `WX` = pixel + 6, loses no
  column: the blob photograph, against the DMG-B's.

Their conditions:

- `sameboy_frames_window-lcdc5-1` to `-5` and
  `sameboy_frames_objects-window-lcdc5` are registered as known
  differences from SameBoy, each at the frame and line where it first
  differs.
- `m3_lcdc_win_en_change_multiple_wx` loses its `EXPECT fail` on both
  models.
- The local commercial comparisons against SameBoy show no difference on
  the maintainer's machine before the change is merged.
- Open: the DMG-C's held-out `m3_wx_5_change` and `m3_window_timing`
  (D24) also start windows around `WX`; they were not run, and a failure
  there when the phase closes is read against the late start first.

## Held-out run

D24's 26 tests, run once at closing with `GB_RUN_HELD_OUT=ON`,
2026-12-11, on `main` at `e34a464`, preset `dev` with the SameBoy
comparisons on, in the cloud (GCC 13) and on the maintainer's machine
(macOS, Apple Clang, with the local ROMs). None was debugged before.

| Model | Test | Result |
|---|---|---|
| MGB | Mooneye `madness/mgb_oam_dma_halt_sprites` | **fails**, 18 pixels, as SameBoy's MGB fails it (below) |
| MGB | Blargg `halt_bug`, 500 frames against SameBoy's MGB | no difference |
| MGB | Blargg's `oam_bug` aggregate, 1,900 frames against SameBoy's MGB | no difference |
| MGB | `sameboy-compare audio` on the eleven `dmg_sound` singles other than 10 | no difference in any |
| MGB | Pokémon Pinball, 6,000 frames with phase 7's script, against SameBoy's MGB (local ROM) | no difference (on the maintainer's machine) |
| DMG-C | Mealybug `m3_window_timing`, `m3_wx_5_change`, `m3_bgp_change_sprites`, `m3_scx_high_5_bits` against `*_dmg_blob.png` | pass |
| DMG-C | AGE `m3-bg-scx` | passes |
| DMG-C | Blargg's `oam_bug` aggregate against c-sp's `oam_bug-dmg.png` | passes |
| DMG-0 | `dmg-acid2` from `dmg0_boot.bin` | passes |
| DMG-0 | Mooneye `ppu/intr_2_mode0_timing_sprites` from `dmg0_boot.bin` | passes |
| DMG-0, DMG-C, MGB | State round trip of Blargg `halt_bug`, a ROM outside the gate's list (`phase-11.md`, D22) | pass, the three |

Twenty-five of the 26 pass on the first run, in the cloud and on the
maintainer's machine alike but for Pokémon Pinball, a local ROM, which
runs there only.

**The budgets**, registered without a measurement (step 1), hold. The
MGB's boot ROM hands over after 334 frames, so `halt_bug`'s 120 frames
end at 454 and the aggregate's 1,500 at 1,834, inside the comparisons'
500 and 1,900 and the state test's 454; each ROM's picture is the same
at its budget and 200 or more frames on (`halt_bug` at 454, 500 and 700;
the aggregate at 1,834, 1,900 and 2,400, where SameBoy's MGB still
agrees frame by frame). The MGB's aggregate is not the DMG's picture,
1,108 pixels from `oam_bug-dmg.png`: the MGB's read patterns (M3, c to e)
give its tests other verdicts, and the criterion is SameBoy's MGB.

**D25's open point is closed.** `m3_wx_5_change` and `m3_window_timing`
start windows around `WX` on the DMG-C and pass with the late start that
keeps its column: the blob's photographs of both agree with it.

**`mgb_oam_dma_halt_sprites`**, analysed and kept `EXPECT fail`
(maintainer's decision, 2026-12-11). The ROM starts an OAM DMA from
`$2000`, halts one M-cycle into it with no interrupt enabled, and leaves
the PPU drawing while the DMA stands in the middle of its first byte.
Its source says what an MGB then shows: one object, when some OAM entry
holds four bytes in given ranges, whose Y and tile are
`(old | new) & $FC` and whose X and flags are `next | new`, from the
byte being written (`$1A`), the byte it replaces (`$30`) and the one
after it (`$40`); "Why & $FC? I have no idea". The reference is that
object, the digit 8 at (82,40) in `OBP1`'s dark grey; a DMG, a CGB and
an AGB each show something else. gb-c draws no object there, the 18
pixels of the digit, and so does SameBoy's MGB: `sameboy-compare`
finds no difference in 450 frames and no divergence in the 2,307,401
instructions up to the `HALT`. The picture does not change from frame
350 to frame 1,000, so the budget of 394 frames is not the cause.

What gb-c models is SameBoy's: a DMA frozen by `HALT` hides every object
from the mode 2 scan (`phase-4.md`, Q8, rung 7; PR #58). The test asks for
more, the levels the OAM's lines take while the DMA drives one byte for
a whole frame, and gives them as an observed formula on one device. No
mechanism is known for it (rule 1), the formula alone would be a table
of observed results (rule 2), and the MGB's oracle, SameBoy, does not
draw it (D4). It stays red and documented, registered `EXPECT fail`.
That verdict takes any failing picture, so the picture gb-c draws is
pinned apart, by a comparison with SameBoy's MGB over the same 450
frames (`sameboy_frames_mooneye_mgb_oam_dma_halt_sprites@mgb`,
`tests/sameboy-compare/mgb.cmake`, registered with the held-out ones and
a gate test once the phase closes). What would reopen the test is a
model of the OAM bus during a stalled DMA that also gives the DMG's and
the CGB's pictures.

Reopened on 2026-12-22, after the phase closed: the MGB now reads the
word the stalled DMA holds, ORed with the byte it brings, and the test
passes. It was reopened by the maintainer's decision, not by the model
this section asked for: nothing here gives the DMG's or the CGB's
pictures, and the condition on OAM's contents stays out (maintainer's
decisions, 2026-12-21 and 2026-12-22; `docs/research/dmg-revisions.md`,
"The MGB's OAM DMA held by HALT"). The comparison above is now held to
the first frame that differs from SameBoy's MGB.

## Closing review

Every mechanism and decision of this dossier against the code,
2026-12-11, on `main` at `e34a464`:

| Item | Where | State |
|---|---|---|
| M1, the model as state (D7, D8) | `gb_core_t` (`core.h`), `gb_init()` (`gb.c`) | one field, set once; read where each mechanism lives, no table; `test_core`, `test_api_contract` (the DMG-A is the DMG-B's enumerator, the Game Boy Light the MGB's) |
| M2, boot ROMs and post-boot states (D9, D20) | each unit's reset; `tests/sameboy-compare/post-boot-*.txt` | the DMG-0's from gb-c's own run (`gbc_post_boot_dmg0`), the MGB's from SameBoy (`sameboy_post_boot_mgb_checksum_*@mgb`); `test_post_boot`, `test_boot_handoff@<model>` |
| M3, the MGB's nine cases (D12) | `gb.c`, `oam_bug.c`, `joypad.c`, `ppu.c`, `apu.c` | each read from the model at its mechanism, each with the test that turns red without it ("Step 4 as built") |
| M4, the DMG-0 | the DMG-B's code | nothing but its boot ROM and post-boot state; D19 and D25 apply to it as to the DMG-B |
| M5, the DMG-C's landing (D13) | `land_write()`, `bus.c` | one model-dependent step, no new state; `test_ppu` "DMG-C ..." sweeps; Mealybug's seven tests of difference 2 |
| M6, lists that name their models (D21) | `cmake/GbRomTest.cmake`, `tests/roms/models.cmake` | `MODELS`; 98, 142 and 163 registrations on the DMG-0, the DMG-C and the MGB; `GB_ROM_PENDING` and `GB_ROM_PENDING_MODELS` empty |
| M7, the first pixel (D19) | `first_pixel_hold()`, `first_pixel_capture()`, `ppu.c` | a held pixel and the AND with the next dot, on the DMG-0, B and C; H1 whole; `objects-tall` a known difference, the rest of its picture compared |
| D6, the DMG-B's fetcher bits | `sameboy_frames_objects-lcdc2`, `-3`, `-4`, `-6` | pass; red with the DMG-C's landing on the DMG-B |
| D10, power-on RAM | `power_on_ram()`, `gb.c` | the DMG-B's on the DMG-0 and the DMG-C, SameBoy's on the MGB (`sameboy_power_on_ram@mgb`) |
| D11, the hacks per model | `docs/HACKS.md` | H1 and H2 on the DMG-0 and the DMG-C; H1 without pixel 0 on the MGB; nothing new behind `GB_HACKS` |
| D14, save states | `state.c` | the core's model written, another model refused, version unchanged; a digest per new model, the DMG-B's unchanged |
| D22, `oam_bug.c` | `src/core/oam_bug.c` | moved with no behaviour change, then the MGB's cases |
| D23, the frontend | `src/frontends/sdl3/loop/model.c`, `sdl/` | "Model" in the menu and the settings, a boot ROM per model by SHA-256; `gb-headless --model` |
| D25, `LCDC.5` and the late window start | `land_write()`, `window_check()` | the clear in the first step on the DMG-0, B and C; no lost column on the DMG-C; six comparisons pinned as known differences |

Nothing in the phase is a patch: no new hack, no table of results and no
ROM detection entered, and the two places where the DMG-B leaves SameBoy
(D19, D25) each rest on a DMG-B photograph and are pinned, frame and
line, against SameBoy.

Open questions: Q1–Q7 are decided (D18–D24). Deferred, each written
where it belongs:

- M7's shade gap: every reference uses shades 0 and 3, so the AND is not
  told apart from "the lighter shade wins". A test that changes `BGP` to
  shades 1 and 2 at pixel 0's boundary would settle it (comment in
  `ppu.c`).
- AGE `oam-read-dmgC-cgbBC` and `oam-write-dmgC` on the DMG-C, `EXPECT
  fail`: they read the power-on OAM of their author's device (D18).
- `mgb_oam_dma_halt_sprites`, `EXPECT fail`, as SameBoy ("Held-out run").
- The frame bookkeeping's start with no boot ROM ("Step 3 as built").
- The MGB's 4 clocks of `P15`: SameBoy's number, which no program can
  observe ("Step 4 as built").
- Which model is entered in GBEmulatorShootout: phase 22 (D15).

**Blargg `cpu_instrs` on the MGB** (maintainer's decision, 2026-12-11).
The gate asks for no divergence from the `0x0100` handoff. The ROM reads
the MGB's A, `$FF`, as a CGB and stops in `STOP` after its first test
("Step 4 as built"); SameBoy and gb-c agree on the 1,392,797
instructions up to it and both stand still. The criterion is met as
that: no divergence over the part of the ROM an MGB runs.

**The M161 comparison with docboy** (maintainer's decision,
2026-12-11). The first pixel's criterion names it with the commercial
ROMs; it was measured in step 6 ("Step 6 as built"), before D25 changed
where clearing `LCDC.5` lands, and was not repeated after it: the
comparison is with docboy by a tool that is off by default, the 26
comparisons with SameBoy were repeated with D25 and at closing, and the
criterion's reading is the first pixel's.

Sizes, with their headers: `oam_bug.c` 254 of 400, the bus 788 of 1,000,
the PPU 1,848 of 4,000, the APU 1,659 of 2,500, the joypad 208 of 250,
`state.c` 573 of 600; the SDL3 frontend 5,961 lines against its
indicative 6,500.

Counts at closing, preset `dev` with the SameBoy comparisons and the
held-out tests on: 2,437 tests registered; in the cloud 2,409 pass, 27
local ones are skipped and one fails, `mgb_oam_dma_halt_sprites` before
its `EXPECT fail`; on the
maintainer's machine, with the local ROMs, 2,436 pass, none is skipped
and the same one fails. The comparison that pins that test's picture
was registered after these runs, the 2,438th test. The gate's remaining line, the model picked from the SDL3 player's menu
with each boot ROM, was the maintainer's own. The first check found
that a reset with the same model kept the boot ROM it had ("Step 7 as
built", "Boot ROMs"; PR #187); with every reset reading it anew, every
line of the checklist passed on 2026-12-12.

## Amendments applied by this change

- `docs/ROADMAP.md`: phase 12 gets its section (scope, deliverables,
  gate) from this dossier; the MGB's cases gain M3's (e) and (i).
- `AGENTS.md`: a row for the OAM corruption bug (D22), and the rule for
  models notes the first pixel (D19).
- `docs/research/dmg-revisions.md`, 4: the first pixel is adopted (D19).

## Decision log

| # | Decision | Taken |
|---|---|---|
| D1–D5 | Scope, the DMG-C's two differences, the rule for models, oracles, the ladder | Maintainer, 2026-12-10 (PR #134) |
| D6 | A synthetic `sameboy_frames` ROM family writes `LCDC.2`, `.3`, `.4`, `.6` in mode 3 | Maintainer, 2026-12-11 |
| D7–D14, D16, D17 | Confirmed as proposed, one at a time | Maintainer, 2026-12-11, when the code started |
| D15 | Confirmed, amended: the Game Boy Light enters as a name for the MGB (`GB_MODEL_MGL`), with a unit test as the DMG-A's | Maintainer, 2026-12-11 |
| D18 | Q1: the DMG-C's gate is differences 1 and 2 | Maintainer, 2026-12-11 |
| D19 | Q2: the first pixel enters the DMG-0, the DMG-B and the DMG-C; H1 whole; not the MGB | Maintainer, 2026-12-11, after the measurements on `main` and on the maintainer's machine |
| D20 | Q3: the DMG-0's post-boot state from gb-c's own run of its boot ROM | Maintainer, 2026-12-11 |
| D21 | Q4: `MODELS` in the lists; the DMG-B keeps every test | Maintainer, 2026-12-11 |
| D22 | Q5: `oam_bug.c`, a strict row of 400 lines | Maintainer, 2026-12-11 |
| D23 | Q6: a "Model" entry in the SDL3 player | Maintainer, 2026-12-11 |
| D24 | Q7: the held-out tests | Maintainer, 2026-12-11 |
| D25 | D18's first case: clearing `LCDC.5` in `LCDC`'s first step on the DMG-0, B and C; the DMG-C's late window start keeps its column; six SameBoy comparisons become known differences. AGE's two OAM tests stay `EXPECT fail` | Maintainer, 2026-12-11, after the measurements of step 5 |
| Step 6 | The first pixel's held pixel stays out of a save state, as the framebuffer; a load clears it | Maintainer, 2026-12-11 |
| Step 4 | Blargg `cpu_instrs` on the MGB: the gate's "no divergence" is met over the 1,392,797 instructions an MGB runs before the ROM's `STOP`, where SameBoy stands still too | Maintainer, 2026-12-11 |
| Step 7 | The model picked in the SDL3 menu applies at the next reset or ROM load (D23), not at once as SameBoy's menu | Maintainer, 2026-12-11 |
| Held-out | `mgb_oam_dma_halt_sprites` kept `EXPECT fail`, as SameBoy's MGB fails it | Maintainer, 2026-12-11 |
| Step 7 | Every reset of the player reads the boot ROM anew, as SameBoy's; fixed before closing (PR #187) | Maintainer, 2026-12-11 |
| — | Phase 12 closed: every gate criterion met, the model's menu checked on the maintainer's machine; phase 13 active; the held-out tests run as gate tests | Maintainer, 2026-12-12 |

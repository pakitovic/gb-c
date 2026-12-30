# vibe-gb-tests — what an object sees of an OAM DMA, and a WX edge

A research note, not a dossier. On 2026-12-30 the maintainer decided to register the eleven ROMs of [vulcandth/vibe-gb-tests](https://github.com/vulcandth/vibe-gb-tests) and to look for the mechanism of each failure, **without changing the core**. gb-c passes 7 of the report's 44 rows. This note explains the other 37 with five rules, says what supports each one, and leaves the change to the maintainer.

- Tests: `tests/roms/vibe-gb-tests.cmake` (68: 17 pictures on 4 models) and `tests/sameboy-compare/vibe-gb-tests.cmake` (40).
- Report: `tests/roms/reports/vibe-gb-tests.toml`.
- Read at: vibe-gb-tests `8610656`, vibeEmu `6034ccd`, SameBoy `ea667ad7`.

## The evidence

The author ran each measurement ROM on a CGB-B, a CGB-C, a CGB-D and a Game Boy Advance. The three CGBs agree on everything. The chip of the GBA is not known beyond the group `which.gb` prints, "AGB 0/A/A E". **No CGB-E was measured**, so none is registered, and nothing here says what one does.

How far to trust it:

- The numbers (reads of `STAT` counted by the CPU) were transcribed by hand from the screen, and some were reported without a photograph.
- The reference pictures are drawn by the author's scripts from the shapes in the photographs and the ROM's font. They are not captures. A single wrong pixel in one would not have been seen.
- One person ran them, on one unit of each model, and says that the tests were developed with AI assistance and that the explanations of the hardware are interpretations.
- vibeEmu's own tests at `6034ccd` assert all eleven (the suite's README still lists older builds, wrong on BUS, MAP and TAG), but it is the same author's emulator, adjusted to these ROMs. It shows that the readings fit one model, not that the model is right.

So each rule below also names what supports it outside this suite. Rule 1 has it, from hardware. Rule 5 has another emulator. **Rules 2, 3 and 4 have nothing else.**

## The results

Pixels that differ from the reference, gb-c on `main` at `1fdee0a`; the three CGBs give the same figures. The last two columns are the rules each picture needs: with all five in a throwaway copy of the core every picture passes, and leaving out any one named here fails it again.

| ROM | Page | CGB-B, C, D | AGB-A | Rules, CGB | Rules, AGB |
|---|---|---|---|---|---|
| `oam_dma_sprite_fetch_hblank` | | 648 | 428 | 1, 3 | 1 |
| `oam_dma_frame_start_and_obj_fetch_pixels` | | 308 | 116 | 1, 3 | 1 |
| `oam_dma_release_sprite_selection` | | 896 | 896 | 1 | 1 |
| `oam_dma_top_edge_sprite_pixels` | | 155 | 155 | 1 | 1 |
| `oam_dma_scan_resume` | | 210 | 210 | 1 | 1 |
| `oam_dma_vblank_obj_latch` | | pass | pass | | |
| `oam_dma_obj_word_update` | | 32 | pass | 3 | |
| `oam_dma_obj_tile_fetch` | A | 20 | 4 | 2, 3 | 2 |
| | B | 60 | pass | 3, 4 | |
| `oam_dma_obj_tile_source` | A | 36 | pass | 3, 4 | |
| | B | pass | pass | | |
| `oam_dma_obj_fetch_latch` | A | 88 | pass | 4 | |
| | B | 24 | pass | 4 | |
| `window_wx_trigger_timing` | WX00, WX01, WX02 | pass | pass | | |
| | EDGE 0E | 512 | 512 | 5 | 5 |

## Against SameBoy

On the CGB-B, the CGB-C, the CGB-D and the AGB-A gb-c draws what SameBoy does in 680 frames from power-on, on every page of ten of the eleven ROMs. These failures are SameBoy's own, of the model gb-c takes from it, and not a slip in taking it.

The eleventh, `oam_dma_vblank_obj_latch`, passes on gb-c and not on SameBoy, whose first line of a frame has no object there (frame 257: 6 pixels of line 0). It shows an object latched before VBlank on the first line after it.

## The rules

`dest` is the number of bytes copied: it goes from the start-up, through 0 (the first address set, nothing copied yet), to 160.

### Rule 1: the scan of mode 2 meets the DMA at each entry's own dot

The PPU reads one OAM entry every 2 dots; the DMA copies one byte every 4. While a byte is being copied the OAM is the DMA's, and the entry read on that dot is not selected. Before the first byte is copied, the start-up included, it is still the PPU's.

gb-c asks whether a DMA is running with the state the DMA had at the end of the last M-cycle, and counts the start-up as running. So does SameBoy: `add_object_from_index()` (`display.c:611-634`) reads `GB_is_dma_active()`, and mode 2 does not catch the DMA up as mode 3's reads do (`display.c:802-818`). Its author marks both points as unverified ("it needs verification", `:620`; "what happens in the last and first M cycles?", `:600`). gb-c has the same division: `dma_sync()` runs in mode 3 only. The two entries of an M-cycle then share one answer, and the edges of a DMA fall up to two entries away.

This explains the five ROMs whose timing fails: by itself on the AGB, and three of them by itself on the CGB.

**Supported from outside.** Gambatte's `oamdma/late_sp*` ROMs start a DMA against the scan of one object, and their expected values were taken on a CGB-CPU-04 (the `cgb04c` in their names). gb-c runs them on the CGB-C, where 13 of the 30 are known failures (`docs/research/phase-15.md`, "Step 17"). With this rule the seven at single speed pass, and the eleven that passed still do. vibe-gb-tests' README also reports Gambatte passing `release_sprite_selection`, `top_edge_sprite_pixels` and `scan_resume`.

**Open: double speed.** There a byte takes 2 dots, and the rule as written fixes four of the six late starts that fail and breaks two that pass (`late_sp01x_ds_1`, `late_sp39x_ds_1`): the edge is half a step off. No ROM here runs in double speed.

**Open: the DMG.** The rule moves the DMG's verdicts on the same ROMs in both directions (two gained, two lost). Its scan runs 2 dots later than the CGB's, so its edges have to be measured on their own.

### Rule 2: the DMA's start-up puts OAM word 0 on the bus

An object fetch reads the tile and attribute bytes as one 16-bit word. On the dot before the first byte is copied, the DMA already drives its own address, 0: the fetch gets the word at `$FE00` instead of the object's. Seen on page A of `oam_dma_obj_tile_fetch` at write time 118, on the CGB and the AGB alike.

### Rule 3: a CGB's object fetch reads the word of the last byte copied, an AGB's the word of the next

During the copy the fetch reads the OAM at the DMA's address, not at its own. SameBoy, and gb-c on every model, takes the address the DMA is about to write, `dest & ~1` (SameBoy `display.c:595-609`). The GBA's pictures agree with that. The CGBs' need the word of the byte just written, `(dest - 1) & ~1`. The two differ on every other byte, which is why the consoles give different checksums for the same scene (`NEXT`: `3C53` on the CGBs, `AAC4` on the GBA).

### Rule 4: on a CGB, a fetch at the handover of a byte reads nothing

On the dot before a byte is written and on the dot of the write itself, a CGB's fetch gets no word, and the tile and attribute latches keep what the last read left in them. The end of the transfer has no such dot before it, and the first byte none on its own write. The AGB needs no such rule.

The weakest of the five: the two dots were found by trying all four phases of the byte against BUS, MAP and TAG, not by a measurement made for it.

### Rule 5: a WX that matches during the window's first tile does not match again

In `EDGE 0E` the window starts with `WX` = 7, and the program writes 8 while its first tile is being fetched. gb-c takes the comparison again on the write and, with the window's fetch under way, one pixel further on: `p->window_fetching` in `wx_glitch_update()` (`ppu.c`), SameBoy's `window_is_being_fetched` (`display.c:913`). It matches, so the fetch reads no VRAM, keeps the background's tile, and draws an 8-pixel bar the consoles do not show.

Without the match while the window is being fetched, the bar goes. Not comparing again on the write is not enough. SameBoy cites no test for that term. vibe-gb-tests' README reports Gambatte drawing the picture right.

## What the rules do to the other tests

The five rules, together in the throwaway copy, against the 15,249 tests of `main` at `1fdee0a` (`release` preset, with hacks and the SameBoy comparisons; the commercial games, not in the cloud, were skipped). 26 tests leave their noted result, and no test of the hardware is lost:

- **Seven known failures now pass:** Gambatte's `late_sp00x_2`, `late_sp01x_2`, `late_sp01y_1`, `late_sp02x_2`, `late_sp39x_2`, `late_sp39x_4` and `late_sp39y_1` on the CGB-C (rule 1).
- **Nineteen comparisons with SameBoy diverge**, as they must, since SameBoy has none of the rules:
  - rules 1 to 4: `dma-stat`, `dma-ppu-rom`, `dma-ppu-wram`, `dma-ppu-vram`, `dma-ppu-halt`, `dma-ppu-halt-vram` and `dma-ppu-halt-ime`, each on the CGB-E and on the AGB-A;
  - rule 5: `window-wx-4`, `window-wx-conflict-1`, `window-wx-conflict-2`, `cgb-window-wx-conflict-1` and `ds-window-wx-4`, on the CGB-E. No Mealybug, AGE or Gambatte ROM of the window changes, so nothing registered tells the two behaviours apart but `EDGE 0E`.

Twelve of the nineteen are on the CGB-E, the revision nobody measured. A change limited to the revisions with a measurement would leave them as they are.

## What is left for the maintainer

The prototype is not in the repository, since the decision was not to touch the core. If the core changes, the proposal is one change per group, each behind the tests that already fail for it:

1. **Rule 1, at single speed on the CGB and the AGB.** Hardware from two sources, and seven Gambatte known failures with it.
2. **Rule 5.** One term removed.
3. **Rules 2 to 4.** One source each. They would depart from SameBoy on the CGB alone, for a case a game meets only by starting a DMA in the middle of a visible line.

Each departs from SameBoy, so each needs the maintainer's decision (`AGENTS.md`, "Other models from phase 12 on": a behaviour enters when a hardware reference taken on that model shows it). The CGB-E is the question that comes with all of them: there is no measurement, and following SameBoy there would split it from the D.

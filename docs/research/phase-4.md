# Phase 4 research dossier — DMG PPU with Pixel FIFO

This is the phase 4 dossier required by the phase cycle in `AGENTS.md`. It is
written before any phase 4 code and reviewed by the maintainer first. It
lists the hardware mechanisms in scope, how SameBoy and docboy model them and
where they differ, the pitfalls gb-cycle hit, the ROM test lists that
`docs/research/phase-1.md` (D3) left to this phase, and the decisions taken
with the maintainer (D-numbers, decision log at the end).

**Status: reviewed, 2026-12-03; closing review done, 2026-12-04; held-out
run done and phase closed by the maintainer, 2026-12-04.** D1–D4
were accepted at the review (D2 with one change: palettes per suite); Q1–Q7
were put to the maintainer one at a time and are decided (D5–D11).
`AGENTS.md` gained anti-hack rule 8 (last-resort hacks) during the review.
Every ladder rung passes and the closing review (below) found every
mechanism implemented as a mechanism; Q8 is deferred. The held-out run
(below) closed the gate: 27 of 38 pass and every failure is classified by
mechanism.

Phase 4 adds the DMG PPU, OAM DMA and the boot ROM run by gb-c itself. From
this phase on the PPU registers stop reading `$FF` (`docs/research/phase-3.md`,
D5), `LY` drives Blargg's and Mooneye's waits, and `gb_run_frame()` ends on a
real VBlank.

## Sources (pinned)

| Source | Version | Read |
|---|---|---|
| SameBoy | commit `ea667ad79aa28409f034b1fd6da7304e1844750d` (the one `tools/sameboy-compare` pins) | `Core/display.c` (`GB_display_run`, `GB_lcd_off`, `GB_STAT_update`, fetcher), `Core/sm83_cpu.c` (`dmg_conflict_map`, `cycle_write`), `Core/memory.c` (DMA, `is_addr_in_dma_use`, VRAM/OAM blocking), `Core/gb.c` (`reset_ram`) |
| docboy | commit `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | `ppu/ppu.cpp` (3,914 lines, CGB included), `dma/dma.cpp`, `lcd/lcd.cpp` |
| Pan Docs | commit `8d8f5d10` | "Rendering overview", "Pixel FIFO", "LCD Status Registers", "LCDC", "OAM", "OAM DMA Transfer", "Accessing VRAM and OAM", "Window", "Palettes", "Power Up Sequence" |
| GBCTR (Gekkio) | Typst source, commit `8a7a0128` | `peripherals/dma.typ` (OAM DMA timing and address decoding), `peripherals/ppu.typ` (registers only), `peripherals/boot-rom.typ`. Its "OAM DMA bus conflicts" section is still `TODO` |
| Mooneye Test Suite | commit `31510e12`, sources | `acceptance/ppu/*`, `acceptance/oam_dma/*`, the `*_timing` tests, `manual-only/sprite_priority`, `common/` |
| c-sp `game-boy-test-roms` | v7.0 (`tests/roms/sources.cmake`) | `dmg-acid2`, `mealybug-tearoom-tests`, `age-test-roms`, `bully`, `strikethrough`, each suite's `game-boy-test-roms-howto.md` |
| GBEmulatorShootout | `gbdev/GBEmulatorShootout`, commit `e7e6d807` | `testroms/*.py` (runtimes, references, palette), `testroms/daid/ppu_scanline_bgp.asm` |
| BullyGB | commit `e24fe6fd`, sources and wiki | `src/tests.asm`, `src/tests/*.asm` |
| gb-cycle | local checkout | `docs/hardware/PPU.md`, `PPU-REIMPLEMENTATION.md`, `DMA.md`, `BOOT-ROM.md`, `MEMORY.md`, test-runner source data: lessons and source data only (`AGENTS.md`, oracles) |

## One dot clock, two consumers

The PPU runs on the same 4 MiHz clock as the system counter of phase 3: one
dot is one T-cycle on DMG (Pan Docs, "Rendering overview"). A frame is 154
lines of 456 dots, 70,224 dots, which is `GB_CLOCKS_PER_FRAME`. Mode 3 is
the only part of the line whose length is not fixed.

Metaphor: the PPU is a printing press fed by a conveyor belt. The fetcher
puts tiles on the belt (the FIFO), the press stamps one pixel per dot off its
end, and anything that makes the fetcher late (a scroll offset to throw
away, a window to set up, an object to fetch) stops the press. The line
always lasts 456 dots, so every stall in mode 3 is taken out of mode 0.

## Mechanisms in scope

### M1. Frame and line timing

- 154 lines of 456 dots; lines 0–143 go through mode 2 (80 dots), mode 3
  (172 to 289 dots) and mode 0 (the rest); lines 144–153 are mode 1 (Pan
  Docs, "PPU modes").
- **`LY` is not the line counter on every dot.** On line 153, `LY` reads
  `$00` a few dots into the line (Pan Docs, "Line 153"), so `LYC` = 0
  matches during VBlank. SameBoy splits what `LY` reads (`io_registers[LY]`)
  from what the comparator sees (`ly_for_comparison`), which is `-1` (no
  match) for a few dots at every line change and on line 153
  (`display.c:2153-2236`). docboy disables the comparator at dot 454 and on
  dots 2–6 of line 153 (`Ppu::is_lyc_eq_ly`, citing `lcdon_timing` and
  `ppu_scanline_bgp`).
- Tests: Mooneye `intr_1_2_timing-GS`, `intr_2_0_timing`, `vblank_stat_intr-GS`,
  `stat_lyc_onoff`; AGE `ly-dmgC-cgbBC`.

### M2. The STAT interrupt line

- STAT requests an interrupt on the **rising edge** of one internal line,
  the OR of the selected conditions: `LYC == LY`, mode 0, mode 1, mode 2
  (Pan Docs, "INT $48 — STAT interrupt"; docboy `Ppu::update_stat_irq`). While one
  condition holds the line high, a second one cannot raise another request
  ("STAT blocking", Mooneye `stat_irq_blocking`).
- **DMG specifics**, all in SameBoy and docboy:
  - At line 144 the mode 1 condition is also raised by the mode 2 select
    bit (`vblank_stat_intr-GS`; docboy `raise_stat_irq`).
  - **Spurious STAT interrupts:** writing `STAT` on DMG behaves as if `$FF`
    were written for a moment, so a write during modes 0, 1, 2 or with
    `LY == LYC` can request an interrupt (Pan Docs, "Spurious STAT
    interrupts"; it says one M-cycle). SameBoy holds `$FF` for one T-cycle
    (`GB_CONFLICT_STAT_DMG`), docboy applies the value one T-cycle late.
  - The mode 2 condition is evaluated only at the mode transition, not on
    every dot (docboy's comment, `raise_stat_irq`).
- Tests: Mooneye `stat_irq_blocking`, `stat_lyc_onoff`, `intr_2_*`; AGE
  `stat-int-dmgC-cgbBCE`.

### M3. VBlank

- `IF` bit 0 at the start of line 144, together with mode 1 (Pan Docs,
  "INT $40"). `gb_run_frame()` returns there and the `vblank` callback fires
  (`include/gb/gb.h`).
- With the LCD off there is no VBlank; `gb_run_frame()` then runs
  `GB_CLOCKS_PER_FRAME` clocks, as the header says and as SameBoy's
  "artificial" VBlank does (`GB_VBLANK_TYPE_ARTIFICIAL`, `display.c:1596`).

### M4. Mode 2: OAM scan

- 80 dots, one OAM entry every 2 dots; an object is selected when
  `LY + 16` falls in `[Y, Y + height)`, `height` from `LCDC.2`; at most 10
  per line, in OAM order; X is not checked (Pan Docs, "OAM", "Selection
  priority").
- OAM is the PPU's during mode 2 (M7).
- If OAM DMA is active during the scan, no object is selected on DMG (Pan
  Docs, "OAM DMA Transfer"; M10).

### M5. Mode 3: fetcher and FIFOs

The heart of the phase (Pan Docs, "Pixel FIFO"; SameBoy
`advance_fetcher_state_machine`, `render_pixel_if_possible`; docboy's
`pixel_transfer_*` and `*_prefetcher_*` steps):

- **Background fetcher**, 2 dots per step: tile number, tile data low, tile
  data high, push into the BG FIFO when it is empty (8 pixels). Tile map and
  data addressing from `LCDC.3`, `LCDC.4`, `SCX`, `SCY`, `LY`.
- **Start of the line:** 12 dots before the first pixel (two tile fetches,
  the first discarded; Pan Docs, "Mode 3 length", note on the first 12 dots).
- **`SCX % 8` discard:** that many pixels of the first tile are dropped, one
  per dot (Mooneye `hblank_ly_scx_timing-GS`, `intr_2_mode0_timing`).
- **Window:** `WY == LY` latched once per frame; inside the frame, the
  window starts when the pixel counter reaches `WX - 7` with `LCDC.5` set;
  the fetcher is reset onto the window map (6 dots) and the internal window
  line counter advances only on lines where the window was drawn (Pan Docs,
  "Window"). `WX` = 0 and `WX` = 166 are edge cases both oracles model.
- **Objects:** when the pixel counter reaches an object's X, the BG fetcher
  is paused, the object's tile is fetched (6 dots plus the wait for the BG
  fetch in progress: Pan Docs, "OBJ penalty algorithm"), and its pixels are
  merged into the OBJ FIFO, where an already present non-transparent pixel
  wins (DMG priority: lower X, then lower OAM index).
- **Pixel mixing:** BG/window pixel 0 or `LCDC.0` clear → object wins unless
  its BG-priority bit is set and the BG pixel is 1–3; palettes `BGP`, `OBP0`,
  `OBP1` are applied as the pixel leaves the FIFO.
- **Debug layers** (not a hardware mechanism): BG, window and object
  switches mask the pixel as it leaves the FIFO and never touch timing; the
  window needs a debug-only "window fetcher" bit per BG FIFO entry. Design
  note, not a decision of this dossier: `docs/research/debug-layers.md`.
- **Mid-line palette writes on DMG:** for one T-cycle the PPU sees the OR of
  the old and new palette (SameBoy `GB_CONFLICT_PALETTE_DMG`; docboy
  `last_bgp`, citing Mealybug `m3_bgp_change`). daid's `ppu_scanline_bgp`
  accepts three hardware results, one of them this OR (shootout
  `testroms/daid.py`).
- Tests: `dmg-acid2`, `sprite_priority`, Mooneye `intr_2_mode0_timing_sprites`;
  held-out Mealybug `m3_*`, AGE `m3-*`.

### M6. Mode 0 and the end of the line

- Mode 0 starts when the 160th pixel leaves the FIFO and lasts until dot 455
  (Pan Docs). STAT reads mode 0, the mode 0 condition rises (M2).
- On DMG, the transition from VBlank to the first OAM scan reads mode 0 for
  a moment (docboy `tick_stat`, case 3; SameBoy's `display_state` 7 edge).

### M7. CPU access to VRAM and OAM

- Mode 2: OAM blocked. Mode 3: OAM and VRAM blocked. Blocked reads return
  `$FF`, blocked writes are ignored (Pan Docs, "Accessing VRAM and OAM").
  With the LCD off everything is accessible.
- **The edges are not the mode boundaries.** SameBoy keeps separate
  `oam_read_blocked`, `oam_write_blocked`, `vram_read_blocked` and
  `vram_write_blocked` flags and changes them a few dots before or after the
  STAT mode (`display.c:1697-1834`). Mooneye `intr_2_oam_ok_timing`
  and AGE `oam-read-dmgC-cgbBC`, `oam-write-dmgC`, `vram-read-dmgC` measure
  them.
- `$FEA0–$FEFF` on DMG: reads depend on the PPU mode (Pan Docs, "FEA0–FEFF
  range"); deferred from phase 3, done at rung 2 (decision log).
- Mooneye `bits/mem_oam` checks which OAM bits are readable (all of them).
- **Not in scope:** the OAM corruption bug (phase 5).

### M8. When inside the M-cycle a register write reaches the PPU

Phase 3 placed every access at the start of its M-cycle (SameBoy's lazy
model; `docs/research/phase-3.md`, D4) and deferred the sub-M-cycle cases to
this phase. They come in two groups:

- **Per-register write timing.** SameBoy's `dmg_conflict_map`
  (`sm83_cpu.c:56-68`) moves each PPU register write by −2 to +1 T-cycles
  inside the M-cycle: `SCY` one early (`READ_NEW`), `LYC` and `WY` at the
  start (`READ_OLD`), `IF` one late (`WRITE_CPU`), `STAT` with the `$FF`
  glitch (M2), palettes and `LCDC` two early with an OR phase, `WX` and `SCX`
  with their own cases. docboy applies DMG `STAT` one T-cycle late and
  palettes through `last_bgp`.
- **`IF` with PPU sources** (deferred from phase 3, M1): `IF` written one
  T-cycle late; a halted DMG CPU sampling `IF` at 2 + 2 T-cycles; dispatch
  clearing `IF` 2 T-cycles into its last M-cycle; the PCL push onto `IF`.
  With STAT and VBlank requests at any T-phase these become observable
  (Mooneye `intr_2_*`, `halt_ime*`, `di_timing-GS`; SameSuite
  `interrupt/ei_delay_halt`).
- **SameBoy says some of these are hacks.** Its own comments: the `STAT`
  write at `display_state` 7 "is a hack to simulate this effect"; the DMG
  `LCDC` write is preceded by "Hacks ahead"; the palette and `LCDC` cases
  involve "some 'time travel' … off-by-1-T-cycle timing issue in the PPU
  implementation". docboy has its own: `update_stat_irq_for_oam_mode` keeps
  the line high in a case it calls "bizarre". D8 decides how gb-c treats
  them.

### M9. LCD off, on and restart

- `LCDC.7` = 0: `LY` = 0, STAT mode 0, VRAM and OAM free, the comparator
  sees `LY` = 0 (SameBoy `GB_lcd_off`, `display.c:562-592`).
- `LCDC.7` = 1: the first line is special: no OAM scan is visible (STAT
  reads mode 0 for its first 80 dots), and mode 3 starts a few dots later
  than on a normal line (docboy `oam_scan_after_turn_on`,
  `hblank_first_line_after_turn_on`; Mooneye `lcdon_timing-GS`,
  `lcdon_write_timing-GS`).
- The first frame after turning the LCD on is not shown by the LCD; SameBoy
  skips it (`frame_skip_state`, `GB_FRAMESKIP_LCD_TURNED_ON`).

### M10. OAM DMA

All of it is phase 4 (phase 1, decision log, "OAM DMA belongs to phase 4, bus
side included").

- **Timing** (GBCTR, "OAM DMA transfer timing"): the `DMA` write is a
  request; the next M-cycle resets the counter, and each of the following
  160 M-cycles copies one byte, `$XX00` to `$FE00` first. docboy: 4 DMA
  ticks (8 T-cycles) before the first copy. `DMA` reads back the last value
  written (GBCTR).
- **Restart:** writing `DMA` during a transfer starts a new one; the old one
  keeps running until the new one starts (SameBoy `dma_restarting`; Mooneye
  `oam_dma_restart`).
- **Source decoding:** `$00–$7F` external bus (ROM), `$80–$9F` VRAM bus,
  `$A0–$FF` external bus with the RAM chip select (GBCTR). On DMG the work
  RAM sits on the external bus, so `$E0–$FF` read work RAM: `$FE` copies
  `$DE00` and `$FF` copies `$DF00` (Mooneye `oam_dma/sources-GS`, verified on
  DMG; SameBoy masks `& ~0x2000`; docboy clears bit 13).
- **CPU bus conflicts on DMG:** while the DMA uses a bus, a CPU access to
  that bus sees the DMA's byte (reads) or is lost (writes); HRAM and I/O stay
  free; OAM reads `$FF` (Pan Docs, "OAM DMA bus conflicts"; SameBoy
  `is_addr_in_dma_use`, `memory.c:253-269`). BullyGB's "DMA Bus Conflicts"
  executes code from ROM during a transfer and checks the instructions it
  actually ran.
- **PPU against DMA:** during mode 2 no object is selected; during mode 3
  the PPU reads whatever word the DMA is writing (Pan Docs; docboy's
  `oam.write_request` comment cites Ashiepaws `strikethrough`). SameBoy
  (rung 7): while the DMA's destination is 1-`$9F`, a PPU OAM read gets
  the word being written, `oam[(dest & ~1) | (addr & 1)]` (`oam_read`,
  `display.c:595-609`); before each mode 3 read of OAM or VRAM the DMA is
  run up to that dot (`dma_sync`, `display.c:802-818`), and a dot's reads
  happen as it starts. The scan's Y and X buses are the same latches as
  the object fetch's tile and attribute reads ("They're the same bus",
  `gb.h:606-611`).
- Tests: Mooneye `oam_dma/basic`, `reg_read`, `oam_dma_start`,
  `oam_dma_timing`, `oam_dma_restart` and the `*_timing` family that times
  CPU accesses with DMA; `strikethrough`; BullyGB.
- **HALT** (maintainer's decision, 2026-12-04, aligning with SameBoy): the
  DMA does not advance in M-cycles the CPU spends halted (SameBoy
  `GB_dma_run`, `memory.c:1882`), and SameBoy runs one M-cycle of it as a
  request wakes the CPU or starts any dispatch (`GB_cpu_run`,
  `sm83_cpu.c:1640-1661`, marked "TODO: verify the timing!"). No hardware
  test was found either way; open question Q8.
- **SameBoy against Pan Docs in mode 2** (maintainer's decision,
  2026-12-04, rung 7): with a DMA active and the CPU running, SameBoy's
  scan does not update the Y and X it read last (`display.c:613-616`), and
  `STAT` reads mode 0 instead of 2 until the transfer ends
  (`GB_STAT_update`, `display.c:526-528`; `GB_dma_run`,
  `memory.c:1889-1892`). Pan Docs says no object is selected. gb-c follows
  SameBoy; the stale values select nothing unless they happen to match the
  line.
- **VRAM source during mode 3** (maintainer's decision, 2026-12-04, rung
  7): when the DMA reads VRAM, the PPU's VRAM read is mixed with the DMA's
  address and that byte lands in OAM (SameBoy `vram_read`,
  `display.c:834-858`, DMG branch), as SameBoy does.

### M11. The boot ROM on gb-c

- `$0000–$00FF` reads the boot ROM until `$FF50` bit 0 is written with 1;
  the bit only goes from 0 to 1; bits 7–1 read 1 (GBCTR, "Boot ROM
  registers"). BullyGB expects `$FF50` to read `$FF` after boot and to
  ignore writes.
- From this phase `gb_reset()` with a boot ROM starts at `$0000` and
  `tools/sameboy-compare` compares from there (phase 1, D5; ROADMAP gate).
- Without a boot ROM the core still starts at `$0100` in its own post-boot
  state (phase 3, D6). Which PPU fields that state must hold is D9.

### M12. Picture output

- The core writes shade indices (0–3, after the palette) into the
  frontend's buffer as pixels leave the FIFO (`gb_set_framebuffer`); the
  buffer holds a whole frame only at the `vblank` callback (`gb.h`).
- LCD off: nothing is drawn; SameBoy outputs a blank (white) frame at each
  artificial VBlank. The first frame after LCD on is blank too (M9).
- The ICD callbacks (`icd_pixel`, `icd_hreset`, `icd_vreset`) have no test
  before the SGB phase (phase 16); proposed deferral in D4.

### M13. Power-on RAM contents

- WRAM powers on with garbage on hardware. Until D6, gb-c filled it with `$00`, as
  SameBoy does with its randomness off (`GB_random()` returns 0 when
  disabled; `reset_ram`, `gb.c:1454-1514`).
- BullyGB's "Uninitialized RAM State" fails when every WRAM byte is `$00`
  or `$FF` (`initram.asm`). SameBoy with randomness on fills DMG-B WRAM with
  a pattern that ORs and ANDs random bytes by `i & 0x100`. Q2.

## How SameBoy and docboy are built

- **SameBoy:** one coroutine, `GB_display_run(gb, cycles)`, with about 43
  resumable states (`GB_STATE` macros) that consumes the cycles it is given
  and returns; it is called every time the CPU advances, i.e. in blocks of
  up to an M-cycle. Mode 3 loops dot by dot; the other modes jump.
  2,498 lines with CGB, SGB and debugger hooks. The register-write timing
  lives in the CPU (`cycle_write` and the conflict maps), not in the PPU.
- **docboy:** one function per dot of the line (a dispatch table), called
  every T-cycle in lockstep with the rest of the machine; the write timing
  lives in the PPU as pending writes. 3,914 lines with CGB.
- **Where they differ in this phase:** where the write offset lives (CPU
  map against PPU-side delays), the `STAT` write glitch (`$FF` for one
  T-cycle against a 1 T-cycle delayed write), and the encoding of the `LY`
  comparator gaps (M1). Both cite the same tests for the same edges.
- **Their own admitted patches** are listed in M8.

## Pitfalls gb-cycle hit (lessons only)

Read on 2026-12-03 from gb-cycle's `docs/hardware/PPU.md` ("Known
pitfalls", "Residual uncertainty"), `PPU-REIMPLEMENTATION.md`, `DMA.md`,
`BOOT-ROM.md` and `MEMORY.md`. Each lesson below is kept only where Pan
Docs, SameBoy or docboy confirm the mechanism (`AGENTS.md`, oracles).

**The main lesson is how gb-cycle closed its PPU, not one bug.** It reports
its phase 4 "closed against the current external DMG report (167/167)", and
`PPU-REIMPLEMENTATION.md` lists the "seams" that keep it green. Many of them
are what `AGENTS.md` forbids:

- **Tables of observed results:** "Keep sprite-phased live-write hypotheses
  declarative through observed policy tables"; "DMG-family `poweron_*`
  publication tables as CPU-bus overlays for early `FF41` / `FF44` reads".
- **Per-value special cases:** a HALT wake deferral that "DMG-family applies
  … for `SCX&7` in `{1,2,5,6}`"; a "DMG `WX = 0 && (SCX & 7) == 3` terminal
  readback seam".
- **Behaviour gated on how the machine booted:** a "startup Mode `0` STAT
  IRQ phase explicit and boot-gated for `CustomBoot` and verified `RealBoot`
  handoff", and "curated `SkipBoot` boot-trademark seeding for `LCDC.3` /
  `LCDC.4`". Hardware does not know whether it booted.
- **A patch for one test's reference:** a `BGP` tail-backdating rule limited
  to "explicitly modeled early selected-retroactive seams; this keeps the
  retained Daid `ppu_scanline_bgp.gb` RealBoot framebuffer expectation
  aligned".
- **One edge split into many helpers:** line 153 `LY` readback, `LYC`
  comparison and the line 0 `STAT` mode are "separate helpers" with request
  edge at dot 8 and visible coincidence at dot 12. SameBoy encodes the same
  observations as one comparator value that is `-1` for a few dots (M1).

So the residual uncertainty gb-cycle names ("left-edge/startup seams, fine
window restart and live-write timing, and some LCD on/off plus `STAT`
boundary timing") is where gb-c should expect red tests that stay red until
the mechanism is understood (Q4), not where it should add seams.

Lessons that hold, each confirmed by Pan Docs, SameBoy or docboy:

- **Mode 3 is a pipeline, not a constant.** Its length must come from the
  fetcher and the FIFOs (startup fetch, `SCX` discard, window restart,
  object fetches), never from a per-object constant (Pan Docs, "Mode 3
  length"; both oracles; M5).
- **Mode 2 takes 80 dots** and selects objects in OAM order, Y only, 10 at
  most (Pan Docs, "Selection priority"; M4).
- **The window is a fetcher transition**, not a second layer composited
  later: `WY` latched once per frame, the window line counter advances only
  on lines where the window was drawn, and starting the window resets only
  the BG side, not the OBJ FIFO (Pan Docs, "Window"; M5).
- **STAT is one line with rising-edge requests**, and the DMG write quirk is
  part of it (Pan Docs; M2).
- **Register storage and what the pipeline sees are two things** when a
  write lands mid-dot (the DMG palette OR phase; M5, M8).
- **`LCDC.7` is a power switch:** off is one state, on restarts from one
  raster-start state, and the first blank frame is the panel's, not a
  delayed PPU (SameBoy `GB_lcd_off`, `frame_skip_state`; M9).
- **OAM DMA is not an instant copy** and does not stop the CPU: `FF46` only
  arms the transfer, the CPU keeps running with restricted buses, and the
  DMA goes through the same bus arbitration (GBCTR; SameBoy; M10).
- **Power-on memory is not documented zeros.** gb-cycle lists "zero-filling
  WRAM, HRAM, or cartridge RAM and presenting that as documented hardware
  behavior" as a pitfall; gb-c does it today to stay aligned with SameBoy's
  deterministic mode (M13, Q2).
- **Post-boot state must be coherent:** "treating `SkipBoot` as 'set a few
  famous CPU registers' while leaving timer, PPU, or APU hidden state
  incoherent" (Q5).

**Data reused** (allowed by `AGENTS.md`): the shootout source pin and
SHA-256 of daid's `ppu_scanline_bgp.gb` and its three DMG references
(`gb-emulator-shootout/sources.report.toml`, rev `7c6ee9ba`), checked
against `gbdev/GBEmulatorShootout` at `e7e6d807`, which holds the same
bytes. gb-cycle runs `dmg-acid2` with 180 frames and accepts any of daid's
three references.

## Findings that change the roadmap

Reading the gate tests' sources turned up four things the roadmap's ladder
does not reflect. Each is an open question below.

1. **daid `ppu_scanline_bgp` is not a functional raster test.** It changes
   `BGP` ten times per line from a `LYC` interrupt (`ppu_scanline_bgp.asm`),
   so it measures mid-line palette timing and the DMG OR glitch (M5, M8).
   GBEmulatorShootout accepts three DMG references because "which case
   occurs seems to be hardware and instance dependent". It is also not in
   the c-sp archive: it lives in the shootout's repository, a new source.
   (Q1)
2. **BullyGB is not only post-boot state.** It also checks OAM DMA bus
   conflicts (M10) and that WRAM is not all `$00`/`$FF` (M13). c-sp reports
   that its own DMG-C fails BullyGB's echo RAM test, so its reference image
   is not a hardware capture. (Q2)
3. **Mooneye tests left for phase 4 are missing.** Phase 1 and phase 3
   excluded the OAM DMA tests, the `*_timing` family, `di_timing-GS`,
   `halt_ime0_*`, `halt_ime1_timing2-GS`, `interrupts/ie_push` and
   `bits/mem_oam` "because they need the PPU or OAM DMA"; the ladder names
   only `mem_oam`. `oam_dma/sources-GS` needs an MBC5 cartridge (type
   `$1B`), so it cannot run before phase 7. (Q3)
4. **The references are not all from the model gb-c emulates.** gb-c is a
   DMG-B (`GB_MODEL_DMG_B`). Mealybug's DMG references are from its author's
   emulator ("which I believe to be correct"), labelled "DMG-blob", with
   separate `dmg_b` images for `m3_lcdc_bg_en_change` and
   `m3_lcdc_win_en_change_multiple_wx`; AGE's are DMG-C captures. (Q6)

## Decisions proposed for acceptance

### D1. The PPU is a block-advanced state machine, as SameBoy's

Maintainer's decision (2026-12-03, at the dossier review; SameBoy's structure;
`AGENTS.md`, timing model).

- `ppu_advance(gb, n)` consumes `n` dots and returns; the bus calls it with
  the T-cycles it owes, exactly as it advances the timer (phase 3, D4). The
  state is explicit (an enum plus counters), not a coroutine macro, since
  SameBoy's `GB_STATE` relies on GNU computed `goto`
  (`AGENTS.md`, rule 1).
- Mode 3 walks dot by dot inside the call; modes 0, 1 and 2 jump to their
  next event (the end of the mode, a `LY` change, a comparator gap). No
  component is called per T-cycle from outside.
- OAM DMA (M10) is its own small state machine advanced by the bus the same
  way, so the DMA budget (600 lines) stays separate from the PPU's.
- **Rejected:** docboy's per-dot dispatch table driven in lockstep
  (forbidden), and catch-up on demand (sync the PPU only when the CPU reads
  or writes it): faster, but an optimisation for phase 22.

### D2. Reference images and palettes, declared per suite

Maintainer's decision (2026-12-03, at the dossier review).

- The core outputs shade indices, never colours (`gb_pixel`, `gb.h`), so
  this palette only says how each reference PNG encodes shades 0 to 3. The
  comparison stays exact on shade indices, and the only margin is the one
  phase 1, D1 put in the PNG-to-shade mapping (nearest shade within 50 grey
  levels, which cannot turn one shade into another).
- **Each suite's list file declares its own palette** (`gb-romtest
  --palette` is already per test). Today every one is the same:
  `#FFFFFF`, `#AAAAAA`, `#555555`, `#000000` for shades 0 to 3 (each c-sp
  suite's `game-boy-test-roms-howto.md`; the shootout's references).
- `sprite_priority` uses c-sp's `sprite_priority-dmg.png` (the same palette),
  not Mooneye's original greyscale image.
- **Rejected:** one palette for every suite (it assumes a future suite,
  e.g. SameBoy captures with its green palette, uses the same greys).

### D3. When the picture is judged

Maintainer's decision (2026-12-03, at the dossier review).

- **`ld-b-b` stop:** the detector judges the **last complete frame**, the
  buffer as it was at the last `vblank` callback. The CPU usually executes
  `LD B,B` mid-frame (Mooneye's `halt_execution` after two `wait_vblank`),
  and on hardware the LCD still shows the last frame; Mealybug's README asks
  for the screenshot "when the `LD B,B` software breakpoint is encountered".
  `gb-romtest` keeps two buffers and swaps them at `vblank`.
- **`frame` stop** (BullyGB, `strikethrough`, daid; no `LD B,B`): the
  budget is the stop point and the last complete frame is judged.
- **Budgets:** the shootout's `runtime` in frames, rounded up
  (0.5 s → 30 frames, 1.5 s → 90 frames), as phase 1, D2 decided; Mooneye
  keeps its 180 frames.
- **Rejected:** judging the buffer as it is at `LD B,B` (half of it would
  be the next frame).

### D4. Out of scope, and why

Maintainer's decision (2026-12-03, at the dossier review).

- **ICD callbacks** (`icd_pixel`, `icd_hreset`, `icd_vreset`): no phase 4
  test can fail before them (test first); phase 16.
- **OAM corruption bug** and `$FE00–$FEFF` accesses during mode 2 with 16-bit
  `INC`/`DEC`: phase 5.
- **`oam_dma/sources-GS`:** needs MBC5 (phase 7).
- **CGB behaviour** of every mechanism above: phase 17.
- **GBEmulatorShootout score:** informative only, as decided in phase 1
  (D1, D3 refined); `gb-romtest` reports the shootout criterion next to the
  verdict, never as a gate.

### D5. daid `ppu_scanline_bgp` moves to rung 5, judged by SameBoy's image

Maintainer's decision (Q1, 2026-12-03).

- It measures mid-line `BGP` timing and the DMG OR phase (M5, M8), which
  only exist once mode 3 has its real length, so it joins rung 5 (variable
  mode 3) instead of rung 1. Rung 1 keeps `dmg-acid2` and `sprite_priority`.
- **Source:** a new one, `gbdev/GBEmulatorShootout`, fetched per file at a
  pinned commit with one SHA-256 per file (phase 1, D3 refined: no
  GitHub-generated tarballs). The ROM and its three DMG references are the
  ones gb-cycle's source data pins (`3a32e875…` for the ROM), checked
  against commit `e7e6d807`.
- **Reference:** the one of the three DMG images that SameBoy produces at
  the pinned commit (alignment with SameBoy), found when the test is wired
  and recorded in the list file with the reason. The other two are hardware
  variants ("hardware and instance dependent", shootout `testroms/daid.py`),
  recorded next to it and never accepted as a pass.
- **Rejected:** accepting any of the three (a test that passes with three
  different pictures cannot tell the OR phase from either neighbour); rung 1
  (it would need the whole FIFO before the functional raster).

### D6. Power-on RAM: SameBoy's DMG-B pattern from a fixed seed

Maintainer's decision (Q2, 2026-12-03).

- At power-on (`gb_reset()`), WRAM, HRAM and OAM are filled the way
  SameBoy's `reset_ram()` fills them for `GB_MODEL_DMG_B` (`gb.c:1454-1625`),
  with the same generator (`GB_random()`: a 64-bit linear congruential step,
  top byte out) and the same draw order, but from a **fixed seed held in
  `gb_core_t`**: deterministic, no global state (`AGENTS.md`, rule 5), and
  never all `$00`/`$FF` (BullyGB `initram.asm`).
- Wave RAM is drawn after OAM in SameBoy, so filling WRAM, HRAM and OAM
  first keeps the order identical until phase 8 adds the APU.
- `tools/sameboy-compare` turns SameBoy's randomness on and seeds it with
  the same value (`GB_random_set_enabled`, `GB_random_seed`) before its
  `GB_reset`, so both sides power on with the same bytes. The post-boot
  dumps are regenerated with it (they do not hold WRAM, so only wave RAM in
  the dump changes).
- BullyGB moves after the OAM DMA rung: it also checks DMA bus conflicts
  (M10).
- **Rejected:** keeping zeros and leaving BullyGB out (gb-cycle lists
  zero-filled RAM presented as hardware behaviour as a pitfall); a seed in
  `gb.h` chosen by the frontend (an API change no test needs).

### D7. The Mooneye tests left for phase 4 join the gate

Maintainer's decision (Q3, 2026-12-03). Phases 1 and 3 left them out only
because they need the PPU or OAM DMA (`tests/roms/mooneye.cmake`); every
one is verified on DMG in its source.

- **New OAM DMA rung (6),** 18 ROMs: `oam_dma/basic`, `oam_dma/reg_read`,
  `oam_dma_start`, `oam_dma_timing`, `oam_dma_restart`, and the family that
  times CPU accesses with OAM DMA: `add_sp_e_timing`, `call_timing`,
  `call_timing2`, `call_cc_timing`, `call_cc_timing2`, `jp_timing`,
  `jp_cc_timing`, `ld_hl_sp_e_timing`, `push_timing`, `ret_timing`,
  `ret_cc_timing`, `reti_timing`, `rst_timing`.
- **Rung 3 (STAT, LY, LYC),** 5 ROMs that wait on `LY` or a VBlank/STAT
  interrupt: `di_timing-GS`, `halt_ime0_ei`, `halt_ime0_nointr_timing`,
  `halt_ime1_timing2-GS`, `interrupts/ie_push`. They exercise the
  sub-M-cycle `IF` cases of M8.
- `strikethrough` becomes rung 7 and BullyGB rung 8.
- **Deferred:** `oam_dma/sources-GS` to phase 7 (MBC5 cartridge);
  `bits/unused_hwio-GS` and `boot_hwio-dmgABCmgb` to phase 8 (APU
  registers). `mooneye.cmake`'s comment names the phase for each.
- The roadmap's ladder is updated in the change that registers the lists.
- **Rejected:** only the five OAM DMA tests (the `*_timing` family is
  Mooneye's measure of when each CPU access lands, which no other gate test
  checks); the ladder as it was (OAM DMA judged by two screenshots only).

### D8. Register-write timing as a mechanism; SameBoy's admitted hacks are not copied

Maintainer's decision (Q4, 2026-12-03).

- **What is modelled:** the T-cycle inside the M-cycle at which each CPU
  write reaches the PPU, per register, as SameBoy's `dmg_conflict_map`
  encodes it (`READ_OLD`, `READ_NEW`, `WRITE_CPU`; M8). It is one mechanism:
  the bus advances the system by the offset, applies the write, and leaves
  the rest of the M-cycle pending, so phase 3's lazy model (D4) gains a
  per-register split point, not special cases.
- **Two intermediate values, each with a second source:**
  - DMG palettes: for one T-cycle the PPU sees the OR of the old and new
    value (SameBoy `GB_CONFLICT_PALETTE_DMG`; docboy `last_bgp`, citing
    Mealybug `m3_bgp_change`).
  - DMG `STAT`: the register behaves as `$FF` before the written value
    (SameBoy `GB_CONFLICT_STAT_DMG`; Pan Docs, "Spurious STAT interrupts").
    SameBoy holds it for one T-cycle, Pan Docs says one M-cycle: the length
    is settled by the gate tests (`stat_irq_blocking`, `stat_lyc_onoff`)
    and recorded.
- **Not copied** (SameBoy's own words): the `display_state` 7 `STAT` case
  ("a hack to simulate this effect"), the `LCDC.1` object-fetch cases after
  "Hacks ahead" (two of them later copied under rule 8 as hack H1, below).
  Nor docboy's `update_stat_irq_for_oam_mode` rule
  ("bizarre").
- **Adopted, amended** (maintainer's decision, 2026-12-04, review of rung
  5's fourth part): the DMG `LCDC` and palette writes landing 2 clocks
  before their M-cycle, which SameBoy calls "time travel" for an
  off-by-one in its own PPU (`sm83_cpu.c:190-243`). gb-c places every PPU
  edge at SameBoy's dots (rung 3), so SameBoy's offset is a shift of
  origin gb-c shares, and the early landing is its counterpart: a
  mechanism (where the write lands in the M-cycle), not a rule 8 hack.
  daid `ppu_scanline_bgp` confirms it against hardware: landing 1 clock
  early, or without the OR, 464 pixels differ. By default a test that needs one of them stays red
  until its mechanism is understood (`AGENTS.md`, anti-hack rule 1), and the
  red test is recorded in this dossier with the SameBoy line it would need.
  Recorded so far: on a DMG, clearing `LCDC.1` while an object is being
  fetched aborts the fetch and adds `display_cycles / 2` to the line
  (`memory.c:1551-1557`), and pixels then wait while an object at X = 0 is
  pending (`display.c:660-665`); not modelled (maintainer's decision,
  2026-12-03, rung 5's third part), needed by no gate test, only by the
  held-out Mealybug `m3_lcdc_obj_en_change`.
  **Amended** (maintainer's decision, 2026-12-04, after the held-out run):
  the abort is modelled (`ppu.c`, `object_fetch_abort`), and Mealybug
  `m3_lcdc_obj_en_change` and `_variant` move to the gate, rung 5. They
  also need two of SameBoy's "Hacks ahead" cases (`sm83_cpu.c:230-235`):
  clearing `LCDC.1` lands with `LCDC`'s earlier write during an object fetch
  or at pixel 0. No mechanism explains them, so they enter as a rule 8
  hack, approved by the maintainer (`docs/HACKS.md`, H1). The pixel hold
  with an object at X = 0 pending stays out: no test, synthetic or
  Mealybug, turns red without it.
- **Last resort** (maintainer's decision, 2026-12-03, `AGENTS.md` anti-hack
  rule 8): after in-depth research and comparison with SameBoy, docboy and
  other open-source emulators, the maintainer may approve a hack shaped like
  a mechanism (SameBoy's or docboy's own model of the case is allowed),
  marked `HACK:` in the code, listed in `docs/HACKS.md` and guarded by a
  test that fails without it. Never for a held-out test before closing.
- The `IF` cases deferred from phase 3 (M8) are modelled the same way: as
  the T-cycle at which `IF` is written, sampled or cleared.
- **Rejected:** copying SameBoy whole (against anti-hack rule 1); docboy's
  PPU-side pending writes (same results for the mechanisms above, but a
  second encoding to reconcile with phase 3's bus model and with
  `sameboy-compare`'s `CY`).

### D9. Post-boot PPU state without a boot ROM: registers and position, no VRAM

Maintainer's decision (Q5, 2026-12-03), extending phase 3's D6.

- The committed dumps gain the PPU registers (`LCDC`, `STAT`, `SCY`, `SCX`,
  `LY`, `LYC`, `BGP`, `OBP0`, `OBP1`, `WY`, `WX`, `DMA`) and the PPU's
  position in the frame at the `$0100` fetch (line and dot), read from
  SameBoy through `GB_INTERNAL` as `DIV_COUNTER` already is (phase 1, D5),
  for those fields only. The test that regenerates the dumps keeps a
  SameBoy commit change from moving them silently.
- gb-c's PPU reset sets its own post-boot values and position (each
  subsystem owns its reset; phase 3, D6), so `LY` and `STAT` stay coherent
  after `$0100`, not only at it (gb-cycle's pitfall of an incoherent
  `SkipBoot`).
- `OBP0`, `OBP1` and `DMA` are not set by the boot ROM; SameBoy powers them
  on at `$FF` on DMG ("not deterministic, but … the most common initial
  values", `gb.c:1781-1783`). gb-c follows SameBoy and records it as
  SameBoy's choice, not hardware truth.
- **VRAM is not compared** and the core does not draw the logo without a
  boot ROM. Tests that read the logo (BullyGB's "Initial VRAM Check") run
  with the official boot ROM and report `skipped` without it.
- **Rejected:** drawing the logo in C (re-implementing part of the boot ROM
  inside the core); registers without position (`LY` and `STAT` would match
  at `$0100` and could drift right after).
- **Amended at the boot ROM change (maintainer's decision, 2026-12-03):**
  the position is not read from SameBoy's internals. Its `current_line` and
  `cycles_for_line` are not "the dot of the line" (`cycles_for_line` is set
  at several points of `GB_display_run`, `display.c:1679-1708`, `1737-1739`,
  `1824`), so translating them would be a table. Instead,
  `test_boot_handoff` runs gb-c with the official boot ROM to `$0100` and
  checks that it reaches the state `gb_reset()` gives without one: every
  CPU register, `IME`, `IF`, `IE`, the timer, the serial port and every
  PPU field, line and dot included; and `sameboy_compare_dmg_boot_rom_*`
  checks that boot ROM path against SameBoy at every instruction. The
  dumps' `STAT`, `LY` and `DMA` join the fields `test_post_boot` compares.

### D10. Phase 4 held-out list

Maintainer's decision (Q6, 2026-12-03). Registered `PHASE 4`, label
`held-out`, without `gate`, disabled until closing (`-DGB_RUN_HELD_OUT=ON`),
as in phase 3. None is debugged before the closing run.

- **Mealybug Tearoom, `ppu/*` with a DMG reference, 24 ROMs** (the same
  list GBEmulatorShootout runs): `m2_win_en_toggle`, `m3_bgp_change`,
  `m3_bgp_change_sprites`, `m3_lcdc_bg_en_change`, `m3_lcdc_bg_map_change`,
  `m3_lcdc_obj_en_change`, `m3_lcdc_obj_en_change_variant`,
  `m3_lcdc_obj_size_change`, `m3_lcdc_obj_size_change_scx`,
  `m3_lcdc_tile_sel_change`, `m3_lcdc_tile_sel_win_change`,
  `m3_lcdc_win_en_change_multiple`, `m3_lcdc_win_en_change_multiple_wx`,
  `m3_lcdc_win_map_change`, `m3_obp0_change`, `m3_scx_high_5_bits`,
  `m3_scx_low_3_bits`, `m3_scy_change`, `m3_window_timing`,
  `m3_window_timing_wx_0`, `m3_wx_4_change`, `m3_wx_4_change_sprites`,
  `m3_wx_5_change`, `m3_wx_6_change`. `m3_lcdc_obj_en_change` and
  `_variant` later moved to the gate (D8, amended 2026-12-04), leaving 22.
  Reference `*_dmg_b.png` where it
  exists (`m3_lcdc_bg_en_change`, `m3_lcdc_win_en_change_multiple_wx`, since
  gb-c is a DMG-B), `*_dmg_blob.png` otherwise; `ld-b-b`, 30 frames.
- **AGE `m3-*`, 3 ROMs:** `m3-bg-bgp`, `m3-bg-lcdc`, `m3-bg-scx`, with their
  `*-dmgC.png` references; `ld-b-b`.
- **The candidates phase 1 left open, 13 ROMs** (`docs/research/phase-1.md`,
  open questions): AGE for DMG, judged by registers (`ei-halt-dmgC-cgbBCE`,
  `halt-m0-interrupt-dmgC-cgbBCE`, `halt-prefetch-dmgC-cgbBCE`,
  `ly-dmgC-cgbBC`, `oam-read-dmgC-cgbBC`, `oam-write-dmgC`,
  `stat-int-dmgC-cgbBCE`, `stat-mode-dmgC-cgbBC`,
  `stat-mode-sprites-dmgC-cgbBCE`, `stat-mode-window-dmgC`,
  `vram-read-dmgC`); SameSuite `interrupt/ei_delay_halt`; wilbertpol
  `acceptance/timer/timer_if`. `age-test-roms`, `same-suite` and
  `mooneye-test-suite-wilbertpol` join the c-sp archive's `PATHS`.
- **Reference revisions.** AGE's references and test names are DMG-C;
  Mealybug's "DMG-blob" ones come from its author's emulator. A failure
  there is first checked against SameBoy (`GB_MODEL_DMG_B`) before it is
  read as a gb-c fault, and the analysis is recorded. The closing review
  made this the general rule in `AGENTS.md` ("What gb-c is").
- **Demos against SameBoy, frame by frame.** `tools/sameboy-compare` gains
  a framebuffer mode (both sides' frames compared at each VBlank, first
  differing frame reported) as the **last task of the phase**, run only at
  closing on the maintainer's local demos (Demotronic, Prehistorik Man,
  GBVideoPlayer, Pinball Fantasies…), each verified by SHA-256 and
  `skipped` when absent (`AGENTS.md`, rule 10).
- Analysis order at closing, as the roadmap says: FIFO core, palettes,
  `LCDC` toggles, window.
- **Rejected:** the roadmap list alone (the AGE edges are where gb-cycle
  had to patch, and they would go unmeasured); the candidates as gate
  tests (they would be debugged, and the held-out would lose its
  independent measures); demos deferred to phase 9 (`AGENTS.md` makes them
  first-class tests, and the PPU is this phase's).

### D11. Order of the work

Maintainer's decision (Q7, 2026-12-03): ten changes, each removing its
tests from `tests/roms/pending.cmake` (test first, as phase 3's D8):

1. Lists and bench: every list of D5, D7 and D10 registered (gate tests
   pending, held-out disabled), the shootout source (D5), `gb-romtest`'s
   last-complete-frame snapshot (D3), the roadmap ladder updated (D7).
2. Functional raster with a fixed-length mode 3 (rung 1), and power-on RAM
   (D6).
3. VRAM/OAM access windows (rung 2).
4. STAT, `LY`, `LYC`, VBlank, register-write timing and the sub-M-cycle
   `IF` cases (rung 3, D8).
5. LCD off/on (rung 4).
6. Boot ROM on gb-c: `$FF50`, post-boot PPU dump (D9), `sameboy-compare`
   from `$0000` and on the whole of `cpu_instrs` (gate criteria 2 and 3).
   It needs only `LY` and VBlank, and the comparison then guards rungs 5–8
   at every instruction.
7. FIFO: variable-length mode 3 (rung 5, D5).
   Then the CPU/IF change (maintainer's decision, 2026-12-03): interrupt
   dispatch samples and clears `IF` inside its last M-cycle (decision log,
   2026-12-04).
8. OAM DMA (rungs 6 and 7).
9. BullyGB (rung 8).
10. Framebuffer mode of `sameboy-compare` (D10), dossier review, then the
    held-out run. The framebuffer mode landed early, with the window
    (seventh change, second part); the ninth change reduced to confirming
    BullyGB, which the eighth change had already made pass (closing
    review).

**Rejected:** the boot ROM after BullyGB (rungs 5–8 would be built without
the per-instruction comparison); OAM DMA before the FIFO (rung 6 timing
tests measure accesses against a PPU whose mode 3 length must already be
real).

## ROM test lists (phase 1, D3: written by this phase)

Every list goes in `tests/roms/` as `PHASE 4`, label `gate` or `held-out`,
and every gate test starts in `pending.cmake` until the change that lands
its mechanism (phase 2, D10). The ladder below is the roadmap's, with the
open questions marked.

| Rung | Test | Source | Detector | Stop, budget |
|---|---|---|---|---|
| 1 | `dmg-acid2` | c-sp | framebuffer, `dmg-acid2-dmg.png` | `ld-b-b`, 90 |
| 1 | Mooneye `manual-only/sprite_priority` | c-sp | framebuffer, `sprite_priority-dmg.png` | `ld-b-b`, 180 |
| 1 | Blargg `halt_bug` (maintainer's addition) | c-sp | framebuffer, `halt_bug-dmg-cgb.png` | `frame`, 120 |
| 2 | Mooneye `acceptance/bits/mem_oam` | c-sp | mooneye-registers | `ld-b-b`, 180 |
| 3 | Mooneye `intr_1_2_timing-GS`, `intr_2_0_timing`, `intr_2_mode3_timing`, `intr_2_oam_ok_timing`, `vblank_stat_intr-GS`, `stat_irq_blocking`, `stat_lyc_onoff`; and (D7) `di_timing-GS`, `halt_ime0_ei`, `halt_ime0_nointr_timing`, `halt_ime1_timing2-GS`, `interrupts/ie_push` | c-sp | mooneye-registers | `ld-b-b`, 180 |
| 4 | Mooneye `lcdon_timing-GS`, `lcdon_write_timing-GS` | c-sp | mooneye-registers | `ld-b-b`, 180 |
| 5 | Mooneye `hblank_ly_scx_timing-GS`, `intr_2_mode0_timing`, `intr_2_mode0_timing_sprites` | c-sp | mooneye-registers | `ld-b-b`, 180 (`intr_2_mode0_timing_sprites`: 300) |
| 5 | daid `ppu_scanline_bgp` (D5) | GBEmulatorShootout | framebuffer, `ppu_scanline_bgp_1.dmg.png` (SameBoy's of the three DMG images) | `frame`, 30 |
| 6 | Mooneye OAM DMA and `*_timing`, 18 ROMs (D7) | c-sp | mooneye-registers | `ld-b-b`, 180 |
| 7 | Ashiepaws `strikethrough` | c-sp | framebuffer, `strikethrough-dmg.png` | `frame`, 30 |
| 8 | Ashiepaws `bully` (D6) | c-sp | framebuffer, `bully.png` | `frame`, 334 + 30 from power-on, boot ROM (D9) |

Held-out: D10 (22 Mealybug, after two moved to rung 5 (D8, amended), 3 AGE `m3-*`, 13 candidates from phase 1, and
local demos compared frame by frame against SameBoy).

## Open questions (one at a time)

1. ~~**Q1 — daid `ppu_scanline_bgp`.**~~ Decided (D5).
   **Q1 as asked:** It measures mid-line `BGP` timing, not
   a functional raster, and needs a new source. Recommended: move it to rung
   5 (variable mode 3), fetch it per file from `gbdev/GBEmulatorShootout` at
   a pinned commit with its SHA-256, and accept as its reference the one of
   the three that SameBoy produces at the pinned commit (alignment with
   SameBoy), recording the other two as hardware variants.
2. ~~**Q2 — BullyGB.**~~ Decided (D6).
   **Q2 as asked:** It needs OAM DMA bus conflicts and non-uniform power-on
   WRAM. Recommended: move it after the OAM DMA rung, and fill WRAM at reset
   with SameBoy's DMG-B pattern driven by a fixed-seed generator inside the
   core (deterministic, no global state), with `sameboy-compare` seeding
   SameBoy the same way.
3. ~~**Q3 — Mooneye tests left for phase 4.**~~ Decided (D7).
   **Q3 as asked:** Recommended: add to the gate
   the OAM DMA tests (`oam_dma/basic`, `reg_read`, `oam_dma_start`,
   `oam_dma_timing`, `oam_dma_restart`), the `*_timing` family, `di_timing-GS`,
   `halt_ime0_ei`, `halt_ime0_nointr_timing`, `halt_ime1_timing2-GS` and
   `interrupts/ie_push`, as a new OAM DMA rung; leave `sources-GS` to phase 7
   and `boot_hwio-dmgABCmgb`, `unused_hwio-GS` to phase 8 (they read APU
   registers).
4. ~~**Q4 — SameBoy's admitted hacks (M8).**~~ Decided (D8).
   **Q4 as asked:** Recommended: implement the
   register-write timing as a mechanism (the T-cycle at which each write
   reaches the PPU, plus the DMG OR phase for palettes and `STAT`'s `$FF`
   phase, which Pan Docs and docboy also describe), and do not copy the
   cases SameBoy itself calls hacks; a test that needs them stays red until
   its mechanism is understood (`AGENTS.md`, anti-hack rule 1).
5. ~~**Q5 — Post-boot state without a boot ROM.**~~ Decided (D9).
   **Q5 as asked:** Recommended: extend the
   phase 3 dump comparison (D6) to the PPU registers and the PPU's position
   in the frame at `$0100`, but not to VRAM; tests that read the logo in
   VRAM (BullyGB) run with the boot ROM and report `skipped` without it.
6. ~~**Q6 — Held-out list.**~~ Decided (D10).
   **Q6 as asked:** Recommended: Mealybug's 24 DMG ROMs with their
   `dmg_blob` references (the `dmg_b` ones where they exist, since gb-c is a
   DMG-B); AGE `m3-*` (DMG-C references, analysed by mechanism if they
   differ); plus the candidates phase 1 left open (SameSuite
   `ei_delay_halt`, AGE `halt/*`, `ly`, `stat-*`, `oam-*`, `vram-read` for
   DMG, wilbertpol `timer_if`). Demos against SameBoy frame by frame need a
   framebuffer mode in `sameboy-compare`; recommended as the last task of the
   phase, run only at closing.
7. ~~**Q7 — Order of the work.**~~ Decided (D11).
8. ~~**Q8 — OAM DMA in HALT and at a wake (M10).**~~ Deferred at the
   closing review (maintainer's decision, 2026-12-04; see "Closing review").
   **Q8 as asked:** Open, for the dossier
   review (D11's tenth change). The DMA freezes while the CPU is halted and
   takes one M-cycle as a request wakes the CPU or starts any dispatch, as
   SameBoy does (`sm83_cpu.c:1640-1661`, "TODO: verify the timing!";
   maintainer's decision). No hardware test needs either: removing them
   turns red only the synthetic ROMs against SameBoy and `test_dma`, no
   Mooneye ROM and not BullyGB (independent review of PR #57). A dispatch
   with the CPU running leaves the DMA one M-cycle ahead for the rest of
   the transfer. Rung 7 sharpens it: the PPU sees the frozen transfer too
   (with the CPU halted the scan reads OAM but selects nothing, and a VRAM
   read crosses the DMA's current address), and the wake's sync runs the
   halted M-cycle to its end with the CPU still halted, as SameBoy does
   (`sm83_cpu.c:1625-1634`). For a wake with no dispatch, `dma-ppu-halt`
   and `dma-ppu-halt-vram` turn red otherwise; for a dispatch from HALT
   (`dma-ppu-halt-ime`, independent review of PR #58) no test does, since
   the wake leaves 2 clocks of the scan to sync and none of the swept cases
   shows them; gb-c keeps SameBoy's order on both paths. Evidence either way (held-out results, docboy, a hardware
   test) settles it.

## Line budget

`AGENTS.md`: PPU 4,000 lines, DMA (OAM + HDMA) 600. HDMA is CGB (phase 17),
so phase 4's OAM DMA should use a small part of its 600. For scale: SameBoy's
`display.c` is 2,498 lines and docboy's PPU 3,914, both with CGB.

At the closing review (`main` at `1176ea8`, physical lines, tests
excluded): CPU 1,116 of 2,000 (`cpu.c` 931, `cpu.h` 185); PPU 1,441 of
4,000 (`ppu.c`); timer and interrupts 169 of 500 (`timer.c`); DMA 148 of
600 (`dma.c`); bus and memory map 686 of 1,000 (`bus.c` 526, `cart.c`
160). Shared files outside every row: `core.h` 318, `gb.c` 309, `serial.c`
98, `power_on.h` 23. The bus grew most in this phase (289 lines after rung
3, 526 now), with the lazy PPU sync, the write landings and the DMA
conflicts.

## Closing review

Done on 2026-12-04 (`AGENTS.md`, phase cycle, step 3), on `main` at
`1176ea8`, with the decisions below taken by the maintainer one at a time.

**Mechanisms.** M1–M13 are implemented as mechanisms and D1–D11 are met.
`docs/HACKS.md` lists no hack and no `HACK:` comment exists in `src/` or
`include/`. `tests/roms/pending.cmake` is empty. Preset `dev`: 783 tests
pass, the 40 held-out are disabled; among them `ashiepaws-bully` (rung 8,
D11's ninth change, which only had to confirm it),
`sameboy_compare_dmg_boot_rom_checksum_zero` and `_nonzero` (gate criterion
2) and `sameboy_compare_cpu_instrs` (gate criterion 3).

**Out of scope, with their phase:** the ICD callbacks (phase 16, D4); the
OAM corruption bug (phase 5, D4); `oam_dma/sources-GS` (phase 7, D7);
`bits/unused_hwio-GS` and `boot_hwio-dmgABCmgb` (phase 8, D7); the batching
conditions of `STOP`, HDMA and the ICD pixel callback (phases 6, 17 and
16, where the ICD is tested with a fake host, D4; seventh change, first part); CGB behaviour (phase 17, D4).

**Not modelled, by decision:** the object fetch aborted by clearing
`LCDC.1` (D8; only the held-out Mealybug `m3_lcdc_obj_en_change` needs it;
modelled after this review, see the decision log, 2026-12-04, and hack
H1); SameBoy's and docboy's admitted hacks (D8); SameBoy's 300-dot batch of a
line with the window or an object, which gb-c runs dot by dot (seventh
change, second and third parts).

**Known differences from SameBoy or from hardware**, each recorded where it
was decided:

- OAM DMA source `$A0` with no cartridge RAM: SameBoy reads the external
  data bus's last value for a few clocks (open bus, `memory.c:430-433`,
  `806-818`); gb-c does not model open bus (phase 3, D5). Maintainer's
  decision: an open question of phase 7 (mappers and cartridge RAM),
  written in the roadmap there.
- Illegal opcodes: gb-c locks the CPU where SameBoy clears `IE` and halts
  (phase 2, D8), and counts the illegal opcode's own fetch as an M-cycle
  the DMA advances in, which SameBoy freezes (eighth change, first part).
  The only effect is one more DMA step after the CPU hangs; no test sees
  it. Accepted.
- SameBoy writes `oam[$A0]`, past OAM, on a halted VRAM-sourced DMA step;
  gb-c skips it, since nothing reads it (eighth change, second part).
- Values that are SameBoy's choice, not hardware truth: the PCL push onto
  `IF` landing as its M-cycle starts (the CPU/IF change; SameBoy marks it
  unverified), `OBP0`, `OBP1` and `DMA` powering on at `$FF` (D9), the
  system counter at 8 on power-on (sixth change).
- The WY check as a line starts is kept for parity with SameBoy with no
  DMG effect found (seventh change, second part).

**Q8, deferred** (maintainer's decision, 2026-12-04): gb-c keeps SameBoy's
model, the DMA frozen in M-cycles the CPU spends halted and one M-cycle
given back as a request wakes the CPU or starts a dispatch
(`sm83_cpu.c:1625-1661`). The oracles disagree: docboy `63fba7b` advances
the DMA on every T-cycle unless the CPU is stopped (`core/core.cpp`,
`Core::tick_t0()` to `tick_t3()`), so in docboy HALT does not freeze it.
No test settles it: no Mooneye ROM, no gate ROM and none of docboy's 68 DMG
DMA ROMs combine a transfer with `HALT`. Following `AGENTS.md` ("When two
oracles disagree…") the disagreement is recorded here and the question
reopens when a hardware test appears (a candidate: a ROM that halts during
a transfer and reads OAM after the wake, run on hardware), and is looked at
again in phase 6, which brings docboy's suite (DMA with `STOP` included). The unit and
synthetic tests that guard SameBoy's model stay (`test_dma`,
`dma-ppu-halt`, `dma-ppu-halt-vram`, `dma-ppu-halt-ime`).

**A second oracle for a rung 7 decision.** docboy agrees with SameBoy, not
Pan Docs, that `STAT` reads mode 0 during the OAM scan while a transfer is
active (`ppu/ppu.cpp:715-727`), and its suite checks it on DMG with six
ROMs (`tests/roms/dmg/docboy/dma/dma_during_oam_scan_*`, result byte at
`$FFF0`, `tests/config/dmg.json`). They are not registered here: docboy's
suite and its result byte are added when a phase adds it (phase 6 fetches
its joypad and `STOP` ROMs; phase 1's open question on the result byte).

**DMG-B.** gb-c's DMG is a DMG-B, as SameBoy's `GB_MODEL_DMG_B`; the rule
for test revisions was implicit in D6 and D10 and the list files, and is
now written in `AGENTS.md` ("What gb-c is", maintainer's decision): a test
whose suffix excludes DMG-B is not registered; one checked only on another
revision (AGE `dmgC`, Mealybug `dmg_blob`) may be, with its failures
compared with SameBoy first; a DMG-B reference is used where a suite has
one. No registered test is excluded by it: Mooneye's `-dmgABC`,
`-dmgABCmgb` and `-GS` include DMG-B.

**Text corrected:** the status line, M7 (`$FEA0-$FEFF`), M13 (power-on
RAM, in the past), D10 (the rule in `AGENTS.md`), D11 (the tenth change's
framebuffer mode landed early, the ninth reduced to a check), Q8 and the
line budget.

## Held-out run

Run once on 2026-12-04 (`AGENTS.md`, phase cycle, step 4; gate criterion
5), on `main` at `ee049f9`, preset `asan-ubsan` with `-DGB_RUN_HELD_OUT=ON`.
**Done:** every follow-up below is settled and the maintainer closed the
phase on 2026-12-04.

**Bench correction (maintainer's decision).** The picture tests (Mealybug,
AGE `m3-*`) were registered without a boot ROM. Their hardware references
were taken after a real boot, and the boot ROM leaves the logo tiles at
`$8010`, which the post-boot path does not draw (VRAM zero, D9): run that
way, 24/40 pass, and `m3_bgp_change_sprites`, `m3_obp0_change` and
`m3_scx_low_3_bits` fail on the logo alone (160-185 VRAM bytes differ at
their final `LD B,B`, from `$8010`). They now run from the official DMG
boot ROM, as `bully` does, with its 334 frames added to their budgets.

**Result: 27/40 pass.** SameSuite `ei_delay_halt` 1/1, wilbertpol
`timer_if` 1/1, AGE by registers 10/11, AGE `m3-*` 2/3, Mealybug 13/24.
Each failure was checked against SameBoy `ea667ad7` (`GB_MODEL_DMG_B`,
official boot ROM; `sameboy-compare frames`, and SameBoy's own picture
against the reference), against GBEmulatorShootout's published table
(docboy and SameBoy columns), and against docboy `63fba7b` run locally:

| Test | gb-c vs SameBoy | SameBoy vs reference | docboy | Follow-up |
|---|---|---|---|---|
| Mealybug `m3_lcdc_bg_en_change` (`_dmg_b`) | identical | 4 px differ | passes `_dmg_blob` | docboy study |
| Mealybug `m3_lcdc_bg_map_change` | identical | 192 px | pass | docboy study |
| Mealybug `m3_lcdc_obj_size_change` | identical | 15 px | pass | docboy study |
| Mealybug `m3_lcdc_obj_size_change_scx` | identical | 30 px | pass | docboy study |
| Mealybug `m3_lcdc_tile_sel_change` | identical | 192 px | pass | docboy study |
| Mealybug `m3_lcdc_tile_sel_win_change` | identical | 178 px | pass | docboy study |
| Mealybug `m3_lcdc_win_en_change_multiple_wx` (`_dmg_b`) | identical | 40 px | passes `_dmg_blob` | docboy study |
| Mealybug `m3_lcdc_win_map_change` | identical | 122 px | pass | docboy study |
| Mealybug `m3_scy_change` | identical | 627 px | pass | docboy study |
| Mealybug `m3_lcdc_obj_en_change` | differs (2 px off) | passes | pass | model D8's aborted fetch |
| Mealybug `m3_lcdc_obj_en_change_variant` | differs (98 px off) | passes | pass | model D8's aborted fetch |
| AGE `m3-bg-bgp` (`-dmgC`) | identical | 2 px | fails, same 2 px | docboy study |
| AGE `oam-write-dmgC` | CPU diverges at entry 2,274,483 (`LD A,[HL+]`, `HL = $FE00`: gb-c `$00`, SameBoy `$81`) | fails, same final registers | not in its suite | docboy study |

The `_dmg_b` references of `m3_lcdc_bg_en_change` and
`m3_lcdc_win_en_change_multiple_wx` differ from their `_dmg_blob` ones by
228 and 3 pixels; docboy matches the `_dmg_blob` pictures.

**Maintainer's decisions.** The object fetch aborted by clearing `LCDC.1`
(D8, "not modelled") is now modelled as SameBoy does it, in its own change,
and the two `m3_lcdc_obj_en_change` tests become gate tests when it lands.
The nine Mealybug tests SameBoy fails and docboy passes, and the two AGE
failures, go to a research study of docboy's model before the phase
closes. No code changed for the held-out run.

**Follow-ups (2026-12-04).**

- The aborted object fetch landed (PR #60, `docs/HACKS.md`, H1): the two
  `m3_lcdc_obj_en_change` tests pass and moved to the gate (rung 5), so
  the held-out list holds 38 tests and **27 of 38** pass (preset
  `asan-ubsan`, `main` at `efd3bc9` and later).
- The docboy study (`docs/research/dmg-revisions.md`): the Mealybug
  "blob" references are a different SoC revision, most likely a DMG-C.
  Seven tests (`m3_lcdc_bg_map_change`, `m3_lcdc_obj_size_change`,
  `m3_lcdc_obj_size_change_scx`, `m3_lcdc_tile_sel_change`,
  `m3_lcdc_tile_sel_win_change`, `m3_lcdc_win_map_change`,
  `m3_scy_change`) fail because the fetcher's `LCDC` bits and `SCY` land
  one clock earlier there; gb-c keeps the DMG-B landing SameBoy models
  (maintainer's decision) and they stay red as a revision difference.
  `m3_lcdc_win_en_change_multiple_wx` stays 40 pixels from its DMG-B
  image, as SameBoy does, not analysed further.
- AGE `oam-write-dmgC` (analysed at the maintainer's request): gb-c's and
  SameBoy's OAM match byte for byte until instruction 2,265,967, a
  `LD [HL+],A` with HL = `$FE08` in mode 2 (LY 1); both store `$81` at
  `$FE08`, and SameBoy also copies row 1 over row 0 through its OAM
  corruption code (`oam_bug_secondary_read_corruption`, `Core/memory.c:111-123`).
  It is the OAM corruption bug, phase 5 (maintainer's decision; recorded in
  `docs/research/phase-5.md`). SameBoy still fails the test with the
  same final registers as gb-c.
- The first visible pixel of a line, analysed in a research thread
  (maintainer's decision): Mealybug `m3_lcdc_bg_en_change` (DMG-B, 4
  pixels, column 0, rows 19-22) and AGE `m3-bg-bgp` (DMG-C, 2 pixels,
  column 0, rows 9 and 21). Not a revision difference: both revisions show
  it. Only column 0 differs, when `BGP` or `LCDC.0` changes between pixel
  0's dot and the next. A candidate rule (pixel 0 dark only if dark on
  both dots) fits every case and the gate, and also covers the pixel 0 part
  of H1, but rests on four boundary cases and no documented source, so gb-c
  keeps SameBoy's model and both tests stay red (maintainer's decision,
  2026-12-04; `docs/research/dmg-revisions.md`, 4).

**Final result: 27 of 38 pass.** The eleven that fail are shared with
SameBoy DMG-B: seven are the DMG-B/DMG-C revision difference,
`m3_lcdc_win_en_change_multiple_wx` is 40 pixels off as in SameBoy (not
analysed further), two are the first visible pixel, and AGE
`oam-write-dmgC` is phase 5's OAM corruption bug. Now that the phase is
closed its held-out tests run as gate tests, and these eleven are
registered `EXPECT fail` with their reason in the test lists
(maintainer's decision): green while their verdict is `fail`, red the day
they stop failing (pass, timeout or hang). A failure that changes but still
fails stays green; pinning the ten picture tests against SameBoy with
`sameboy-compare frames` (gb-c matches it pixel for pixel on them) is a
possible later task (independent review of PR #66).

Phase 5's read trigger (2026-12-05) made AGE `oam-read-dmgC-cgbBC` fail
too, as it fails on SameBoy DMG-B, with which gb-c agrees at every
instruction: it joined the `EXPECT fail` list (`docs/research/phase-5.md`,
D5, "Fourth step").

**Local ROMs against SameBoy, frame by frame.** The maintainer's local
folder holds no DMG demo (its demos are CGB-only), so the run used
Prehistorik Man and 17 DMG ROMs without a mapper or with MBC1 (SHA-256
recorded outside the repository), 3,600 frames each from the boot ROM
(`sameboy-compare frames`): 16 show no difference. The two others point
outside phase 4:

- Alleyway, frame 3245: its CPU first diverges on a `JOYP` read (gb-c
  reads `$FF` with no joypad, SameBoy `$EF`; phase 6). With `JOYP`
  returning `$C0` | selection | `$0F` in a throwaway patch, never committed,
  the CPU matches SameBoy for 80,000,000 instructions, and the picture
  difference is the DMG OAM corruption bug (phase 5): `INC BC` with BC =
  `$FEDF` in mode 2 (LY 29) corrupts OAM row 8 in SameBoy, by Pan Docs'
  write formula, and gb-c keeps object 17 where the game put it.
- Donkey Kong, frame 433: its CPU diverges on `JOYP` (phase 6), then, with
  the same patch, on an `NR51` read (`$FF25`, phase 8) at frame 355. Whether
  a PPU difference lies behind it cannot be told before those phases.

## Decision log

| Date | Change |
|---|---|
| 2026-12-03 | First draft: M1–M13, D1–D4 proposed, Q1–Q7 open. Four findings against the roadmap's ladder recorded (daid `ppu_scanline_bgp`, BullyGB, missing Mooneye tests, reference revisions). gb-cycle lessons pending. |
| 2026-12-03 | gb-cycle lessons read: its PPU stays green through observed policy tables, per-`SCX` special cases and boot-gated phases, which `AGENTS.md` forbids; the confirmed lessons and the daid source data (pin, SHA-256) are recorded. |
| 2026-12-03 | D5 (Q1, maintainer's decision): daid `ppu_scanline_bgp` moves to rung 5, fetched per file from `gbdev/GBEmulatorShootout` with SHA-256, and judged by the DMG image SameBoy produces. |
| 2026-12-03 | D6 (Q2, maintainer's decision): WRAM, HRAM and OAM power on with SameBoy's DMG-B pattern from a fixed seed in `gb_core_t`; `sameboy-compare` seeds SameBoy the same way; BullyGB moves after the OAM DMA rung (strikethrough becomes rung 6, BullyGB rung 7). |
| 2026-12-03 | D7 (Q3, maintainer's decision): 18 Mooneye OAM DMA and `*_timing` ROMs form a new rung 6, 5 `LY`/interrupt ROMs join rung 3; `sources-GS` goes to phase 7, the two `hwio` tests to phase 8; strikethrough becomes rung 7 and BullyGB rung 8. |
| 2026-12-03 | D8 (Q4, maintainer's decision): per-register write timing and the DMG palette OR and `STAT` `$FF` phases are modelled as mechanisms; the cases SameBoy or docboy call hacks are not copied, and a test that needs one stays red and is recorded. |
| 2026-12-03 | D9 (Q5, maintainer's decision): without a boot ROM, the post-boot dump comparison adds the PPU registers and the PPU's line and dot at `$0100`; VRAM is not compared and the logo is not drawn; BullyGB needs the boot ROM. |
| 2026-12-03 | D10 (Q6, maintainer's decision): held-out = 24 Mealybug DMG ROMs (`dmg_b` references where they exist), 3 AGE `m3-*`, the 13 candidates phase 1 left open (11 AGE DMG, SameSuite `ei_delay_halt`, wilbertpol `timer_if`), and local demos against SameBoy through a framebuffer mode of `sameboy-compare` built as the last task. |
| 2026-12-03 | D11 (Q7, maintainer's decision): ten changes, following the ladder, with the boot ROM and the full `sameboy-compare` right after rung 4. |
| 2026-12-03 | `AGENTS.md` gains anti-hack rule 8, a last-resort exception (maintainer's decision): a hack approved by the maintainer after in-depth research, shaped like a mechanism, marked `HACK:`, listed in the new `docs/HACKS.md` and guarded by a test; never motivated by a held-out test before closing. D8 adjusted: SameBoy's admitted hacks are not copied by default, only under rule 8. |
| 2026-12-03 | D1 accepted at the review. D2 accepted with one change (maintainer's decision): the reference palette is declared per suite, not once for all. |
| 2026-12-03 | D3 accepted at the review: the last complete frame is judged, through a second buffer swapped at VBlank. |
| 2026-12-03 | D4 accepted at the review. Dossier reviewed: D1–D11 decided, no question open; development can start with D11's first change. |
| 2026-12-03 | D11, first change: every list of D5, D7 and D10 registered in `tests/roms/` (41 gate tests pending, each labelled with its rung; 40 held-out disabled), one palette per suite file (D2), the last complete frame judged (D3), the roadmap ladder updated (D7). Three details settled while wiring: daid's reference is `ppu_scanline_bgp_1.dmg.png`, which SameBoy `ea667ad7` (DMG-B, official boot ROM) matches pixel for pixel, against 464 differing pixels for `_0` and `_2` (D5); `bully`'s budget counts from power-on, so it adds the boot ROM's 23,440,328 clocks to `$0100` measured in SameBoy, 334 + 30 frames (D3, D9); wilbertpol's `timer_if` ends on `$ED`, Mooneye's 2016 exit, so `gb-romtest` gained the stop condition `ed` (D10). New bench pieces: `gb_rom_source(... FILES ...)` for the shootout (D5) and `gb_rom_test(... BOOT_ROM ...)` for `bully` (D9). |
| 2026-12-03 | D11, second change: power-on RAM (D6) and the functional raster (rung 1). D6's seed is 0 (`src/core/power_on.h`; any fixed value would do), and `sameboy_power_on_ram` compares every byte of WRAM, HRAM and OAM with SameBoy's. Rung 1's mode 3 has a fixed length of 172 dots and the line is drawn whole when it ends (maintainer's choice): the mode 2 scan, the tile addressing and the pixel mixing are the hardware's, and only the line loop is replaced by the fetcher and FIFOs at rung 5. `dmg-acid2` and `sprite_priority` pass; so do five tests of later rungs, which leave `pending.cmake`: `bits/mem_oam` (it reads OAM with the LCD off), `stat_irq_blocking` (the STAT line's rising edge, M2), `halt_ime0_ei`, `halt_ime0_nointr_timing` and `interrupts/ie_push` (VBlank and STAT requests only). The PPU's position at `$0100` stays D9's: until the boot ROM change it starts at the first dot of a frame. PPU: 425 lines of 4,000. |
| 2026-12-03 | Debug layers (maintainer's decision, outside this dossier's review): the BG, window and object switches are recorded in `docs/research/debug-layers.md`; rung 5 leaves room in the BG FIFO entry for the debug-only window bit. |
| 2026-12-03 | D11, third change: VRAM/OAM access windows (rung 2, M7). The PPU reports four locks (OAM read and write, VRAM read and write) from its mode and dot, at SameBoy's DMG edges rather than STAT's (`display.c:1767-1834`, `2091-2107`): OAM reads lock one dot before mode 2 on lines that scan OAM; mode 2 locks OAM writes until the scan has read entry 37 (dot 76), when they unlock and VRAM reads lock; mode 3 locks everything; both unlock as STAT reads mode 0. A DMG OAM read is blocked by either OAM lock (`memory.c:548-560`). `$FEA0-$FEFF` reads `$00` when free and `$FF` when locked, and ignores writes (Pan Docs; `GB_read_oam`, DMG-B), closing what phase 3 deferred. `gb_peek()` keeps the CPU's view, as SameBoy's `GB_safe_read_memory()` does, so the power-on OAM checks read OAM in mode 0. The edges are placed relative to gb-c's mode edges; their alignment with the CPU is rung 3's (`intr_2_oam_ok_timing`) and the first line after turning the LCD on, which locks differently, rung 4's. `bits/mem_oam` already passed (LCD off) and stays green. PPU: 460 lines of 4,000. |
| 2026-12-03 | D11, fourth change: STAT, `LY`, `LYC`, VBlank and the sub-M-cycle `IF` cases (rung 3, M1, M2, M8, D8). Every edge is placed at SameBoy's dot for a DMG, measured dot by dot with a local probe that steps SameBoy `ea667ad7` one clock at a time from the `$0100` handoff (`GB_display_run`, `display.c:1757-1860`, `2088-2240`): dot 0 of a line is where SameBoy's line starts; on a visible line `LY` changes at dot 3, STAT reads mode 2 at dots 4-83, mode 3 at 84-255 and mode 0 from 256 ("late by 4 T-cycles", `display.c:1529`). The STAT line follows `GB_STAT_update()`: a comparator that sees no value at each `LY` change and on line 153 (153 at dots 6-7, 0 from dot 12), an LYC half that keeps its level through those gaps, and the mode the interrupt logic sees (`mode_for_interrupt`): mode 2 at dot 3 (dot 4 on line 0) and only until the scan starts, mode 0 one dot after STAT, mode 1 and VBlank at dot 5 of line 144, and the mode 2 select bit at dots 2 and 5 of line 144 (`vblank_stat_intr-GS`). Writes (D8): `IF` lands one clock into its M-cycle (`WRITE_CPU`); DMG `STAT` is `$FF` for one clock, SameBoy's length, which `stat_irq_blocking` and `stat_lyc_onoff` accept, so Pan Docs' M-cycle is not needed; SameBoy's `display_state` 7 hack is not copied. A halted DMG CPU samples `IF` 2 clocks into each M-cycle but the first after `HALT` (`sm83_cpu.c:1625-1634`; new owner function `gb_cpu_cycle_halted()` in `cpu.h`; `halt_ime1_timing2-GS`, `di_timing-GS`). The dispatch's `IF` clear 2 clocks into its last M-cycle is not needed by any gate test and is left as it was. Two pieces ahead of their place in D11, both needed by rung 3: the PPU's position at `$0100` (D9's: line 153, 53 dots before line 0, measured the same way; it sets the dot at which every CPU M-cycle starts) — its dump stays the boot ROM change's; and the first line after turning the LCD on (M9): it starts at dot 6, scans no OAM, so STAT reads mode 0 until mode 3 at dot 86 (`stat_lyc_onoff`) — where the `LCDC` write lands inside its M-cycle stays rung 4's. All 12 rung 3 tests pass, and `lcdon_write_timing-GS` (rung 4) and `intr_2_mode0_timing` (rung 5) too, which leave `pending.cmake`. `sameboy-compare` on the 12 ROMs finds no divergence until the result screen turns the LCD on again (first difference: an `LY` poll after that write, rung 4). PPU: 679 lines of 4,000; CPU 922 of 2,000. |
| 2026-12-03 | D11, fifth change: LCD off and on (rung 4, M9, M12). A DMG `LCDC` write reaches the LCD one clock before its M-cycle starts: SameBoy applies the pending clocks but 2, writes the old value with the new BG enable bit, one more clock, then the new value (`GB_CONFLICT_DMG_LCDC`, `sm83_cpu.c:218-243`). To land an access before its M-cycle the bus brings back the PPU side of SameBoy's lazy model (phase 3, D4): an M-cycle's clocks are owed to the PPU until the next access syncs them, and the CPU's `IF` reads and the end of every instruction sync too, so every other access sees what it saw before; the `LCDC` write leaves one clock owed. That one clock was all `lcdon_timing-GS` needed: it leaves `pending.cmake` and rung 4 passes. The BG enable bit's earlier clock and SameBoy's object fetch cases are mode 3's (rung 5). With it, `sameboy-compare` finds no divergence on the whole of Blargg `cpu_instrs` from the `$0100` handoff (100,000,000 instructions; it diverged at entry 47,563 before, an `LY` poll after an LCD on), nor on the 12 rung 3 ROMs, the two rung 4 ROMs and `intr_2_mode0_timing`: gate criterion 3 is reached ahead of the boot ROM change, and `sameboy_compare_cpu_instrs_until_ly` becomes `sameboy_compare_cpu_instrs`, a phase 4 gate test expecting no divergence. Picture (maintainer's choice, same change): the frontend gets a blank frame (shade 0) and the vblank callback at each frame boundary with the LCD off, the first frame after turning it on is blanked at its VBlank, and turning it on more than 10 lines after the last boundary ends a blank frame there, as SameBoy's `GB_display_vblank` does (`display.c:173-311`, `1648-1655`, `2183-2195`; `memory.c:1514-1535`); `gb.h` documents the callback's new occasions. PPU: 709 lines of 4,000; bus 289 of 1,000. |
| 2026-12-03 | Blargg `halt_bug` joins the gate at rung 1 (maintainer's addition): no phase claimed it. Its mechanism is the CPU's HALT bug (phase 2), but it waits for VBlank with `HALT` and `IME` clear (`IE` = `$01`) and shows its result on screen only: no serial output and no cartridge RAM (`$0149` = `$00`), so it is judged by framebuffer against c-sp's hardware image `halt_bug-dmg-cgb.png` (DMG-C and CGB), with the howto's palette, at 2 emulated seconds (120 frames; c-sp's time for DMG-C and the shootout's runtime). It already passes, from rung 1 on (checked at `0565a59`), so it is not pending; with the HALT bug removed from the CPU it fails. The other Blargg ROMs no phase claimed go to the roadmap only: `dmg_sound` to phase 8, `cgb_sound` and `interrupt_time` (CGB-only) to phase 17. |
| 2026-12-03 | D11, sixth change: the boot ROM on gb-c (M11, D9; maintainer's choice to keep D11's order, the FIFO following as the seventh change). With a boot ROM, `gb_reset()` is a power-on at `$0000`: every CPU register 0, `IF` 0, the LCD off with every PPU register 0 but `OBP0` and `OBP1` (`$FF`), `SC` `$7E` and the system counter at 8, all as SameBoy's `GB_reset()` leaves them (`gb.c:1716`, `1768`, `1781-1783`); the counter's 8 is SameBoy's value, not a hardware source. `$0000-$00FF` reads the boot ROM until `$FF50` bit 0 is written with 1; the bit never clears, and `$FF50` reads `$FE` before and `$FF` after (GBCTR, "Boot ROM registers"; SameBoy `memory.c:273`, `719-720`, `1629-1630`). `sameboy-compare` gains `--from 0000`: both cores run the boot ROM from power-on, CY counted from power-on. With no other change, gb-c matches SameBoy at every instruction: it reaches `$0100` at instruction 2,205,106 with CY 23,440,328, the dumps' CY, and stays identical on the whole of `cpu_instrs` (100,000,000 instructions). Gate criterion 2 is `sameboy_compare_dmg_boot_rom_checksum_zero` and `_nonzero` (2,300,000 instructions each). D9 amended (maintainer's decision): the post-boot position is guarded by `test_boot_handoff` instead of SameBoy's internals; it found one difference, the serial port's divide-by-two stage, high after the boot ROM (counter bit 7 falls 171 times from 8 to `$ABCC`) and low in the reset without one. Not observable (an `SC` write drives it low before any transfer, phase 3), but the reset now leaves it high so both paths meet. PPU: 731 lines of 4,000; bus 303 of 1,000. |
| 2026-12-03 | D11, seventh change, first part (rung 5 is split in four, maintainer's choice: background, window, objects, the DMG `BGP` conflict): the background fetcher and the BG FIFO (M5). Mode 3 runs dot by dot inside the block, from 5 dots after STAT reads mode 3 (`display.c:1838-1845`): the FIFO starts with 8 junk pixels, the fetcher reads the map entry, the low and the high tile byte in 2 dots each and pushes when the FIFO is empty, one pixel leaves per dot, and mode 3 ends when the 160th has left (`advance_fetcher_state_machine`, `render_pixel_if_possible`, `display.c:653-1107`, `2034`). The `SCX % 8` discard is SameBoy's counter, compared with `SCX` at every pixel thrown away, not a latched penalty, so mode 3 lasts 172 + `SCX % 8` dots with nothing else to wait for (`mode3_batching_length`, `display.c:1492-1493`). The FIFO is two 8-bit shift registers; the window and the objects are still rung 1's stand-ins, drawn as each pixel leaves without fetches or cost in dots, until the next two parts. Registers are read where the hardware reads them: `SCX`, `SCY`, `LCDC.3`, `LCDC.4` by the fetcher, `BGP` and `LCDC.0` as the pixel leaves. Writes (D8): `SCX` lands 2 clocks before its M-cycle (`GB_CONFLICT_SCX_DMG_AND_CGB_DOUBLE`), `SCY` 1 (`GB_CONFLICT_READ_NEW`), and `LCDC`'s BG enable bit, when set, 2, one before the rest of `LCDC` (`GB_CONFLICT_DMG_LCDC`), the clock rung 4 left to this rung (SameBoy's earlier write is the old value OR the new bit 0, `sm83_cpu.c:237`, so clearing it lands with the rest); `sm83_cpu.c:137-141`, `219-243`, `302-306`. `hblank_ly_scx_timing-GS` passes and leaves `pending.cmake`; `sameboy-compare` from `$0000` finds no divergence on the rungs 1-5 ROMs, `dmg-acid2`, `sprite_priority` and `halt_bug`, except `intr_2_mode0_timing_sprites` (objects, third part). Run dot by dot, the pipeline made the ARM 32-bit QEMU job with ASan take over 30 minutes, so mode 3 is batched as SameBoy batches it (`mode3_batching_length`, `display.c:1471-1505`, maintainer's choice): the line's dots pass without work and it is drawn whole at its last dot, unless a PPU register write first replays them one by one; a unit test draws lines both ways and expects the same picture and timing. The batch must leave out every line whose pixels or length something besides a PPU register write can change, as SameBoy's `mode3_batching_length` does (`display.c:1471-1505`): the window and object fetches (rung 5's next parts; the unit test already puts both on its line, so it turns red if they are batched without their cost), OAM DMA (rung 6), `STOP` (phase 6), HDMA (phase 17) and the ICD pixel callback (phase 16, where the ICD is tested with a fake host; `GB_MODEL_NO_SFC_BIT`), which needs each pixel at its dot. Until then nothing guards the last four: each phase adds its condition and a test. PPU: 960 lines of 4,000; bus 335 of 1,000. |
| 2026-12-03 | D11, seventh change, second part: the window in the background fetcher (M5). The window costs what the hardware costs instead of rung 1's stand-in, following SameBoy's DMG paths (`display.c:916-1107`, `1870-2087`). WY is compared with the line the comparator sees as each visible line starts, as the OAM scan starts, and at the next dot that is 1 modulo 4 after a `WY` or `LCDC` write (`wy_check_scheduled`, `display.c:1534-1559`, `1760-1761`); once matched it holds for the frame. The window starts when `WX` is 7 more than the pixel about to leave: the FIFO is emptied and the fetcher starts over on the window map (`LCDC.6`) at column 0, one fetch, 6 dots. `WX` = 0 starts it while the first tile is discarded, one dot later when `SCX % 8` is not 0; a DMG also starts it at 6 more, the screen losing a column (the last repeats the one before), except on the clock a `WX` write lands (`GB_CONFLICT_WX_DMG`, `sm83_cpu.c:263-269`); `WX` = 166 starts the next line on the window at column 1. `LCDC.5` cleared sends the fetcher back to the background as it reads its next map entry. Three DMG glitches are SameBoy's: with WY matched and `LCDC.5` clear, a push where `WX` would start the window pushes one colour 0 pixel (its issue 278), unless `LCDC.5` was cleared while the window was fetched (`sm83_cpu.c:241-243`); with the window on, `WX` matching again slips in a colour 0 pixel; right after a start, `x_pos & 7` = 6 also matches `SCX % 8` = 7 (`display.c:694`, unexplained there). The window line counter advances with every start and with `WX` = 166 at the pixel where it would start, and starts over at the end of line 143's mode 3 and with the LCD switched off or on. Found while testing: the dot-by-dot path started the FIFO one dot after the batch replay did; both now run the first dot as the fetch starts. Batching: a line the window can reach is not batched (the fetcher on the window from `WX` = 166, WY matched with `LCDC.5` set, or with `LCDC.5` clear and `WX` < 167, or a WY check pending), as SameBoy's `mode3_batching_length` leaves them out; SameBoy can batch such a line as 300 dots when no HBlank interrupt can see it, leaving the batch whenever a read of `STAT`, `LY` or `IF` syncs its PPU (`GB_display_sync`), so the 300 dots are probably not observable; gb-c simply runs those lines dot by dot. The batch equivalence test now draws lines with no window, and a new test checks each window condition keeps a line out of the batch. Checked against SameBoy `ea667ad7` frame by frame (1,700 frames each) with 22 synthetic ROMs sweeping `WX` 0-167 against `SCX` 0-7, with `LCDC.0`, `LCDC.5`, `WX` and `WY` writes at every phase of the M-cycle: every frame identical; removing each mechanism above turns at least one ROM or unit test red, except the WY check as a line starts (`display.c:1760-1761`): on a DMG it decides nothing found, since the comparator value it sees was checked at the last OAM scan and WY, `LCDC.5` and the LCD switch change only through writes that schedule their own check within 4 dots, before another write can land. It is kept for parity with SameBoy and documented as such (independent review); its unit test turns red only with the LCD-on check removed too. Debug layers (maintainer's decisions): the window flag is one per FIFO load, not one per entry, and lands with the public API in phase 9; this part adds no debug state (`docs/research/debug-layers.md`). PPU: 1,166 lines of 4,000; bus 345 of 1,000. |
| 2026-12-03 | D11, seventh change, second part (continued; maintainer's request): the 22 synthetic window ROMs the window was checked with are kept as tests (not gate criteria). `tools/sameboy-compare` generates them in C (`window_rom.c`, `--synthetic window-*`), and gains D10's framebuffer mode early: `frames` runs both cores with the boot ROM from power-on and compares the picture at every frame boundary, reporting the first frame that differs with its differing lines. CTest runs each ROM for 1,700 frames (`sameboy_frames_window-*`, labels `phase4;sameboy-compare`, native GCC/Clang jobs only). The demo comparison D10 keeps for closing reuses this mode; it is still run only then, on the local demos. |
| 2026-12-03 | D11, seventh change, third part: objects in the FIFO (M4, M5), following SameBoy's DMG paths (`display.c:611-651`, `1942-2030`). The OAM scan keeps the Y and X it read for each selected object, sorted so that the next to fetch has the smallest X, then the lowest OAM index (`add_object_from_index`). In mode 3 an object is fetched, with `LCDC.1` set, when its X is 8 more than the pixel about to leave, or 0 while the first tile is thrown away (`x_for_object_match`); the background fetcher runs on while it has not read its high byte or the BG FIFO is empty, one step more, then the tile and attributes come from OAM and the two tile bytes from VRAM: 6 dots after the wait, which is up to 5 more. The window and the one-pixel insertion are checked only as a dot starts, not after a fetch. The OBJ FIFO holds colour, palette and priority; a fetched pixel fills only a transparent entry (`fifo_overlay_object_row`), so the object fetched first wins. One entry leaves with every background pixel, dropped or drawn, mixed with `LCDC.0`, `LCDC.1` and the palettes read at that dot. Rung 1's stand-in is removed. Turning the LCD on leaves no object selected for its first line (`display.c:1688-1689`), which the stand-in hid. A line with an object selected is not batched: SameBoy batches it only as 300 dots with no HBlank interrupt possible. Every cost in the unit tests was measured clock by clock on SameBoy `ea667ad7` (STAT's mode 3 length, 54 scenarios with their pictures, all identical). `intr_2_mode0_timing_sprites` passes and leaves `pending.cmake`; `sameboy-compare` finds no divergence on it over 30,000,000 instructions. It reaches `LD B,B` at frame 238 from the `$0100` handoff, past the suite's 180 frames, so it alone gets 300 (maintainer's decision). Not modelled (maintainer's decision): the object fetch aborted by `LCDC.1` (D8). Nine synthetic object ROMs (`tools/sameboy-compare/ppu_rom.c`, renamed from `window_rom.c`) sweep 40 objects over every X against `SCX % 8` with mid-line `LCDC.0` and `SCY` writes, 8x16 objects and the window, including `LCDC.5` and `WX` writes that land during an object fetch (added after the independent review, which found the window check skipped during a fetch unguarded): 1,700 frames identical to SameBoy each (`sameboy_frames_objects-*`); removing a mechanism turns at least one red. Palette writes wait for the DMG palette conflict (fourth part). PPU: 1,333 lines of 4,000. |
| 2026-12-03 | Independent review of rung 5's second part (PR #52; report outside the repository): no mechanism diverges from SameBoy. Addressed: `rom.c`'s shadowed `title` (MSVC C4459); the line-start WY check documented as SameBoy parity with no DMG effect found (above); `gb_reset()` without a boot ROM now clears the whole PPU state first, as SameBoy's `GB_reset()` does (`gb.c:1716`), so no window fetch survives it (not visible: the next line's first discarded pixel clears the flag; a unit test checks the state); SameBoy's 300-dot window batch called probably not observable. |
| 2026-12-03 | D11, seventh change, fourth part (the last of rung 5): the DMG palette write conflict (M5, M8, D8). On DMG a write to `BGP`, `OBP0` or `OBP1` lands 2 clocks before its M-cycle, and for that first clock the PPU sees the old value OR the new one, then the new value (`GB_CONFLICT_PALETTE_DMG`, `sm83_cpu.c:195-203`; docboy `last_bgp`, citing Mealybug `m3_bgp_change`). It is the step `LCDC`'s earlier write already takes (rung 4, rung 5's first part), whose OR covers the BG enable bit only; the bus now takes it for both. All three registers, as SameBoy's `dmg_conflict_map` (`sm83_cpu.c:62-64`) has it; docboy applies the OR to `BGP` only, and no gate test tells them apart (maintainer's decision: align with SameBoy; the held-out Mealybug `m3_obp0_change` measures it at closing). SameBoy calls the palette and `LCDC` offsets "time travel" for an off-by-one in its own PPU (M8), which D8 leaves out; they are kept here because they are the same landing point `LCDC` already takes, and daid fixes it: with the write 1 clock early instead of 2, or without the OR, 464 pixels differ. daid `ppu_scanline_bgp` passes and leaves `pending.cmake`: rung 5 passes whole. Six synthetic ROMs write the palettes mid-line at every phase of the M-cycle (`palette-bgp-1`, `-2` on lines that can be batched, `palette-bgp-window`, `objects-bgp`, `objects-obp0`, `objects-obp1`): 1,700 frames identical to SameBoy each; removing the OR, landing 1 clock early, or leaving `OBP0` at the M-cycle's start turns them red, as it does the two new unit tests. The `LCDC` BG enable bit's earlier clock, left open by rung 4, landed with the first part. PPU unchanged (1,333 lines of 4,000); bus 357 of 1,000. |
| 2026-12-04 | Independent review of rung 5's fourth part (PR #55; report outside the repository): no code defects. D8 amended (maintainer's decision): the 2-clock DMG `LCDC` and palette landing SameBoy calls "time travel" is adopted as a mechanism, not a rule 8 hack; "Not copied" keeps only SameBoy's and docboy's admitted hacks. Minors addressed: the OR step names `$FF47`-`$FF49`, the bus notes the landing points are DMG's (phase 17 splits them by model), the synthetic ROMs' header lists the palette ROMs. |
| 2026-12-04 | The CPU/IF change (maintainer's decision of 2026-12-03, between the FIFO and OAM DMA): the last of the sub-M-cycle `IF` cases of "IF with PPU sources", which the fourth change left as it was. Interrupt dispatch takes its request in the M-cycle that pushes PCL, as SameBoy does on DMG (`GB_cpu_run`, `sm83_cpu.c:1674-1697`): `IF` is sampled as the push lands, the request taken is the lowest bit of that sample and IE (read after the PCH push, Mooneye `ie_push`), and its `IF` bit is cleared 2 clocks into the M-cycle. gb-c sampled and cleared `IF` after the whole M-cycle, 4 clocks late. Three consequences: a request of higher priority raised in that M-cycle no longer redirects the dispatch; a second request from the source being dispatched is lost if raised before the clear and kept from then on (the phase 2 dossier's open question, D5, settled with SameBoy: neither "always lost" nor gb-cycle's "always kept"); a timer request raised as the M-cycle ends is kept. A PCL push onto `IF` (SP = `$FF10` after the PCH push) takes the request from `IF` before the push and lands as the M-cycle starts, not one clock in as a CPU write to `IF` does: SameBoy's `cycle_write_if` (`sm83_cpu.c:96-111`) writes past the conflict map and returns the old value (maintainer's decision: align with SameBoy, whose comments mark that timing as not verified on hardware; no hardware test found either way). The CPU contract replaces `gb_cpu_clear_interrupt_flag()` with `gb_cpu_cycle_dispatch_push()`, the PCL push's M-cycle, so the bus places the sample and the clear; the vector stays the CPU's. Four synthetic ROMs (`tools/sameboy-compare/dispatch_rom.h`) sweep a STAT mode 0 request across every clock of the five dispatch M-cycles with `SCX` 0-7 and a sliding delay (`dispatch-vector`, `dispatch-same-source`, `dispatch-pcl-if`), and the timer's own request at 16 clocks (`dispatch-timer`); each diverged from SameBoy before the change and finds no divergence in 100,000 instructions after it. Removing the 2-clock clear, landing the push onto `IF` one clock in, sampling `IF` after that push, or sampling after the whole M-cycle turns at least one ROM and one of the three new bus unit tests red. No gate test needed it; it completes M8's `IF` cases before the dossier review. CPU 923 lines of 2,000; bus 401 of 1,000. |
| 2026-12-04 | Independent review of the CPU/IF change (PR #56; report outside the repository): no blockers. Every write landing of SameBoy's DMG conflict map was checked against the bus: the sample and the 2-clock clear match it for all of them, not only the two the ROMs exercise. Minors addressed: `cpu.h`'s header counts six `gb_cpu_cycle_*()` functions and two interrupt inputs; the phase 1, 2 and 3 dossiers note that `gb_cpu_clear_interrupt_flag()` was replaced by `gb_cpu_cycle_dispatch_push()`. |
| 2026-12-04 | D11, eighth change, first part (OAM DMA in two parts, maintainer's choice: against the CPU, rung 6, then against the PPU, rung 7): `src/core/dma.c`, SameBoy's transfer (`GB_dma_run`, `memory.c:1879-1917`). A write to `DMA` lands as its M-cycle starts and reads back; each M-cycle from that one on is one step, 2 clocks into it: the write's own M-cycle holds a warm-up step that copies nothing, so the next one starts with nothing copied, each of the next 160 copies one byte, one more ends it; sources `$E0-$FF` read WRAM. Against the CPU (`is_addr_in_dma_use`, `memory.c:253-269`, `785-801`, `1838-1870`): while a byte is copied, a CPU access below `$FE00` on the DMA's bus (external: ROM, cartridge RAM, WRAM; or VRAM) goes to the address the DMA has just read, but an access to the very address it reads next; a read returns that byte, a write lands there below `$A000` and otherwise ANDs the byte just copied to OAM; OAM reads `$FF` from the first copy through the last, and before a restart's first copy, and takes no write while a transfer is active. HALT (maintainer's decision): the DMA is owed the clocks only of M-cycles that start with the CPU running, so HALT's fetch counts and halted M-cycles do not, and a new contract function, `gb_cpu_woken()`, gives back one M-cycle as a request wakes the CPU or starts a dispatch, where SameBoy runs one (`sm83_cpu.c:1640-1661`); a locked CPU freezes it too, as SameBoy halts it (`ill`, `:346-351`), though SameBoy also freezes the illegal opcode's own fetch, which gb-c counts. Five synthetic ROMs sweep reads, writes, a restart and HALT with IME clear and set across the whole transfer, one M-cycle at a time (`tools/sameboy-compare/dma_rom.h`): each diverged from SameBoy before and finds none over its whole sweep after. Their bodies start 4 M-cycles after the write at the earliest; a sixth, `dma-fetch` (review of PR #57), starts the DMA from WRAM so that the M-cycle right after the write fetches from the bus a ROM source uses, before the first copy, where SameBoy sees no conflict (a conflict there turns it red). A restart's OAM read before the new first copy needs a CPU read in the M-cycle right after the write, which only a fetch from OAM could make; `oam_dma_start` and `test_dma` cover it. Source `$A0` with no cartridge RAM is left out of them: SameBoy reads the external data bus's last value there for a few clocks (open bus, `read_mbc_ram`, `memory.c:430-433`, `806-818`), which gb-c does not model (phase 3, D5); not the DMA's mechanism. The 18 rung 6 ROMs pass and leave `pending.cmake`, and so does BullyGB (rung 8): its DMA bus conflict checks were the last it failed (it fails again without the read conflict), so D11's ninth change only has to confirm it. The 18 also find no divergence from SameBoy in 1,000,000 instructions from the `$0100` handoff, in CTest (`sameboy_compare_mooneye_*`); `add_sp_e_timing` runs code copied from VRAM, which gb-c leaves empty without the boot ROM (D9), so it starts at `$0000` with 3,300,000, past the boot ROM's 2,205,106. SameBoy's `GB_dma_run` leaves its loop after the warm-up and the end step; gb-c's does not, which is equivalent because no SM83 write is followed by an M-cycle with no access (comment in `gb_dma_advance`). STOP's own DMA steps (`stop`, `sm83_cpu.c:385-453`) are phase 6's; the DMA only stops while the CPU is stopped. The 2-clock phase is not visible to the CPU and is checked against the PPU in rung 7, which also adds the condition that keeps a line with a DMA active out of mode 3's batch (`mode3_batching_length`, `display.c:1477`). DMA 148 lines of 600; bus 476 of 1,000. The HALT freeze and the woken M-cycle are open question Q8. |
| 2026-12-04 | D11, eighth change, second part (rung 7): the OAM DMA against the PPU (M10), following SameBoy's DMG paths. Order: each M-cycle runs the PPU first and the DMA after it, as `GB_advance_cycles` does (`timing.c:555-558`); while a transfer is active the bus pays the PPU and the DMA what they are owed in pieces that end on M-cycle boundaries, so the DMA's step stays 2 clocks into its M-cycle, and before each mode 3 read of OAM or VRAM the PPU runs the DMA up to the dot that read starts at (`dma_sync`, `display.c:802-818`). Mode 3: an object's tile and attributes come from the word the DMA is writing while its destination is 1-`$9F` (`oam_read`, `display.c:595-609`); this is what `strikethrough` checks. Mode 2 (maintainer's decisions, SameBoy against Pan Docs): with the CPU running, the scan leaves its Y and X buses as they were, so a stale entry may be selected again, and `STAT` reads mode 0 until the transfer ends (`add_object_from_index`, `display.c:611-651`; `GB_STAT_update`, `display.c:526-528`; `memory.c:1889-1892`); with the CPU halted and the transfer frozen, the buses read OAM and nothing is selected on DMG. The buses are the same latches as the object fetch's tile and attribute reads (`gb.h:606-611`), so `obj_tile` and `obj_attr` become `oam_even` and `oam_odd`: a frozen bus at line 63 differed from SameBoy until they were merged. VRAM (maintainer's decision): when the DMA reads VRAM, a PPU VRAM read is ORed with the DMA's address, `(src - offset) & $1FFF`, offset 1, or 0 with the CPU halted, and the byte lands in OAM at `dest - offset` (`vram_read`, `display.c:824-860`, DMG branch); SameBoy can write `oam[$A0]` there, past OAM, which gb-c skips (nothing reads it). A line whose mode 3 starts during a transfer is not batched (`mode3_batching_length`, `display.c:1477`). The wake's sync now runs the halted M-cycle to its end with the CPU still halted (`sm83_cpu.c:1625-1634`), before `gb_cpu_woken()` gives the DMA its M-cycle (Q8). Seven synthetic ROMs (`tools/sameboy-compare/dma_ppu_rom.h`) start a transfer once a frame from ROM, WRAM or VRAM, with the CPU running or halted, at a delay swept one M-cycle at a time across a line full of objects: the six `dma-ppu-*` find no difference from SameBoy in 520 frames and `dma-stat`, reading `STAT` every 2 M-cycles of the transfer, none in 100,000 instructions; seven unit tests cover each mechanism. The first six diverged before; with the DMA's phase 0 instead of 2 they turn red. The seventh, `dma-ppu-halt-ime` (independent review), wakes from HALT with a dispatch; its source is VRAM only, because the vector's fetch from ROM would meet a transfer on the external bus and run its bytes (a WRAM variant did: both cores ran the same bytes until neither executed another instruction, and their pictures then differed, a state outside this rung). `strikethrough` passes and leaves `pending.cmake`, which is now empty: every ladder rung passes. PPU: 1,441 lines of 4,000; DMA 148 of 600; bus 526 of 1,000. |
| 2026-12-04 | Closing review (gate criterion 4; D11's ninth and tenth changes, the held-out run excepted): M1–M13 implemented as mechanisms, no hack, `pending.cmake` empty, `bully` passes (ninth change), line budgets kept. Maintainer's decisions: Q8 deferred with SameBoy's model, docboy's disagreement recorded; the DMG-B rule for test revisions written in `AGENTS.md`; the open bus of a DMA from `$A0` with no cartridge RAM moved to phase 7 as an open question. docboy also backs SameBoy's `STAT` mode 0 during a transfer in mode 2. Details in "Closing review". |
| 2026-12-04 | Held-out run (gate criterion 5, in progress; "Held-out run"): 27/40 pass once the picture tests run from the official boot ROM (maintainer's decision; 24/40 without it, three Mealybug tests failing on the boot logo alone). 11 failures are shared with SameBoy DMG-B; the two `m3_lcdc_obj_en_change` tests are gb-c's own. Maintainer's decisions: model D8's aborted object fetch as SameBoy does (its two tests join the gate when it lands); study docboy's model of the nine Mealybug tests SameBoy fails and docboy passes, and the two AGE failures, before closing. Local ROMs: 16 of 18 match SameBoy for 3,600 frames; Alleyway shows the OAM corruption bug (phase 5), Donkey Kong is blocked by `JOYP` and the APU (phases 6 and 8). |
| 2026-12-04 | D8 amended after the held-out run (maintainer's decisions): the object fetch aborted by clearing `LCDC.1` is modelled as SameBoy does it (`memory.c:1551-1557`, `display.c:1951-2030`): from the fetch's first dot until its high tile byte is read, the clear cancels the dots left of the step under way, the next dot pops a pixel and steps the background fetcher with no window or object check, and the object stays selected. Clearing `LCDC.1` also lands with `LCDC`'s earlier write during an object fetch or at pixel 0 (`sm83_cpu.c:230-235`, SameBoy's "Hacks ahead"): a rule 8 hack, the project's first (`docs/HACKS.md`, H1). Mealybug `m3_lcdc_obj_en_change` and `_variant` leave the held-out for the gate, rung 5, run from the official boot ROM (their tiles are its logo, D9) with a 364-frame budget; with the abort alone they stay 2 and 18 pixels off, with the hack they pass. Ten synthetic ROMs (`sameboy_frames_objects-lcdc1-*`) clear and set `LCDC.1` mid-line and as mode 3 starts, 1,700 frames identical to SameBoy each; all ten fail without the abort, nine without the fetch case, five without the pixel 0 case. The pixel hold with an object at X = 0 pending (`display.c:660-665`) is not modelled: no test sees it. |
| 2026-12-04 | Independent review of the `LCDC.1` abort (PR #60): SameBoy's `during_object_fetch` is set as each pipeline dot starts, cleared by the first object's high tile byte read and set again only on the next pixel's dot (`display.c:1951`, `2000`, `2030`), so an object stacked at the X of one already fetched is neither aborted nor subject to the early clear (H1). gb-c keeps the same bit (`obj_run_fetched`). The pictures did not show it: ten more synthetic ROMs (`sameboy_frames_objects-lcdc1-p21` to `-p30`) write `BGP` after the two `LCDC` writes, so where it lands measures mode 3's length; all ten failed before the fix, at frame 338, and pass after it. `HACKS.md` H1 records that SameBoy leaves the MGB out of the pixel 0 case (phase 15 must follow) and that the pixel 0 condition is not limited to mode 3, invisible in both emulators. |
| 2026-12-04 | Rule 8 and the held-out (maintainer's decision, independent review of PR #60, D1): hack H1 is motivated by Mealybug `m3_lcdc_obj_en_change` and `_variant` as gate tests. They left the held-out for rung 5 by the maintainer's decision at the closing held-out run (`AGENTS.md`, phase cycle, step 4: a debugged held-out test becomes a normal gate test), and only then did H1 enter, so "a held-out test never motivates a hack before its phase closes" holds. `AGENTS.md` rule 8 is not changed. |
| 2026-12-04 | Held-out run, follow-ups ("Held-out run"): 27 of 38 pass after the two `m3_lcdc_obj_en_change` tests moved to the gate (PR #60). The docboy study classes seven Mealybug failures as a revision difference (blob, most likely DMG-C), kept red with SameBoy's DMG-B landing; AGE `oam-write-dmgC` is the OAM corruption bug and goes to phase 5 (maintainer's decision); the first visible pixel (`m3_lcdc_bg_en_change`, AGE `m3-bg-bgp`) goes to a research thread before closing (maintainer's decision). |
| 2026-12-04 | First visible pixel of a line (maintainer's decision after a research thread): the column 0 failures of Mealybug `m3_lcdc_bg_en_change` and AGE `m3-bg-bgp` are not a revision difference (DMG-B and DMG-C show the same). A candidate rule, pixel 0 leaving with the bitwise AND of its colour on its dot and the next, fits both tests and every gate test and also covers the pixel 0 part of H1, but rests on four boundary cases with shades 0 and 3 and no documented source (GateBoy hints at a separate first LCD clock pulse but does not reproduce the hardware). Documented only: gb-c keeps SameBoy's model and both tests stay red (`docs/research/dmg-revisions.md`, 4). |
| 2026-12-04 | Phase closed (maintainer's decision): the held-out run ends at 27 of 38, every failure classified by mechanism ("Held-out run"); gate criterion 5 ticked in `docs/ROADMAP.md`, phase 4 closed and phase 5 made active (`GB_ACTIVE_PHASE` 5). The eleven known failures are registered `EXPECT fail` with their reason (maintainer's decision), so phase 4's held-out tests run as gate tests without turning red. |

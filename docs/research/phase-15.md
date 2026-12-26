# Phase 15 research dossier — Game Boy Color

This is the phase 15 dossier required by the phase cycle in `AGENTS.md`. It
is written before any phase 15 code and reviewed by the maintainer first.
It describes what a Game Boy Color adds to the machine gb-c already
emulates, how SameBoy models it, where Pan Docs, docboy and the test
suites agree or do not, the measurements taken for it, the decisions
proposed to the maintainer (D-numbers) and the questions put to the
maintainer one at a time (Q-numbers).

**Status: reviewed by the maintainer on 2026-12-15.** D1 to D4 come from
the roadmap and from the maintainer's earlier decisions. Q1 to Q11 were
put to the maintainer one at a time and are decided: D18 to D29. D5 to
D17 are proposals where a question did not settle them, and are
confirmed one at a time when the code starts, as phases 13 and 14
confirmed theirs.

It absorbs and replaces the pre-research notes
`docs/research/phase-15-notes.md` (the file is deleted; git history keeps
it). Their evidence is kept whole at the end, under "Evidence", and each
of their eighteen topics is answered or deferred in "The notes' topics,
one by one".

Metaphor: the DMG was a one-room house, and the earlier phases furnished
it. The CGB is the same house with a second floor (the second VRAM bank,
seven more WRAM banks, the palettes), a lift that carries furniture up
while the owner waits (HDMA), and an owner who can choose to walk twice
as fast (double speed) while the clock on the wall, the PPU, keeps its
pace. Nothing downstairs is rebuilt; the risk is in the stairs, where the
fast owner and the slow clock meet at half steps.

Every claim says how it is known, as in the notes: **read** (in a source
at its pinned commit), **measured** (run or counted here), **inferred**
(concluded from those, not checked).

## Sources (pinned)

| Source | Pin | Used for |
|---|---|---|
| SameBoy | `ea667ad79aa28409f034b1fd6da7304e1844750d` | The model of every mechanism here: `Core/memory.c` (the CGB registers, VRAM reads, HDMA, the DMA collision), `Core/sm83_cpu.c` (`stop()`, the write conflict maps), `Core/timing.c` (`GB_advance_cycles()`, `timers_run()`), `Core/display.c`, `Core/apu.c`, `Core/gb.c` (`GB_reset()`, power-on RAM), `BootROMs/cgb_boot.asm` |
| Pan Docs | `728441a` | "GBC Enhancements" (`CGB_Registers.md`), "DMA Transfers to VRAM" (`VDMA.md`), "LCD Color Palettes (CGB only)", "BG Map Attributes (CGB Mode only)", "Object Priority and Conflicts", "Power-Up Sequence", "Serial Data Transfer (Link Cable)". At this commit it calls `KEY1` `SPD`, `KEY0` `SYS`, `SVBK` `WBK` and `HDMA1`–`5` `VDMA_*`; this dossier keeps the historical names SameBoy uses |
| docboy | `63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b` | Its CGB test ROMs and their lists (`tests/roms/cgb/`, `cgb_dmg_mode/`, `cgb_dmg_ext_mode/`, `tests/config/cgb*.json`); its model read for information |
| c-sp game-boy-test-roms | v7.0 (SHA-256 `b9a9d7a1…3832c`, already the build's) | Blargg `cgb_sound` and `interrupt_time`, Mooneye `misc/`, AGE, SameSuite, Mealybug, Gambatte, `cgb-acid2`, `cgb-acid-hell`, and each suite's how-to |
| GBEmulatorShootout | `e7e6d80768bfea8139bfe1fb51e53acb508ab27a` (already the build's) | daid's `speed_switch_timing_*` and `stop_instr*` ROMs and their pictures |
| MagenTests | `3f9c090f16e5a721db776febb9ba7d773e1c819c` (tag `0.5.0`) | Eight CGB ROMs and three pictures ("Evidence", topic 17) |
| gb-cycle | `fca4fb1f35d734df0f575cc037351566a21c6211` | `docs/hardware/CGB.md`, `docs/roadmap/10-cgb.md`: lessons only (`AGENTS.md`, oracles) |
| The official boot ROMs | SHA-256 in "Evidence", "The boot ROMs" | Kept outside the repository |

## Where gb-c stands

Measured on `main` at `25fffe1`.

- **The core is a DMG family core.** `gb_model` has seven models, none a
  CGB; `gb_init()` answers `GB_ERR_UNSUPPORTED` for anything else.
  `gb_core_t` holds one VRAM bank, 8 KiB of WRAM and a 256-byte boot ROM
  (`src/core/core.h`).
- **What the earlier phases left ready.** `gb_pixel` is 16 bits wide and
  its comment already gives a CGB pixel as the raw 15-bit colour
  (`include/gb/gb.h`). The serial clock is a divider of the system
  counter (`docs/research/phase-14.md`, D3). The APU counts in SameBoy's
  2 MiHz cycles and keeps, unused, the parts that only an odd count
  reaches (`src/core/apu.c`, comments at lines 667, 722, 744, 1060,
  1170). `STOP` has its four DMG branches and no speed switch
  (`src/core/cpu.c:790`). The model is read where each mechanism lives
  (`docs/research/phase-12.md`, D7, D8).
- **The core counts whole clocks.** `gb->clocks`, `ppu_owed` and
  `dma_owed` are in periods of 4,194,304 Hz, and an M-cycle is 4 of them
  (`src/core/bus.c`, `m_cycle()`). A double-speed T-cycle is half a
  clock (M2, D6).
- **Room in the budgets** (`AGENTS.md`; lines with each header):

  | Unit | Lines | Budget | Note |
  |---|---|---|---|
  | CPU | 1,210 | 2,000 | |
  | PPU | 1,955 | 4,000 | the CGB's largest share goes here |
  | APU | 1,681 | 2,500 | |
  | Timer and interrupts | 271 | 500 | |
  | DMA (OAM and HDMA) | 197 | 600 | HDMA was planned in this row |
  | Bus and memory map | 826 | 1,000 | tight: every CGB register is decoded here (D8) |
  | Serial | 197 | 500 | |
  | Save states | 579 | 600 | will not hold the CGB's state (D23) |

- **The test bench** registers a test once per model in `MODELS`, pairs
  one boot ROM per model by SHA-256, and compares frames with SameBoy as
  DMG shades (`docs/research/phase-12.md`, D21; `phase-13.md`, D12). The
  report lists already carry 553 rows marked `missing CGB`
  (`tests/roms/reports/*.toml`), on the CGB-0, B, C, D and E.

## The models

The maintainer's choice of 2026-12-14 (the notes' topic 1), recorded here
as D3. The models followed what a test can tell apart, not SameBoy's list
of six, until step 18 made the CGB-A one of its own (maintainer's
decision, 2026-12-23), so they are now SameBoy's six:

| Model | What it is | Behind |
|---|---|---|
| CGB-E | the reference, built first and whole, double speed included | SameBoy's default and best-measured revision; AGE `cgbE`, SameSuite, Blargg, docboy |
| CGB-D | the E with its differences, one at a time | Mealybug `_cgb_d`, SameSuite `channel_1_sweep_restart_2`; its `LCDC.4` case left out until topic 7 is settled |
| CGB-C | the early family | AGE `cgbBC`, Mealybug `_cgb_c`, Gambatte `cgb04c` |
| CGB-B | the C with the extra length clock | SameSuite's `cgb0B` ROMs |
| CGB-A | a model of its own, as SameBoy's: the B with the 0's OAM DMA collision (step 18) | SameBoy; no public test tells it from the B or the 0 |
| CGB-0 | the A with `cgb0_boot.bin` | Mooneye `boot_div-cgb0` |

The AGB is phase 16. A place where SameBoy tests `> GB_MODEL_CGB_E` is
written so that a third answer fits later without moving code (topic 11).

## Mechanisms in scope

Each is described as SameBoy models it for the CGB-E unless said. "≤ C"
and the differences between revisions are in "Evidence".

### M1. Two machines in one: the CGB and its two modes

A CGB runs in **CGB mode** or in **DMG compatibility mode** (Pan Docs'
"Non-CGB Mode"). The boot ROM chooses: it writes the header's CGB flag
(`$0143`) to `KEY0` (`$FF4C`) if bit 7 is set, or `$04` otherwise, and
then unmaps itself through `$FF50`, which locks `KEY0` (Pan Docs,
"Power-Up Sequence", "Behavior"; read). SameBoy: `cgb_mode = !(value &
$0C)`, writable only before `boot_rom_finished` (`memory.c:1633-1638`).

There are therefore three predicates, and each mechanism names the one
it depends on:

- **the model is a CGB** (`GB_is_cgb()`): the silicon. No OAM corruption
  bug, the CGB's line timing, the CGB APU, `VBK` reads, `BGPI`/`OBPI`,
  `PCM12`/`PCM34`, `$FF72`, `$FF73`, `$FF75`;
- **CGB mode** (`cgb_mode`): what the game may use. `KEY1`, `VBK`
  writes, `SVBK`, `HDMA1`–`5`, `RP`, `$FF74`, palette data after boot,
  `SC` bit 1, tile attributes, the second VRAM bank for tiles, BG
  priority, `LCDC.0` as priority;
- **the boot ROM is still mapped**: `KEY0`, `OPRI` as a live switch,
  palette data and `SVBK` in either mode.

gb-cycle's lesson, in its words: "Do not treat `GbCompatible` as DMG
silicon" (`docs/hardware/CGB.md`, "Pitfalls").

### M2. Time: the CPU's half clock

In double speed the CPU, the timer, the serial port and the OAM DMA run
on a clock twice as fast; the PPU, HDMA and the APU's rates do not change
(Pan Docs, "FF4D — SPD"; read).

SameBoy counts in two units (read, `timing.c:472-561`): the CPU hands
over **CPU T-cycles**, 4 to an M-cycle at either speed; the timer, the
DMA and the speed switch count them as they come; then, "not affected by
speed boost", they are doubled in single speed (`cycles <<= 1`,
`:518-520`) into **8 MiHz ticks** for the PPU, the joypad, the data bus's
decay, the infrared port and the cartridge's clock. A dot is 2 ticks; a
double-speed T-cycle is 1 tick, half a dot.

The PPU itself still moves in dots: its state machine divides the ticks
by 2 and every wait in `display.c` is a count of dots
(`GB_STATE_MACHINE(gb, display, cycles, 2)`, the waits adding up to 80,
456 and so on). What a half dot changes is on which side of a dot's edge
a CPU access falls: in double speed a write lands 0, 1 or 2 T-cycles
before the end of its M-cycle (M9), so at a whole or at a half dot. A
lone tick is not simply kept, though: step 2 measured that SameBoy's
waits end on the first tick past a dot's edge and its batched stretches
on the second ("Step 2 as built").

gb-c counts whole clocks today (above). gb-cycle's lesson: "Do not model
double speed as a global frame, dot, or host-sample-rate multiplier"
(`CGB.md`, "Pitfalls").

### M3. Memory: the banks and the boot ROM

- **VRAM:** two banks of 8 KiB; `VBK` (`$FF4F`) bit 0 picks the one the
  CPU sees, in CGB mode only; it reads `$FE | bank` on any CGB
  (`memory.c:685-689`, `:1658-1663`; Pan Docs, "VRAM Banks"). Bank 1
  holds the attribute maps at the tile maps' addresses.
- **WRAM:** eight banks of 4 KiB; bank 0 at `$C000`, and `SVBK`
  (`$FF70`) bits 2-0 pick the one at `$D000`, 0 meaning 1; writable in
  CGB mode or while the boot ROM is mapped; reads `$FF` outside CGB mode
  (`memory.c:679-684`, `:1649-1657`).
- **The boot ROM** is 2,304 bytes, mapped at `$0000`–`$00FF` and
  `$0200`–`$08FF`, with the cartridge's header showing through between
  them (Pan Docs, "Power-Up Sequence", "Size").
- **`$FEA0`–`$FEFF`** on the CGB-E reads the address's high nibble twice
  and has no RAM (`memory.c:502-535`; Pan Docs, "FEA0–FEFF range").
- **Power-on RAM:** plain random bytes in WRAM and HRAM on the CGB-E,
  VRAM zero, OAM left to the boot ROM (`gb.c:1456-1560`, `:1727-1731`).
- **The data bus and a read of locked VRAM:** as today; the CGB-E's
  VRAM read at the end of mode 3 returns the last value of the CPU's
  VRAM bus and then latches the new one (`memory.c:307-336`).

### M4. The small registers

Read in `memory.c:625-745` and `:1440-1456`, `:1629-1702`, `:1765-1775`:

| Register | Model is a CGB | CGB mode only |
|---|---|---|
| `KEY0` `$FF4C` | written only while the boot ROM is mapped; never read back by SameBoy's `read_high_memory` (reads `$FF`) | |
| `KEY1` `$FF4D` | | bit 0 armed, bit 7 the speed, `$7E` set on read; `$FF` otherwise |
| `VBK` `$FF4F` | reads `$FE` or `$FF` | writes |
| `BANK` `$FF50` | reads `$FE | finished` | |
| `RP` `$FF56` | written on any CGB | read: `$FF` otherwise. Bit 4 reads 0 on the CGB-E alone. The receiver is phase 20: bit 1 reads 1, no light |
| `OPRI` `$FF6C` | bit 0, `$FE` set on read; a live switch only while the boot ROM is mapped (or `KEY0` bit 3) | a plain latch afterwards |
| `SVBK` `$FF70` | | above |
| `$FF72`, `$FF73` | plain bytes | |
| `$FF74` | written on any CGB | read: `$FF` otherwise |
| `$FF75` | bits 6-4, `$8F` set on read | |
| `PCM12`, `PCM34` `$FF76`, `$FF77` | each channel's digital output, read-only (M11) | |

Pan Docs agrees on all of them ("Documented registers", "Undocumented
registers"), and says the PGB mode of `KEY0` bit 3 is "not well
researched". SameBoy's comment on `KEY0`: "The real 'contents' of this
register aren't quite known yet" (`memory.c:1635`). MagenTests
`key0_lock_after_boot` tests the lock.

### M5. Colour: the palettes

Two palette memories of 64 bytes, eight palettes of four 15-bit colours
for the background and eight for the objects, behind `BGPI`/`BGPD`
(`$FF68`, `$FF69`) and `OBPI`/`OBPD` (`$FF6A`, `$FF6B`): bits 5-0 of the
index register address a byte, bit 7 makes a write to the data register
increment it, and it reads with bit 6 set (`memory.c:692-712`,
`:1665-1696`; Pan Docs, "LCD Color Palettes (CGB only)").

- **Blocked in mode 3.** While the PPU uses the palettes
  (`cgb_palettes_blocked`), a read of the data register gives `$FF` and
  a write is dropped, but the index still increments
  (`memory.c:1680-1686`). The block is not mode 3 itself: it starts 3
  dots after `STAT` shows mode 3, and in single speed it is last lifted
  5 dots into mode 0 (`display.c:1832-1845`, `:2113-2121`); its exact
  dots are measured in step 6. SameSuite
  `ppu/blocking_bgpi_increase` tests the increment.
- **After boot in compatibility mode** the data registers are dead:
  `$FF` on read, writes dropped, by "the behavior of a broken Game &
  Watch Gallery 2 ROM on a real CGB. A proper test ROM is required"
  (`memory.c:1674-1678`).
- **Compatibility mode keeps using them:** the background takes BG
  palette 0 through `BGP`, objects take OBJ palette 0 or 1 through
  `OBP0` or `OBP1` (Pan Docs, "Compatibility palettes";
  `display.c:747-776`). The boot ROM picks the three palettes from a
  table by the title's checksum when the licensee is Nintendo, palette
  set `$00` otherwise, and the player's buttons override it during the
  logo (Pan Docs, same section).
- **A pixel** is the 15-bit colour, as `gb_pixel` already says. The
  curve from it to the screen is the player's (topic 12, D16). With the
  LCD off a CGB shows white (`display.c:227-229`).

### M6. The CGB's PPU, in CGB mode

Read in `display.c`: `:717`, `:943-1023`, `:1121-1140`, `:1188-1250`,
`:2013-2021`; Pan Docs, "BG Map Attributes", "Object Priority and
Conflicts", "LCDC.0".

- **Tile attributes.** With each tile index the fetcher reads the byte
  at the same address in VRAM bank 1: palette (bits 2-0), tile data bank
  (bit 3), horizontal and vertical flip (bits 5, 6), priority (bit 7).
  They travel through the FIFO with the pixel.
- **Objects:** attribute bits 2-0 pick the palette and bit 3 the VRAM
  bank; bit 4 is unused in CGB mode.
- **Object priority** is by position in OAM, not by X, unless the boot
  ROM set `OPRI` bit 0 (M4). The mode 2 scan orders its ten objects
  accordingly.
- **Priority between background and objects:** `LCDC.0` no longer
  blanks the background in CGB mode; cleared, it puts every object on
  top. Set, a background pixel that is not colour 0 wins if the tile's
  attribute bit 7 or the object's bit 7 says so.
- **No DMG-only cases:** no pixel pushed where `WX` would start the
  window, no `WX` = 166 line, no LCD-PPU desynchronisation
  (`display.c:1086`, `:1486`, `:1896-1934`, `:2080`): each is already
  guarded by the model in gb-c or needs the guard.
- **The CGB's own fetcher cases:** the tile's X is one less than the
  DMG's outside an object fetch (`:943`), `SCY` is taken once with the
  tile from the CGB-D on (`:945-948`), and a change of `LCDC.4` during
  a fetch reads the tile index as data (`tile_sel_glitch`, `:874-895`;
  Mealybug's PPU document).
- **Objects are found whatever `LCDC.1` says** (`:662`, `:1953`): on a
  CGB a hidden object still costs its fetch.

### M7. The CGB's line

The line is 456 dots on every model. What moves on a CGB, read in
`display.c:1757-1860`, `:2086-2125`, `:2222-2232`:

- **Locks:** OAM writes are blocked from the line's first dot in single
  speed; OAM reads on the CGB-D and E stay blocked one dot into mode 0;
  the DMG's early lock of VRAM reads, three entries before the scan
  ends, is not a CGB's (`:1817-1822`).
- **Line 153:** `LY` reads 153 for 2 counts and `LY`=`LYC` keeps
  comparing with 153 (the CGB-D and E; "Evidence").
- **`LYC` and `WY`:** the window's `WY` check uses the line counter
  directly in single speed (`:513`); an `LYC` write has a case of its
  own (`memory.c:1462-1470`, "This hack is disgusting").
- **`STAT` writes** have no `$FF` clock: the old bit 6 is kept for one
  T-cycle (`sm83_cpu.c:176-186`).
- **The frame after the LCD turns on** is repeated, not blanked: a CGB
  holds its last picture (`display.c:211-218`).
- **`STOP`** does not stop a CGB's PPU (`display.c:221`, `:1594`).

### M8. Double speed and `KEY1`

Read in `sm83_cpu.c:385-453`, `timing.c:472-520`.

- `STOP` with `KEY1` bit 0 set, and no selected button held, switches
  the speed instead of stopping: `KEY1` is cleared; the CPU is halted
  for `$20008` of its T-cycles unless an interrupt is pending; to double
  speed the switch itself happens 6 T-cycles later.
- **The PPU is held, not the timer:** `speed_switch_freeze` withholds 1,
  2 or 5 T-cycles from everything that runs on 8 MiHz ticks. Its own
  comment: "speed switching takes 2 extra T-cycles (so 2 PPU ticks in
  single->double and 1 PPU tick in double->single)".
- **What SameBoy does not model:** a switch back to single speed with
  the LCD on can leave the CPU half a dot off the PPU ("PPU odd mode,
  which is currently not supported. Reverting to even-mode",
  `:412-417`), and the same for the APU ("not tested", `:418-420`).
  AGE's `spsw-interrupts`, `lcd-align-ly` and `spsw-tima` fail on every
  SameBoy revision ("Evidence"; topic 16).
- **Pan Docs disagrees on the pause:** "The CPU stops for 2050 M-cycles
  (= 8200 T-cycles)", against SameBoy's 131,080 T-cycles, a factor of
  16; and it says `DIV` does not tick and the PPU's locks freeze during
  it, which SameBoy does not model. To be settled by measuring AGE
  `spsw-div`, daid's `speed_switch_timing_div`, `_ly` and `_stat` and
  Gambatte's 242 `speedchange` ROMs on SameBoy before step 11 (D2:
  SameBoy unless a hardware test says otherwise).
- **What doubles:** the timer and `DIV` (the DIV-APU bit moves from 12
  to 13 so the frame sequencer keeps 512 Hz, `timing.c:284`), the serial
  clock, the OAM DMA (M10). **What does not:** the PPU, HDMA's byte
  rate, the APU's cycle (`timing.c:300-317` adds one APU cycle per
  M-cycle instead of two).

### M9. Where a register write lands

SameBoy has one table of write conflicts per family and, for the CGB,
one per speed (`sm83_cpu.c:31-54`, `:113-317`; read):

| Register | CGB, single speed | CGB, double speed |
|---|---|---|
| `LCDC` | at the M-cycle's end; clearing bit 4 raises the tile glitch for 1 T-cycle | 2 T-cycles early with bits 0 and 7 kept old, then whole; any change of bit 4 raises the glitch for 2 |
| `STAT` | old bit 6 for 1 T-cycle | old bit 3 for 1 T-cycle |
| `BGP`, `OBP0`, `OBP1` | 2 T-cycles early (CGB-D, E); 1 on ≤ C | at the end |
| `SCX` | at the end | 2 T-cycles early, as the DMG |
| `WX` | 1 T-cycle in (`WRITE_CPU`) | at the end |
| `LYC` | `WRITE_CPU` | at the end |
| `IF` | `WRITE_CPU` | `WRITE_CPU` |
| `NR10` | — | the sweep's stepping held for the last T-cycle on ≤ C |

SameBoy's own notes on them: "TODO: Verify for CGB ≤ C for BG_EN and
OBJ_EN", "This condition is different from single speed mode. Why? What
about odd modes?" (`:285-289`). gb-c lands writes in `gb_land_write()`
(`src/core/write_land.c`; in `bus.c` until step 13), by the model, with no table (`phase-12.md`, D13).

### M10. OAM DMA on a CGB, and HDMA

**OAM DMA** (`memory.c:1836-1912`, `display.c:601-629`, `:829-860`):
no OAM corruption bug; it runs twice as fast in double speed; on the
CGB-E a halted DMA does not hide the objects, and a CPU write during
a DMA goes on to memory at the DMA's source when that is below `$A000`
("Evidence", "CGB-E alone").

**HDMA** (`memory.c:1703-1745`, `:1919-1983`; Pan Docs, "DMA Transfers
to VRAM"), CGB mode only:

- Source `HDMA1`/`2` (low 4 bits ignored; `$E000` and above read as
  `$F000`), destination `HDMA3`/`4` inside VRAM, length and mode in
  `HDMA5`. The two addresses keep counting across transfers (SameSuite
  `dma/gbc_dma_cont`).
- **General transfer** (bit 7 clear): the CPU waits while every block
  is copied, a byte per 2 T-cycles in single speed and per 4 in double.
- **HBlank transfer** (bit 7 set): one block of 16 bytes at each
  HBlank of lines 0 to 143; started in HBlank it copies at once; not
  while the CPU is halted or stopped (`display.c:2115`,
  `sm83_cpu.c:364-375`, `:447`, `:1645`; MagenTests `hblank_vram_dma`).
  Writing bit 7 clear cancels it and `HDMA5` then reads the blocks left
  with bit 7 set.
- A source in VRAM or above `$E000` copies the data bus's value; a copy
  while VRAM writes are locked goes to both banks (`:1951-1953`).
- **Against the PPU's fetch:** when the PPU reads VRAM in the same
  cycle the byte is written to the two addresses ANDed. SameBoy: "They
  happen only on my CGB-E" in single speed (`:1956-1968`), and one
  block compiled out as depending on "my specific GB-Live32"
  (`:1922-1928`). This is one of topic 8's cases (D18).

### M11. The CGB's APU

The frame sequencer, the channels and the mix are phase 8's. What a CGB
changes, from "Evidence" and `apu.c`:

- **The cases phase 8 took for the DMG and a CGB-E does not have:** the
  wave RAM access window and the retrigger corruption of channel 3, the
  length counters writable with the APU off, the DMG's `NRx2` and
  `NR43` variants, the DMG's delayed start of channel 4. Blargg's
  `cgb_sound` tests 08 to 12 are these.
- **The CGB-E's own:** wave RAM read or written while channel 3 plays
  goes to the byte being played at any time; the phantom duty step of
  channels 1 and 2 (CGB-D and E); in double speed the envelope's tick
  put off to the next pass of `DIV` (`apu.c:736-738`); the `NR43`
  glitch with the CGB-E's two tables (`:1532`, `:1668`; D18).
- **`PCM12` and `PCM34`** read each channel's 4-bit output; clean on
  the CGB-D and E.
- **Wave RAM at power-on** is written by the boot ROM, `$00`, `$FF`,
  ... (not on the CGB-0).
- **Not the core's:** the interference of the infrared LED
  (`apu.c:308`) and of the AGB, tuned by ear (`phase-8.md`, D13).

### M12. The serial port's fast clock

`SC` bit 1, CGB mode only, moves the internal clock from counter bit 7
to bit 2: `serial_mask = cgb_mode && (value & 2) ? 4 : $80`
(`memory.c:1749-1762`; read). Outside CGB mode bit 1 is forced to 1 in
the register and has no effect. With double speed that gives the four
rates of Pan Docs ("Serial Data Transfer", "FF02 — SC"): 8,192, 16,384,
262,144 and 524,288 Hz. gb-c's clock is already the counter's edge
(`phase-14.md`, D3).

**Two consoles at different speeds.** The link library's lead counts
plain clocks, which is right while both run at one rate
(`phase-14.md`, difference 9, left "and phase 15 looks at it again").
SameBoy weights its offset by each console's clock rate, which covers
an SGB beside a DMG. A CGB in double speed has the same clock rate as
one in single speed: what doubles is how many instructions fit in a
clock, not the clock. So the lead stays correct for two CGBs at any
speeds as long as it counts clocks of emulated time (measured in step
14 on a pair at different speeds; inferred until then). What does
change is the cost: a core in double speed runs twice the instructions
per frame (D15).

### M13. `HALT` and `STOP` on a CGB

- A halted CGB samples `IF` at the end of the M-cycle, where a DMG does
  it 2 T-cycles in (`sm83_cpu.c:1625-1633`).
- `STOP` without a speed switch: the four branches of phase 6; the PPU
  keeps running on a CGB and the LCD shows what Pan Docs describes by
  the mode it was in ("FF4D — SPD", last list; daid's `stop_instr.gb`
  and `stop_instr_gbc_mode3.gb` photograph it).
- AGE `halt/*-cgbBCE` (3) and Gambatte `halt/` (83) are the tests.

### M14. What is not in this phase

The infrared receiver and two consoles facing each other (phase 20; the
`RP` register is here as M4 has it). The AGB (16). MBC6 and MBC7 (21).
The palette-switching window of `$FF71`–`$FF74` (Pan Docs, "Scrapped
palette switching menu"): the registers are plain bytes. PGB mode. BESS
names (phase 22; topic 13).

## How the others do it

- **docboy** has one CGB with no revision (its `tests/config/cgb.json`
  runs SameSuite ROMs it names `-cgbE` and `-cgbDE`, so its unit is
  probably an E; inferred). Its tests are the largest set there is:
  6,977 ROMs for CGB mode, 4,245 of them `double_speed`, 1,339 `apu`,
  644 `hdma`, 428 `ppu`; 931 more for compatibility mode and 26 for a
  "DMG ext" mode (measured on its tree). Its lockstep scheduler is not
  copied (`AGENTS.md`).
- **Gambatte** tests one device, `cgb04c`: 3,154 results, by family
  `oamdma` 418, `sprites` 380, `window` 255, `speedchange` 242, `dma`
  (HDMA) 229, `sound` 161, and 37 smaller families (measured on c-sp
  v7.0).
- **gb-cycle** (lessons only): its CGB was built as slices over the DMG
  core with the DMG suite as a guard after each one; it kept revisions
  0, C, D and E, with A and B "deferred until validated"; it never made
  `OPRI` a live switch after boot; its pitfalls list is quoted in M1
  and M2. Its roadmap orders the work: boot registers, `STOP` and speed
  switch, palettes and `cgb-acid2`, HDMA, HWIO, APU.

## Decisions

### D1. Scope (maintainer, roadmap)

Phase 15 is the CGB: double speed, HDMA, palettes, the VRAM and WRAM
banks, the fast serial clock, the CGB's APU, the CGB models in the
borrowed border, the player's colour correction, and four local
programs compared with SameBoy (`docs/ROADMAP.md`).

### D2. SameBoy is the default (maintainer)

Where a choice is open, gb-c follows SameBoy. Every difference from
SameBoy is noted with its kind, (a) internal to how SameBoy works or
(b) away from both SameBoy and the hardware, and all of them go to the
maintainer one at a time at closing (maintainer's rules, 2026-12-13).

### D3. The models (maintainer, 2026-12-14)

As in "The models". `GB_MODEL_CGB_E`, `_CGB_D`, `_CGB_C`, `_CGB_B`,
`_CGB_0`, and `GB_MODEL_CGB_A`, at first an enumerator equal to
`GB_MODEL_CGB_B` and since step 18 a value of its own (maintainer,
2026-12-23).
Each enters `gb_model` with the step that implements it, so `gb_init()`
never accepts a model that is only half there.

### D4. Many small steps (maintainer, 2026-12-12)

The phase is split into the steps of D17, each with its mechanisms, its
tests and an objective definition of done, and each a pull request of
its own behind an independent review.

### D5. The model is asked by family, where the mechanism lives (confirmed 2026-12-16)

SameBoy orders its models and writes `model <= GB_MODEL_CGB_C`.
gb-c's enumerators are not ordered and stay so (their values are in
save states). Each unit asks one of a few predicates, kept in one
header with the model: `gb_is_cgb()`, and for the CGB's two families
one predicate named for what it means. No table of parameters per
model (`phase-12.md`, D7, D8; topic 9). The sites where SameBoy's
`<= CGB_C` is simply "as the DMG" need no code: gb-c already does it.

### D6. The core counts half clocks inside; the API keeps clocks (confirmed 2026-12-15)

The bus and what it owes the PPU are counted in 8 MiHz ticks, half a
clock, as SameBoy's are; the PPU still runs dots, and what it does with
a lone tick is step 13's, on step 2's measurement ("Step 2 as built");
the timer, the serial port and the OAM DMA count CPU T-cycles.
`include/gb/gb.h` keeps its clock of 4,194,304 Hz, and `gb_step()`
still reports clocks. It comes as a `refactor:` step of its own,
before any CGB code, with every committed state digest and every
comparison unchanged as its proof. *Rejected:* a flag that halves every
count in double speed (gb-cycle's pitfall), and running the PPU itself
in half dots (SameBoy does not, and it would double the PPU's work on
every model).

### D7. Three predicates, never one "is colour" flag (confirmed 2026-12-16)

M1's three predicates are state of the core: the model, `cgb_mode` and
the boot ROM's mapping. Each register and each PPU path names the one
it depends on, with SameBoy's line.

### D8. A unit for the CGB's system registers (maintainer; D24)

`KEY0`, `KEY1` and the speed switch, `VBK`, `SVBK`, `$FF72`–`$FF75`,
`RP`'s register and the mode predicates go in a new unit,
`src/core/cgb.c` with its header, so that the bus keeps to decoding.
HDMA goes in `dma.c`, whose row was sized for it. The palettes and
their ports go in the PPU. The budget of the new unit is D24's.

### D9. Boot ROMs and the start without one (maintainer; D19)

Four images, `cgb0_boot.bin`, `cgb_boot.bin`, `cgbE_boot.bin` and (in
phase 16) `cgb_agb_boot.bin`, fetched from the pinned source and paired
with their models by SHA-256, never stored (`AGENTS.md`, rule 10). The
core's boot ROM buffer grows to 2,304 bytes. The pinned source has all
of them (measured, 2026-12-15: `cgb0_boot.bin`, `cgb_boot.bin` and
`cgbE_boot.bin` fetched from gbdev with the SHA-256 of "Evidence"), so
the CGB-E runs its own image, where SameBoy's frontend falls back to
`cgb_boot.bin`: a difference of kind (a), two bytes no test ROM can
see.

A start with no boot ROM sets the mode from the header's CGB flag, as
the boot ROM would, and the state at `$0100` from SameBoy's, one dump
per boot ROM and per mode. What it does for a DMG cartridge's colours
is D19.

### D10. Colours in the bench (maintainer)

Confirmed as proposed by the maintainer on 2026-12-15, when step 1
started.

Frames are compared with SameBoy as 15-bit colours, before any curve:
SameBoy is run with its colour correction disabled and each channel is
taken back to 5 bits. A reference picture is compared through the rule
its suite declares, written in its test list: c-sp's pictures use
`(X << 3) | (X >> 2)` per channel, and for compatibility mode the fixed
colours of AGE's how-to (background `#000000`, `#0063C6`, `#7BFF31`,
`#FFFFFF`; objects `#000000`, `#943939`, `#FF8484`, `#FFFFFF`; read in
`age-test-roms/game-boy-test-roms-howto.md`), which are the colours of
palette set `$00` (checked against the boot ROM's run in step 5).

### D11. Test lists and the models they name (maintainer; topic 2)

Confirmed as proposed by the maintainer on 2026-12-15, when step 1
started.

`MODELS` gains `cgb-0`, `cgb-b`, `cgb-c`, `cgb-d`, `cgb-e`. A list
names the models its reference was verified on:

| Suite | Models |
|---|---|
| Mooneye `-C`, `-cgb`, `-cgbABCDE`, and its tests with no suffix | every CGB model; `boot_div-cgb0` the CGB-0 alone |
| AGE | `cgbE` the E; `cgbBC` the B and C; `cgbBCE` the B, C and E; and the D where SameBoy's D passes |
| Mealybug | `_cgb_c` the C; `_cgb_d` the D, and the E where SameBoy's E gives the D's picture |
| SameSuite | the suffix where it has one; no suffix, the D and E (c-sp: "only work on CPU CGB E"), and the C for the 17 its ROM report shows there (2026-12-23) |
| Blargg, the acid tests, daid, MagenTests | the E, and every model once it exists |
| Gambatte `cgb04c` | the C (topic 3: the board is not the chip; two of c-sp's how-tos call the CGB-CPU-04 a "CPU CGB C", and gbhwdb was not reachable from here to check) |
| docboy | the E, each failure compared with SameBoy's E first, as the DMG-C's references were (D20) |

A ROM is registered as pending in step 1 and leaves `pending.cmake`
with the step that makes it pass. A ROM SameBoy fails on its model is
`EXPECT fail` with its analysis here, as before.

### D12. Cases with no mechanism (maintainer; D18)

SameBoy's `NR10` corruption table, its `NR43` glitch maps and the
HDMA collision are tables of observed results, which rule 2 forbids,
and SameBoy calls them instance specific. Phase 8 took the DMG's
`NR43` and `NRx2` variants as SameBoy's fixed model. The proposal for
the CGB: none enters unless a registered test turns red without it;
one that does enters behind `GB_HACKS` under rule 8, listed in
`docs/HACKS.md`. Left out, each is a difference of kind (b), noted.

### D13. Save states (maintainer; D23)

The state gains what M1 to M12 add: the mode and the lock, the speed
and its three countdowns, both VRAM banks, all WRAM banks, the bank
registers, both palette memories and their indexes, `OPRI`, HDMA's two
addresses, length and flags, the small registers, the tile attributes
in the fetcher and the FIFOs, and the APU's CGB state. A DMG family
model's state keeps its bytes and its committed digests, as phases 13
and 14 kept them: the CGB's blocks are written only for a CGB. A state
of another model is refused. Whether that needs a new format version,
and `state.c`'s row, are D23. Every step from 3 on adds its state and
its round trip (`docs/ROADMAP.md`, phase 11).

### D14. The serial clock and the link (built as proposed, step 15)

`SC` bit 1 picks the counter's bit, in `serial.c`. The link library is
not changed unless step 14's measurement contradicts M12; a linked
pair of CGBs is compared with two linked SameBoys on a synthetic pair
at each of the four rates.

### D15. Speed is measured (maintainer, roadmap)

One CGB core in double speed is timed on the maintainer's machine with
phase 14's bench, on the gate's commercial ROM and on a synthetic ROM
that stays in double speed, and two linked. The figure is recorded for
phases 17 and 20. The target is D26's.

### D16. The player (maintainer; D27, D28)

The CGB models under "Model", each paired with its boot ROM by
SHA-256; a "Colour correction" setting with SameBoy's modes, applied
by the player to a CGB's 15-bit pixels and to an SGB's colours
(`phase-13.md`, D35); the borrowed border on the CGB models
(`phase-13.md`, D25); frame blending on colours; white for an LCD that
is off. The details are an addendum written before that step, as
phase 14's was ("The addendum of D16", below).

### D17. Order of the work

Every step is one pull request (some are several, said below), with
tests first, an independent review, and the DMG family's tests and
digests unchanged as a standing condition. "Done" is what can be
checked.

| # | Step | Mechanisms | Tests that prove it | Done when |
|---|---|---|---|---|
| 1 | Lists and bench | — | every CGB ROM of D11 registered as pending; `--model cgb-e` in `gb-romtest`, `gb-headless` and `sameboy-compare`; the boot ROMs fetched; frames compared as 15-bit colours (D10) | the bench's own tests pass: a CGB picture equal to and one pixel off its reference, a wrong boot ROM SHA-256 refused; nothing in the core changes |
| 2 | The half clock (D6) | M2 | none new | every existing test, comparison and state digest unchanged on all seven targets; a measurement, recorded here, of SameBoy's PPU showing no change on an odd tick |
| 3 | The model, the memory and the small registers | M1, M3, M4 | unit tests per register and predicate, each citing its line; Mooneye `misc/bits/unused_hwio-C`; power-on RAM against SameBoy's | `GB_MODEL_CGB_E` runs a ROM with no picture; the state round trip covers the new memory |
| 4 | Palettes and the picture in CGB mode | M5 (ports, no blocking), M6 | `cgb-acid2`; synthetic `sameboy_frames` ROMs for attributes, banks, flips, the two priorities and `OPRI` | `cgb-acid2` matches its picture from the post-boot state |
| 5 | The boot ROM and compatibility mode | M1, M5 (compatibility), D9 | `sameboy-compare` on `cgbE_boot.bin` from `$0000`, on a CGB and on a DMG cartridge; Mooneye `boot_regs-cgb`, `boot_hwio-C`, `boot_div-cgbABCDE`; `dmg-acid2` on the CGB; MagenTests `key0_lock_after_boot`; the post-boot dumps regenerate | no divergence through the boot ROM; both ways of starting pass the three Mooneye boot tests |
| 6 | The CGB's line: locks, `STAT`, `LY` | M7, M5 (blocking) | Mooneye `-C` and unsuffixed `ppu/` tests; AGE `ly-cgbE`, `oam-read-cgbE`, `oam-write-cgbBCE`, `vram-read-cgbBCE`, `stat-mode-cgbE`, `stat-int`; SameSuite `ppu/blocking_bgpi_increase` | those pass; `sameboy-compare` finds no divergence on Blargg `cpu_instrs` on the CGB-E |
| 7 | Writes in mode 3, single speed | M9 (first column), M6 (fetcher cases) | AGE `m3-bg-bgp`, `m3-bg-lcdc`, `m3-bg-scx` and their `-nocgb` twins; Mealybug's `_cgb_d` pictures the E gives; synthetic `sameboy_frames` sweeps of each register on the CGB-E | the pictures match and the sweeps show no differing frame |
| 8 | `HALT`, `STOP` and interrupts | M13 | AGE `halt/*`; Mooneye's timing tests on the CGB; daid `stop_instr`, `stop_instr_gbc_mode3`; `sameboy-compare` with an input script on phase 6's `STOP` ROMs | those pass |
| 9 | OAM DMA on a CGB | M10 | Mooneye `oam_dma/*` on the CGB; SameSuite `dma/` where it is OAM DMA; docboy `dma/`; a synthetic comparison of a CPU write during a DMA | those pass |
| 10 | HDMA and the general transfer, single speed | M10 | SameSuite `dma/gdma_addr_mask`, `hdma_lcd_off`, `hdma_mode0`, `gbc_dma_cont`; MagenTests `hblank_vram_dma`; a synthetic `sameboy-compare` ROM that starts each kind at every dot of a line | those pass; no divergence |
| 11 | The CGB's APU, single speed | M11 | Blargg `cgb_sound`, twelve singles and the combined ROM; SameSuite `apu/` on the E; `sameboy-compare audio` on the singles and on phase 8's synthetic `NR43`/`NR42` ROM run on the CGB-E | the 13 pass; no difference in the audio comparison |
| 12 | Double speed: the switch, the timer, the DMA | M8 | AGE `spsw-div`, `spsw-mode0`, `spsw-stop-prefetch`; daid `speed_switch_timing_div`, `_ly`, `_stat`; Blargg `interrupt_time`; a synthetic comparison that switches at every dot | those pass; the pause measured against Pan Docs' figure and recorded |
| 13 | Double speed: the PPU's side | M9 (second column), M7 | AGE's `-ds` ROMs; a synthetic sweep of each register in double speed | no differing frame |
| 14 | Double speed: HDMA and the APU | M10, M11 | SameSuite and docboy families in double speed; `sameboy-compare audio` on a synthetic ROM in double speed | no difference |
| 15 | The fast serial clock and two CGBs | M12, D14 | unit tests of the four rates; `sameboy-compare link` on synthetic pairs, one at each rate and one with the two consoles at different speeds | no divergence on either trace |
| 16 | The CGB-D | "Evidence", C against D and D against E | Mealybug `_cgb_d`; SameSuite `channel_1_sweep_restart_2`; each difference a test that turns red without it | those pass on the D and keep their verdict on the E |
| 17 | The CGB-C | "Evidence", ≤ C | AGE `cgbBC`; Mealybug `_cgb_c`; Gambatte `cgb04c` by family, several pull requests | each family passes or is analysed |
| 18 | The CGB-B, A and 0 | the extra length clock; `cgb0_boot.bin`; first the five points of "Before step 18" | SameSuite's `extra_length_clocking` ROMs of the four channels; Mooneye `boot_div-cgb0`; a unit test of what tells the A from the B and the 0 | those pass |
| 19 | The player | D16 | the headless mode's hashes against `gb-romtest`'s on CGB ROMs; unit tests of the colour curves; the borrowed border on a CGB | those pass, and the addendum's checklist on the maintainer's machine |
| 20 | Commercial ROMs, the demos and speed | topic 18, D15 | `sameboy-compare frames` on the local programs (D22); the bench's figures | no differing frame over the counts fixed here; the figures recorded |
| 21 | Closing | — | the dossier's review; every difference from SameBoy, one at a time; the held-out run; the budgets | the maintainer confirms |

The docboy and Gambatte families are spread over the steps their
mechanism belongs to as D20 and D21 say. Steps 16 to 18 can be
reordered or moved after step 20 without touching the others: the
CGB-E is whole at step 15.

## The gate

The gate is in `docs/ROADMAP.md`, phase 15, written from D17's steps and
from D18 to D29. `cgb-acid-hell` is not in it: it is held out (D25).

## The questions, as decided

Each question was put to the maintainer on a card of its own on
2026-12-15, with a recommendation; the maintainer chose the recommended
answer on all eleven. Each is recorded as a decision.

### D18. Cases with no mechanism stay out (maintainer; Q1)

SameBoy's `NR10` corruption table, its `NR43` glitch maps and the HDMA
collision do not enter the CGB models. One enters only when a
registered test turns red without it, and then behind `GB_HACKS` under
rule 8, with the maintainer's approval and its line in `docs/HACKS.md`.
The other choice, SameBoy's CGB-E tables as its fixed model from the
start, as phase 8 took the DMG's, was not taken. Left out, each is a
difference from SameBoy of kind (b), noted for the closing review. D12
is confirmed.

### D19. A DMG cartridge on a CGB with no boot ROM gets palette set `$00` (maintainer; Q2)

The colours of a DMG game on a CGB are the boot ROM's choice, from its
own table by title. The core holds no such table and reads no title
(rule 3): a CGB model started with no boot ROM gives palette set `$00`,
what the boot ROM gives a title it does not know, and the colours of
each game come only from running the real boot ROM. The table is not
rewritten in a library outside the core either, and a CGB model still
starts with no boot ROM. D9 is confirmed.

### D20. docboy's CGB ROMs: all of them, by family, on the native jobs (maintainer; Q3)

docboy's 7,934 CGB ROMs are fetched from its repository at the pinned
commit by `git fetch`, as SameBoy is fetched, instead of a SHA-256 per
file. Each step of D17 registers the families of its mechanism, after a
first run on SameBoy's CGB-E, with the failures SameBoy shares read
before they are counted as gb-c's. They run on the native CI jobs only,
not under QEMU: 4,245 of them are double speed ROMs, the QEMU jobs are
already the slow ones, and byte order and data model are covered by
the rest of the suite. Three families are held out (D25).

### D21. Gambatte's `cgb04c` results are the CGB-C's, at step 17 (maintainer; Q4)

The 3,154 results are registered on the CGB-C when that model exists,
by family, as step 17's gate. Until then their rows in the ROM report
stay `missing`. They are not run on the CGB-E as a criterion: a failure
there would mix a difference of revision with a fault. That the unit
is a CGB-C is c-sp's reading and has not been checked against gbhwdb
(inferred).

### D22. The local programs (maintainer; Q5)

Super Mario Bros. Deluxe is in the gate, with an input script that
reaches play, compared with SameBoy's CGB-E on the picture
(`sameboy-compare frames`) and on the sound (`sameboy-compare audio`).
Prehistorik Man in compatibility mode, Demotronic and one video of each
GBVideoPlayer are held out, on the picture only. All on the CGB-E;
local, `skipped` in CI and checked on the maintainer's machine. The
frame counts are fixed in step 20 after measuring.

### D23. The CGB's state in a file of its own (maintainer; Q6)

`state.c` is at 579 of 600 and does not grow. The CGB's blocks are
serialised in a file of their own, `src/core/state_cgb.c`, with a
strict row of its own in `AGENTS.md`, as the Super Game Boy library's
state has (`phase-13.md`, D33). A DMG family model's state keeps its
bytes, its format version and its committed digests. The row's figure,
300 lines, is this dossier's estimate and is confirmed with D13 when
step 3 starts. Raising `state.c`'s row and a redesign of the
serialiser were not taken.

### D24. `cgb.c` has a strict row of 400 lines (maintainer; Q7)

The new unit `src/core/cgb.c` with its header (the banks, `KEY0`,
`KEY1`, the small registers and the speed switch; D8) has a row of 400
lines, strict. The palettes count with the PPU and HDMA with `dma.c`,
in their rows. The bus stays at 1,000. The 400 comes from an estimate
of about 300 lines read off SameBoy's code, not from a measurement.

### D25. The held-out list (maintainer; Q8)

- `cgb-acid-hell`.
- wilbertpol's `-C` tests.
- Three docboy families, named in step 1 after the first run on
  SameBoy and shown to the maintainer before they are fixed:
  `apu/ch4` (69 ROMs), `double_speed/hdma` (50) and
  `double_speed/timers` (76), the maintainer's choice of 2026-12-15
  ("Step 1 as built, third part").
- D22's demos: Prehistorik Man, Demotronic and one video of each
  GBVideoPlayer.
- The state round trip on a ROM outside the gate's list.

They are not debugged while the phase is developed and are run in step
21 (`AGENTS.md`, rule 5).

### D26. The speed target (maintainer; Q9)

On the maintainer's machine, with phase 14's bench: one CGB core in
double speed above 10x real time, and two linked CGBs in double speed
above 5x each, the bar phase 14 set for two DMGs. It is first measured
in step 12, as soon as double speed exists, not only in step 20. Today
one DMG core runs at 24.9x to 34.5x and two linked at 10.0x to 13.8x
(`phase-14.md`, "Speed"); that double speed leaves room over the bar
is a rough count, not a measurement.

### D27. Colour correction: SameBoy's modes and its default (maintainer; Q10)

The player's "Colour correction" setting has SameBoy's seven modes
(`GB_color_correction_mode_t`, `Core/display.h:86-92`): disabled,
correct curves, modern balanced, modern boost contrast, reduce
contrast, low contrast and modern accurate. It starts on modern
balanced, as SameBoy's SDL frontend does (`SDL/configuration.c:41`).
The curves are rewritten in standard C in the player, never in the
core: the core hands over 15-bit colours and the benches compare those
(D10).

### D28. "Automatic" under "Model" (maintainer; Q10)

(What it picks was changed on 2026-12-26: `phase-16.md`, the addendum of D7,
A8.)

The player's "Model" entry gains "Automatic": when a ROM is loaded the
player reads the header's CGB flag and starts the CGB-E for a game
that asks for colour, and the DMG family model the user chose
otherwise. A fixed model in the setting always wins, so a dual game
can still be played on a DMG. It is the frontend's choice at load
time, as picking the console a cartridge goes into; the core never
guesses its model (`phase-12.md`, D23). Its details are in the
player's addendum (D16).

### D29. The order of D17 stands (maintainer; Q11)

The CGB-E whole in steps 1 to 15, then the CGB-D, the CGB-C and the
CGB-B, A and 0 (16 to 18), the player (19), the commercial ROMs, the
demos and speed (20) and the closing (21). The revisions stay in this
phase and before the commercial ROMs, since Gambatte's 3,154 results
may show faults before the games are called good.

## Step 1 as built, first part: the bench

The first step (D17) is split in parts, each a pull request: the bench
first, then the lists of c-sp's and the other suites' ROMs (D11), then
docboy's (D20). This is the bench. Nothing in `src/core` changes.

**The models' names.** `gb_model` declares `GB_MODEL_CGB_E` (8), `_D`
(9), `_C` (10), `_B` (11) and `_0` (12), with `GB_MODEL_CGB_A` equal to
`GB_MODEL_CGB_B` (D3), and `gb_init()` still refuses all of them: its
clock rate table has no row for them, so the refusal needed no code
(`tests/unit/test_core.c`). The tools take `--model cgb-0`, `cgb-a`
(the B), `cgb-b`, `cgb-c`, `cgb-d` and `cgb-e` and report the refusal
with the words every pending test passes on (`tests/roms/models.cmake`,
`GB_ROM_PENDING_MODELS`), as phases 12 and 13 started. There is no
plain `cgb`: a list names the revision its reference was taken on.

**The boot ROMs.** `cgb0_boot.bin`, `cgb_boot.bin` and `cgbE_boot.bin`
are sources of `tests/roms/bootroms.cmake` with the SHA-256 of
"Evidence", fetched from the pinned source and its archived copy; the
CGB-B, C and D share `cgb_boot.bin`. A CGB boot ROM with another
SHA-256 is refused and not kept (`tests/cmake/test_gb_rom_source.cmake`).

**Colours (D10).** A CGB's frame is 15-bit colours, red in the low five
bits, as the core will hand them over in `gb_pixel`.

- `gb-romtest --colours replicate` (`COLOURS replicate` in a list, in
  place of `PALETTE`) reads a reference back through
  `(X << 3) | (X >> 2)`: a pixel whose channels that rule cannot give
  is a configuration error that names the pixel, never a fail, and a
  pixel the core did not write never matches. The rule is the one
  cgb-acid2's and Mealybug's READMEs and c-sp v7.0's how-tos for
  Blargg, AGE, cgb-acid-hell, Mealybug and wilbertpol state. Gambatte's
  pictures use another, which enters with step 17 as a second rule
  name.
- The model says which of the two a picture is: `--colours` needs a CGB
  model and `--palette` any other, in the tool and in `gb_rom_test()`,
  each refusal with a self-test. Without it a black reference read as
  colours passed a DMG's all-white screen, shade 0 being colour 0 (the
  review of the bench's pull request). The empty core takes the CGB-E
  beside the DMG-B so the self-tests have a console of each kind.
- `sameboy-compare frames` on a CGB model runs SameBoy with
  `GB_COLOR_CORRECTION_DISABLED`, whose `scale_channel()` is the same
  rule (`Core/display.c:334-365`), and takes each pixel back to 15
  bits; a pixel that is not a widened colour stops the run. Its light
  temperature stays at its default, 0, which leaves the channels alone
  (`Core/display.c:466-469`). `test_sameboy_colours` holds SameBoy's
  CGB-E to that through its boot ROM's animation.

**Pending comparisons** (`tests/sameboy-compare/cgb.cmake`): the boot
ROM from `$0000` with a zero and a non-zero header checksum and Blargg
`cpu_instrs`, each on the CGB-E and each passing only on the refusal
until step 3. The first comparison of pictures, `cgb-acid2`'s, is
registered with the list that fetches that ROM.

**Noted for later steps.** `GB_PIXEL_LCD_OFF` is 4, which is also the
15-bit colour with red at level 4: step 4 must give the CGB's frame a
marker outside the 15 bits before a picture is compared. The core's
boot ROM buffer and `test_power_on_ram` hold 256 bytes; D9 grows the
buffer in step 3. SameBoy shows a CGB's screen white, `$7FFF`, while the
LCD is off and while the PPU is stopped in `STOP`, where gb-c's frame
holds `GB_PIXEL_LCD_OFF`: a difference of kind (a), the marker being
gb-c's own, which the same step 4 turns into white on the comparison's
side. `tools/sameboy-compare link` compares its pictures as shades, so
it refuses `--frames` on a CGB model (`sameboy_link_refuses_cgb_pictures`)
until step 15 compares two linked CGBs' pictures as colours.

## Step 1 as built, second part: the lists

D11 was confirmed as proposed by the maintainer on 2026-12-15. Its
table is registered in `tests/roms/cgb.cmake`, but for docboy's ROMs
(the third part), Gambatte's (step 17) and MagenTests' (below): 825
gate tests on the five models, each pending on the core's refusal of
its model, and `cgb-acid-hell` held out (D25). Mooneye's tests with
no suffix and AGE's and SameSuite's ROMs that already ran on a DMG take
their CGB models where they were listed (`mooneye.cmake`, `age.cmake`,
`same-suite.cmake`). `sameboy_frames_cgb-acid2@cgb-e` joins the pending
comparisons.

Every CGB picture the lists name (67: the acid tests', Blargg's,
Mooneye's `sprite_priority-cgb.png`, AGE's eight, Mealybug's 47 and
daid's six) reads back through the `replicate` rule with no pixel
refused (measured with `gb-romtest`), daid's among them, whose rule the
shootout does not state.

Two rows of D11 depend on what SameBoy gives: AGE "on the D where
SameBoy's D passes" and Mealybug's `_cgb_d` pictures "on the E where
SameBoy's E gives the D's picture". Both were measured with a throwaway
harness on SameBoy `ea667ad7`, each model from its own boot ROM
(`cgb_boot.bin` for the D, `cgbE_boot.bin` for the E), the registers
read at `LD B,B` and the picture two frames later, with no colour
correction:

- AGE's ROMs judged by their registers: SameBoy's D and E agree on
  every one. Of those named for the E (`cgbE`, `ncmE`, `cgbBCE`,
  `ncmBCE`, the `dmgC-cgbBCE` ones among them), both pass 25 and both
  fail three: `lcd-align-ly-cgbE`, `spsw-tima-cgbE` and
  `spsw-ch2-lc-delay-cgbBCE` (topic 16).
- AGE's pictures of the E, pixels off on the D and on the E:
  `m3-bg-bgp-ncmE`, `m3-bg-lcdc-ds-cgbBCE` and the three `m3-bg-scx`
  ones 0 and 0; `m3-bg-lcdc-cgbBCE` and `m3-bg-lcdc-nocgb-ncmBCE` 768
  and 512, so SameBoy's E does not give those two either.
- Mealybug's 20 `_cgb_d` pictures, pixels off on the D and on the E: 0
  and 0 on 16; `m3_lcdc_obj_size_change_scx` 15 and 15;
  `m3_lcdc_tile_sel_change` 520 and 8; `m3_lcdc_tile_sel_win_change`
  260 and 8; `m3_wx_4_change_sprites` 10 and 10.

So 30 AGE tests are registered on the CGB-D too, every ROM and picture
of the E but those five, and 16 of Mealybug's `_cgb_d` pictures on the
CGB-E, from the E's boot ROM. The five and the four stay on the models
their names give, for the steps of their mechanisms to read.

MagenTests are in D11's table and are not registered in this step, a
deferral the maintainer confirmed on 2026-12-15: the release ships
no reference picture, only three in its README that the bench must
convert by a written rule, and two ROMs have prose alone (topic 17),
so their source and each rule are settled with the steps of their
mechanisms: `key0_lock_after_boot` with step 5, the picture ROMs with
step 4 and `hblank_vram_dma` with step 10.

SameSuite's ROMs with no suffix run on the D and E, as D11 says. One of
them, `apu/channel_1/channel_1_sweep_restart_2`, SameBoy's D fails
("Evidence: the tests run on SameBoy at every revision"), and its
hardware reference is the E's (c-sp: "only work on CPU CGB E"). It is
registered on the D by D11's rule and the gate's CGB-D criterion names
it; if step 16 makes it pass on the D, that is a difference from
SameBoy of kind (b), unless a reference taken on a D turns up.

daid's three DMG cartridges (`ppu_scanline_bgp.gb`, `stop_instr.gb`,
`stop_instr_gbc_mode3.gb`) start with no boot ROM, as the shootout's
runtime counts, though their pictures carry the boot ROM's
compatibility colours: they lean on D19's palette set `$00` being what
the boot ROM picks for them, which step 5 checks (D9). SameBoy's CGB-E
from `cgbE_boot.bin` gives the three pictures (the reviewer's run);
`stop_instr.gbc.png` is all black, so it pins little.

The budgets are the DMG's, with 600 frames where a boot ROM runs first,
and are measured against SameBoy by the step of each mechanism. Whether
a ROM starts from its boot ROM follows the DMG's lists: the pictures of
AGE and Mealybug, `dmg-acid2` and `sprite_priority` (a DMG cartridge's
colours are the boot ROM's choice), the APU ROMs, and the post-boot
tests both ways.

The ROM reports drop `missing` from the 262 rows a test now runs; no
row is added or moved, and the totals are unchanged. Rows left as they
were, for the maintainer to place (placed at the closing: "Step 21: the
report rows"):

- SameSuite's 17 rows of ROMs with no suffix on the CGB-C, where D11
  registers them on the D and E alone.
- Mealybug's rows of ROMs with no CGB picture:
  `m3_lcdc_win_en_change_multiple_wx` on the CGB-C and the CGB-D,
  `m3_wx_4_change`, `m3_wx_5_change` and `m3_wx_6_change` on the CGB-D,
  and `mbc/mbc3_rtc` on the CGB-C.
- The rows of suites D11 does not name: Ashiepaws' on the CGB-D,
  little-things-gb, mbc3-tester, rtc3test and nitro2k01's on the CGB.
- MagenTests' rows, deferred as said above.

### Step 1 as built, third part: docboy's CGB ROMs

**The source (D20).** `gb_rom_source()` takes a third kind, a git
repository at a pinned commit (`COMMIT`, with the directories the tests
use as `PATHS`), fetched as SameBoy's sources are: by the full hash,
so git checks every object against it, partial and sparse, so only the
listed directories' files are downloaded. `gb_rom_source_pins_commit`
tests it against a local repository: the pinned tree and not the tip,
nothing of a directory left out, new `PATHS` fetched again, a
directory the commit lacks fatal. `tests/roms/docboy-cgb.cmake`
declares docboy's at `63fba7b`, on native builds only, with the
directories of the families registered so far: each step adds its own.

**The first run on SameBoy.** docboy's `tests/config/cgb.json` lists
6,102 ROMs under `docboy/` judged by the result byte at `$FFF0`, once
its 642 disabled entries, the 18 with inputs and the 118 judged by a
picture are set apart. A throwaway program, not the bench, ran them on
SameBoy's CGB-E (`ea667ad7`) from `cgbE_boot.bin`, each for at most
1,424 frames; four of `double_speed/ppu` gave no result:

| Family | Pass | Fail | Timeout |
|---|---:|---:|---:|
| `apu/ch1` | 1,113 | 21 | 0 |
| `apu/ch2` | 26 | 0 | 0 |
| `apu/ch3` | 109 | 0 | 0 |
| `apu/ch4` | 69 | 0 | 0 |
| `banks` | 2 | 0 | 0 |
| `boot` | 65 | 3 | 0 |
| `dma` | 41 | 0 | 0 |
| `double_speed/apu` | 2,525 | 245 | 0 |
| `double_speed/core` | 8 | 0 | 0 |
| `double_speed/dma` | 9 | 5 | 0 |
| `double_speed/hdma` | 46 | 4 | 0 |
| `double_speed/interactive` | 51 | 11 | 0 |
| `double_speed/interrupts` | 232 | 14 | 0 |
| `double_speed/ppu` | 352 | 1 | 0 |
| `double_speed/serial` | 4 | 0 | 0 |
| `double_speed/timers` | 70 | 6 | 0 |
| `hdma` | 506 | 134 | 0 |
| `interrupts` | 27 | 0 | 0 |
| `ir` | 0 | 1 | 0 |
| `mbc/mbc7` | 12 | 0 | 5 |
| `memory` | 20 | 13 | 0 |
| `mode` | 6 | 0 | 0 |
| `oam_bug` | 5 | 0 | 0 |
| `ppu` | 279 | 36 | 0 |
| `serial` | 17 | 0 | 0 |
| `stat_write_bug` | 1 | 0 | 0 |
| `undocumented` | 4 | 0 | 0 |
| Total | 5,599 | 494 | 5 |

The families with most failures are `double_speed/apu` (245 of 2,770)
and `hdma` (134 of 640). On part of the double speed ROMs SameBoy
reports an "odd mode" of the PPU or of the APU, the half-dot offset it
does not model (`sm83_cpu.c:412-420`, read above); how many ROMs do it
was not counted. docboy runs its ROMs with no boot ROM, and they are
registered so; this run went through the boot ROM, so each step
measures its families again with the bench before a failure is read as
shared with SameBoy (D20).

**The held-out families (D25).** Shown this table, the maintainer chose
`apu/ch4`, `double_speed/hdma` and `double_speed/timers` (2026-12-15):
three different mechanisms (the noise channel, HDMA in double speed
and the timer in double speed), 195 ROMs of which SameBoy passes 185,
about 3% of the suite, so the rest guides the steps. They are
registered `held-out` on the CGB-E, disabled until the phase closes.
The other families enter as gate tests with the step of their
mechanism.

The ten SameBoy fails, through the boot ROM, are
`double_speed_hdma_remaining_length_{a,b}_scx{1,3}_round2` (4),
`speed_switch_to_double_timers_tima_262khz_round{2,2b,6}`,
`speed_switch_to_double_timers_tima_262khz_tma_reload_round{4,8}` and
`speed_switch_to_single_timers_tima_262khz_round2`. At the closing the
three families are measured again on SameBoy with no boot ROM, as the
tests run, before a failure of gb-c is read as shared.

`double_speed/timers` holds the four
`speed_switch_to_double_duration_div_{a,b}_round{1,2}` ROMs, which time
the switch's pause against `DIV`, where SameBoy and Pan Docs differ
(M8). So step 12 measures the pause without them: with AGE's `spsw-*`,
daid's ROMs and docboy's families outside the held-out list.

## Step 2 as built: the half clock

D6 confirmed by the maintainer as proposed (2026-12-15). A `refactor:`
with no CGB code and no change of behaviour.

**The units** (`src/core/bus.h`):

- `gb->ticks`, what the bus owes the PPU (`ppu_owed`), the tick the PPU
  has run to, the external bus's last drive and its hold (12 ticks, now
  SameBoy's own figure, `memory.c:805-818`), and the joypad's selection
  delays (48, 24 and the MGB's, now SameBoy's own figures,
  `memory.c:1605-1616`) are in ticks of 8,388,608 Hz, as everything
  after `cycles <<= 1` in `GB_advance_cycles()` is (`timing.c:518-561`).
- Where an access lands inside its M-cycle, and what the OAM DMA is
  owed (`dma_owed`, `dma_due`, `dma_paid`), are in the CPU's T-cycles,
  as SameBoy's `pending_cycles` and `dma_cycles` are. `GB_TICKS_PER_T`
  is 2, single speed's; step 12 makes it the speed's.
- The timer and the serial port step once per M-cycle, as before.
- The PPU is handed ticks and runs dots (`GB_TICKS_PER_CLOCK`); inside
  it nothing changes. The APU keeps its 2 MiHz cycles.
- `include/gb/gb.h` keeps clocks: `gb_clock_count()`, what `gb_step()`
  and `gb_run_frame()` return and the callbacks' clocks are ticks / 2.

**Two differences from SameBoy**, both of kind (a), internal accounting
that nothing outside can see:

1. The cartridge's own clock still counts clocks (`cart.h`), where
   SameBoy's `rtc_run()` counts ticks: it runs on real time, a clock is
   2 ticks at either speed, and the bus keeps a half clock for its next
   run (`gb_bus_run_cart()`).
2. A save state holds its times in clocks, the ticks halved
   (`state.c`, `clk()`), so that the DMG family's states keep their
   bytes, their version and their committed digests (D13). A state is
   taken between two instructions. An M-cycle is 4 ticks in double
   speed, 2 clocks, so the count is whole there too, unless the speed
   switch's pause is an odd number of ticks: step 12 measures it, and
   an odd tick, if there is one, goes in the CGB's block (D23).
   The joypad's delay is not a time since the reset and can be left
   odd without it: in double speed a write that lands one T-cycle
   early (`lands_early()`) cuts the stretch at an odd tick, and the
   delay it is taken from stays odd at the instruction's end. Step 12
   keeps that tick in the CGB's block too, or refuses it.

**For step 12** (the independent review of this step): `GB_TICKS_PER_T`
and `GB_TICKS_PER_CLOCK` are both 2, so no test of today tells one from
the other in `run_stretch()`, `run_owed()`, `run_now()`,
`m_cycle_rest()` and the PPU's `dma_sync()`. Step 12 starts with a test
that fails if any of the five uses the wrong one. The APU's
`gb_apu_count()` still takes an M-cycle as 4 clocks, which step 14
reviews.

**The measurement D17 asked for**, and it does not say what M2
inferred. A throwaway harness linked SameBoy (`ea667ad7`) as a CGB-E,
ran `cgbE_boot.bin` to `$0100` with the LCD on, set `cgb_double_speed`
and called `GB_advance_cycles(gb, 1)`, one tick at a time, for 160
lines, watching `display_state`, `cycles_for_line`, `STAT` and `LY`:

| Ticks | Changes on the first tick of a dot | On the second |
|---|---|---|
| in pairs from a dot's edge | 1,794 | 288 |
| after one tick more at the start | 288 | 1,794 |

SameBoy's PPU does change on an odd tick, and not always on the same
side. `GB_SLEEP` returns while `display_cycles <= 0` and each sleep
takes 2 per dot (`timing.h:25-32`), so a wait ends on the first tick
that makes the count positive, the first tick past the dot's edge: the
1,794. `GB_BATCHPOINT` returns while `display_cycles < cycles * 2`
(`timing.h:34-40`), so a batched stretch waits for the dot's second
tick: the 288, two per visible line, the ends of mode 2's and mode 3's
batched stretches (`display_state` 5 to 8, and 3 to 4). After a lone
tick the count is odd and the two kinds of edge sit one tick apart.

In single speed ticks come in pairs and both rules give the same dot,
which is why this step changes nothing. So step 2 only changes the
unit: `gb_ppu_advance()` divides by 2. Step 13 gives the PPU a signed
count of ticks, as SameBoy's `display_cycles`, with its tests in double
speed; a remainder kept and rounded one way, which D6 first proposed,
would be wrong for one of the two kinds.

**Budgets after the step:** `state.c` 598 of 600, which leaves it no
room, as D23 foresaw; the bus 860 of 1,000; the joypad 248 of 250.

## Step 3 as built: the model, the memory and the small registers

D5, D7, D8 and D9 confirmed by the maintainer as proposed (2026-12-16):
`gb_is_cgb()` now and the early family's predicate with steps 16 and 17;
`cgb_mode` a byte written by `KEY0` while the boot ROM is mapped, or by
the header's CGB flag without one; VRAM and WRAM grown in `core.h` for
every model; a 2,304-byte boot ROM and SameBoy's post-boot dumps already
in this step. The new `src/core/state.h`, which `state.c` and
`state_cgb.c` share, counts in `state_cgb.c`'s row (maintainer,
2026-12-16).

**What the step builds.** `gb_init()` runs `GB_MODEL_CGB_E`; the other
four still answer `GB_ERR_UNSUPPORTED`. `src/core/cgb.c` holds the three
predicates' state and the small registers (`KEY0`, `KEY1` bit 0, `VBK`,
`SVBK`, `RP`, `OPRI`, `$FF72`-`$FF75`); `BGPI` and `OBPI` live in the
PPU, `PCM12` and `PCM34` in the APU. The bus picks the banks
(`gb_vram_index()`, `gb_wram_index()`) and maps the CGB's boot ROM at
`$0000`-`$00FF` and `$0200`-`$08FF`. On the CGB-E, `$FEA0`-`$FEFF`
reads the address's high nibble in both halves and keeps no write
(`memory.c:520-528`, `:1350-1356`). The OAM corruption bug does nothing
on a CGB (M1; `memory.c:95`, `:198`). Every register's read and write is
SameBoy's, each with its line in `cgb.c`, and a unit test per register
and predicate (`tests/unit/test_cgb.c`).

**Power-on and the handoff.** The power-on RAM is SameBoy's CGB-E's:
the whole 32 KiB of WRAM then HRAM drawn plainly from the seed, OAM
cleared (`reset_ram()`, `gb.c:1454-1520`), every bank compared by
`sameboy_power_on_ram@cgb-e`. Without a boot ROM, `gb_reset()` hands
over SameBoy's state after `cgbE_boot.bin` at `$0100`, read off two
committed dumps, `post-boot-cgbe-dmg.txt` (a DMG cartridge, flag `$00`)
and `post-boot-cgbe-cgb.txt` (flag `$80`), which `test_post_boot` holds
`gb_reset()` to, CGB registers included:

| | DMG path (flag bit 7 clear) | CGB path (flag bit 7 set) |
|---|---|---|
| A F B C D E H L | `11 80 00 00 00 08 00 7C` | `11 80 00 00 FF 56 00 0D` |
| System counter | `$267C` | `$1EA0` |
| PPU | line 148, dot 359 | line 144, dot 171 |
| `KEY0`, `OPRI`, `SVBK` | `$04`, 1, `$F8` | `$80`, 0, `$F8` |
| `BGPI`, `OBPI` | `$88`, `$90` | `$C0`, `$81` |
| JOYP's select lines | both high | as the DMG's |

The PPU's place comes from SameBoy's `display_state` 13 and its
`display_cycles` (dots left: `-display_cycles / 2 + 1`), checked on the
DMG-B's dump first. On the DMG path B holds the sum of the title bytes
`$0134`-`$0143` when the licensee is Nintendo's (`$01`, or `$33` with
`"01"`), the sum the boot ROM looks the palette up with, and HL is
`$991A` when that sum is `$43` or `$58`, the boot ROM's own branch on B
(Pan Docs, "Power Up Sequence", footnote "cgbdmg_hl"); measured on
SameBoy with each licensee and with titles retuned to sums `$43`, `$58`
and `$44`, and unit tests (`test_post_boot`).

The handoff follows the boot ROM's path, the flag's bit 7, which `KEY0`
keeps (`gb_cgb_boot_path()`), not the mode: a flag of `$84` or `$88`
takes the CGB path and then leaves CGB mode as the boot ROM writes it
to `KEY0`. Measured on SameBoy, licensee `$00`: the CGB path's
registers, counter, line, `JOYP`, `BGPI`, `OBPI`, `OPRI` (reads `$FE`,
objects by OAM index) and APU counters, while the registers CGB mode
gates read `$FF` (`KEY1`, `RP`, `SVBK`, `$FF74`); a unit test reads
every register of `$FF00`-`$FF0F`, `$FF40`-`$FF4F` and `$FF60`-`$FF7F`
against that dump (`test_cgb`, `flag_84`). Found by the review of PR
#263, with the HL branch.

**One difference from SameBoy, of kind (b).** The boot ROM's time to
the handoff depends on the header: with the licensee bytes (`$33` and
`"ZZ"`, Mooneye's, hands over 4 clocks before the synthetic ROM's `$00`;
`$33` and `"02"` 32 after), and, with Nintendo's licensee, on the title,
since the boot ROM searches its table of titles (4,360 clocks later for
a title it does not find, more for one it does). `gb_reset()` hands
over at the synthetic ROM's time for every header, so a ROM that reads
`DIV` or the PPU's place right after `$0100` sees what SameBoy and the
hardware show only for that header: Mooneye's `boot_div-cgbABCDE` reads
`DIV` one count off and stays pending. Step 5, the boot ROM's path,
decides how far to follow it; the licensee's branches are a few
comparisons, while the title's search is the boot ROM's own table,
which D19 keeps out of the core. With the boot ROM the time is the
boot ROM's and nothing differs.

**The tests.** `cgb-e` left `GB_ROM_PENDING_MODELS`: of the CGB-E's 241
gate tests (labels `model-cgb-e`, held-out excluded), 129 pass,
Mooneye's `unused_hwio-C` and `boot_regs-cgb`, with and without the
boot ROM, among them. The other 108 are named in `tests/roms/pending.cmake` by the step
of their mechanism, each checked to fail on a verdict or a timeout, not
a crash: the picture (steps 4 and 7), the boot ROM's path (5), the
line (6), `STOP` (8), HDMA (10), the APU (11), double speed (12 to 14).
The three SameBoy comparisons of `cgb.cmake` that wait for a later step
are held to the first difference they report now: the boot ROM from
`$0000` diverges where it starts a general transfer (`HDMA5`, steps 5
and 10), and `cpu_instrs` at its speed switch (step 12). `cgb-acid2`'s
frame comparison is disabled until step 4: its first frame, the LCD
off, already differs (SameBoy draws white, gb-c `GB_PIXEL_LCD_OFF`), and
the tool stops at the first differing frame, so holding it there would
say nothing of the picture.

**Left for step 9.** The CPU's conflicts with an OAM DMA keep the DMG's
rule: on a CGB, WRAM has a bus of its own (`bus_for_addr()`,
`memory.c:15-27`, and `is_addr_in_dma_use()`, `:253-269`), so a CPU
fetch from ROM during a DMA from WRAM reads ROM there and the DMA's
byte here. The unit test of a DMA's banked source runs the DMA alone
for that reason (M10).

**The state** (D13, D23). A CGB model's state adds, after every other
block, the system registers, the palette indexes, VRAM bank 1 and WRAM
banks 2 to 7 (`state_cgb.c`); a load refuses a bank `VBK` or `SVBK`
cannot pick, a mode byte that is not `KEY0`'s, and a state of another
model (`test_state`, which stores and flips every field on the CGB-E
too). The DMG family's states keep
their bytes and digests; a load of one gives the core the fixed
registers every DMG family model has (WRAM bank 1, VRAM bank 0, objects
by X), whatever the core held before. gb-romtest's round trips on the
CGB come with the gate's own list.

**Budgets after the step:** `cgb.c` and `cgb.h` 246 of 400; `state_cgb.c`
and `state.h` 92 of 300; `state.c` 595 of 600; the bus 919 of 1,000;
the joypad 250 of 250; the OAM corruption bug 292 of 400.

## Step 4 as built: the palettes and the picture in CGB mode

Three questions settled by the maintainer before the code (2026-12-16):
a CGB's frame with the LCD off is white, `$7FFF`, as SameBoy's
(`display.c:221-229`), with no marker of gb-c's own (Q1); both palette
memories start as SameBoy's, drawn from the power-on seed after the RAM
and the boot ROM's writes read off its dumps (Q2); and the CGB's fetch of
a line's objects with `LCDC.1` clear enters in this step, with a unit
test of mode 3's length (Q3).

**What the step builds.** The 64-byte background and object palette
memories live in the PPU beside `BGPI` and `OBPI`, behind `BCPD` and
`OCPD`: a write stores at the index's bits 5-0 and, with bit 7 set,
moves the index on, the carry running into bit 6 and bit 7 set again;
a read does not move it (`memory.c:1680-1695`). In compatibility mode,
once the boot ROM is unmapped, both ports read `$FF` and drop writes
(`memory.c:701-702`, `:1674-1678`). Blocking during mode 3 is step 6's.
The fetcher reads a map entry's attributes from VRAM bank 1 with its tile
number: palette, the tile's bank, X and Y flip and priority (Pan Docs,
"BG Map Attributes"), on the batched lines too (`plane_pixel()`). An
object in CGB mode takes one of eight palettes and its tile's bank from
OAM byte 3, and the DMG palette bit is ignored. Objects are mixed by OAM
index unless `OPRI` asks for X, as the boot ROM sets it in
compatibility mode (`fifo_overlay_object_row`, `display.c:125-145`,
`:2021`). The pixel's priority is the tile's bit 7 or the object's;
`LCDC.0` clear puts objects on top in CGB mode, the background still
drawn, and in compatibility mode turns the background to colour 0
(`render_pixel_if_possible`, `display.c:678-790`); compatibility colours
go through `BGP`, `OBP0` and `OBP1` into palettes 0 and 1. A CGB fetches
the line's objects whatever `LCDC.1` says (`display.c:662`, `:1953`), so
they cost mode 3 the same dots. The window's DMG cases leave the CGB as
SameBoy has them: no one-pixel push, a start at WX 166, no `WX + 6`
start or desync, no extra dot at WX 0 with `SCX % 8`, no WX 166 count or
next-line start (`display.c:1086`, `:1486`, `:1896-1934`, `:2080`).

**Power-on and the handoff.** The palettes are drawn after the RAM, as
SameBoy's CGB-E: 96 draws for the extra OAM it keeps, which gb-c
discards, then 64 pairs of a background byte and an object byte
(`reset_ram()`, `gb.c:1624-1636`), compared by
`sameboy_power_on_ram@cgb-e`. Without a boot ROM, `gb_reset()` writes
what `cgbE_boot.bin` leaves, read off SameBoy at `$0100` and now in both
dumps: all 32 background colours white; on the CGB path one `$00` in
`OCPD`'s first byte; on the DMG path palette set `$00` over background
palette 0 and object palettes 0 and 1 (D19). The other object bytes keep
their power-on values.

**The tests.** `tests/unit/test_cgb_ppu.c`: the ports, the dead ports,
the attributes (batched and through the fetcher), the objects' palette
and bank, both priorities and `LCDC.0`, the OAM order against `OPRI`,
the objects' cost with `LCDC.1` clear (the CGB against the DMG-B), the
white frame, and compatibility mode's mixing through `BGP`, its
`LCDC.0` and its object bank (review of PR #264, B1). Each was checked to turn red when its mechanism is
removed. Five pending tests now pass: `cgb-acid2`; Mooneye's
`sprite_priority`; Mealybug's `m3_obp0_change` on the E; Mooneye's
`boot_hwio-C` with the boot ROM; SameSuite's `blocking_bgpi_increase`,
which needs no blocking and stays a gate test of step 6.
`sameboy_frames_cgb-acid2` shows no difference in 450 frames, the boot
ROM's included. The synthetic ROMs gained "cgb-" variants
(`tools/sameboy-compare/ppu_rom.c`): the header's flag `$80`, both
palette memories, three tiles of bank 1 and both maps' attributes in
rhythms of their own, objects with CGB palettes and banks. Two judge
the picture alone, since CGB mode ignores the `OBP1` they write mid-line:
`cgb-objects-obp1`, `cgb-objects-obp1-lcdc0` (the new
`objects-obp1-lcdc0`, `LCDC.0` clear) and `cgb-window-wx-static` (the
new `window-wx-static`: WX 0-167, SCX 0), no difference in 1,700
frames.
The other sixteen write a register in mode 3, or start the window at
WX 0 with `SCX % 8 > 0`, where SameBoy shows the fetcher's last
attributes in the first pixels: step 7's cases, each held to the first
difference it shows now (`tests/sameboy-compare/cgb.cmake`).

**`OPRI` by X** is reached in CGB mode only while the boot ROM is
mapped, so the frames cannot show it after the handoff; the unit test
sets it directly, and compatibility mode's frames come with step 5,
where the DMG ROMs on the CGB-E first differ inside the boot ROM.

**The window's CGB guards.** Three of them are reached only when WX or
WY changes inside a line: the DMG's start at `WX + 6`, which needs the
`WX + 7` match to have been missed, and the pixel inserted at `WX + 7`
after the window has started, both step 7's sweeps; the third, the
DMG's `window_y` step at WX 166 with no start, is equivalent on the CGB,
which starts the window there (`display.c:1929-1931`) and steps the
counter that way (review of PR #264, S1). `cgb-window-wx-static`
checks every static start.

**Differences from SameBoy.** One was noted open for step 8, `STOP`
with the LCD on, and step 8 settled it with no difference: SameBoy
blocks a CGB's palettes in `STOP` too (`enter_stop_mode`,
`sm83_cpu.c:356-367`; "Step 8 as built"). The note of step 1 on `GB_PIXEL_LCD_OFF` is settled: the core
hands a CGB white, so the marker never meets the colour `$0004`.

**The state's size.** A CGB state grows by 141 bytes while the format
version stays 1: a state of step 3's is refused by its size, and no CGB
state digest is committed yet, so no version is needed until one is.

**Left for later steps.** Palette blocking in mode 3 and the WX 166
interrupt glitch (step 6); the CGB's write landings and the fetcher's
CGB cases, the stale attributes at WX 0 among them (step 7); the picture
in `STOP` (step 8); compatibility mode's palettes through the boot ROM,
and `dmg-acid2` on the CGB (step 5); the OAM DMA's conflict with the
fetcher, which keeps SameBoy's DMG branch and now ORs the source into an
address of bank 1, where SameBoy's CGB branch takes the CPU's `VBK` bank
(`display.c:838-856`; step 9).

**For step 7: WX 0 and the DMG's extra dot.** With the DMG's extra dot
at WX 0 with `SCX % 8` given to the CGB too (dropping `!cgb` in
`window_check`), Mealybug's `m3_window_timing_wx_0` passes on the CGB-E
against its `_cgb_d` picture; with SameBoy's rule, as built, 126 pixels
differ. Either SameBoy fails that ROM on the CGB too, or the extra dot
stands in for a fetcher mechanism gb-c lacks, most likely SameBoy's map
X minus one on a CGB outside object fetches (`display.c:940`), which
`FETCH_MAP_ADDR` does not have, or the CGB-D's cached `fetcher_y`
(`:944-947`). The ROM is not made to pass by dropping `!cgb`: step 7
runs it on SameBoy first (review of PR #264, S2).

**Budgets after the step:** the PPU 2,255 of 4,000; `state_cgb.c` and
`state.h` 120 of 300; the bus 923 of 1,000; `state.c` 595 of 600; the
joypad 250 of 250.

## Step 5 as built: the boot ROM and compatibility mode

Two questions settled by the maintainer before the code (2026-12-16):
the general transfer the boot ROM starts enters in this step, HBlank
transfers and the conflicts staying step 10's (Q1); and a start with no
boot ROM follows the time of the boot ROM's licensee check, but not its
search of titles (Q2).

**The general transfer.** The boot ROM from `$0000` diverged at `$020C`,
where it writes `$12` to `HDMA5` and SameBoy holds the CPU for 612
clocks. `dma.c` now holds the VRAM DMA's registers and its general
transfer, SameBoy's (`memory.c:676-678`, `:1703-1743`, `GB_hdma_run`
`:1919-1983`): `HDMA1`-`HDMA4` are write-only and set the current
addresses in CGB mode, bits 3-0 clear, a source at `$E000` or above
read at `$F000` or above; `HDMA5` sets the blocks and starts a general
transfer (bit 7 clear), or arms an HBlank one, which a write with bit 7
clear cancels; it reads bit 7 clear while a transfer is on, and the
blocks left minus one. The transfer runs right after the next opcode's
fetch (`GB_cpu_run`, `sm83_cpu.c:1704-1706`): 2 T-cycles, then each
byte read, 2 more, and written to the CPU's VRAM bank at bits 12-0 of
the destination; it ends when no block is left or the destination
wraps to `$0000`; 2 more T-cycles in single speed. n blocks hold the
CPU 8n + 1 M-cycles, Pan Docs' 8 a block ("LCD VRAM DMA Transfers"). A
source in VRAM or at `$F000` and above reads the data bus. The bus runs
that time with the fetch's 4 T-cycles still owed, as SameBoy leaves
them pending (`gb_bus_stall`), and the timer steps once per M-cycle,
the transfer's time being whole M-cycles.

The instruction callback reports the clock at the fetch, before the
transfer, where SameBoy calls its execution callback after it: SameBoy's
frontends, `sameboy-compare` among them, read the time when `GB_run`
returns, so the transfer shows in the next entry on both. A difference
of kind (a): what the callback reports is the fetch's clock, the same
on both, and no emulated state sees the order. A host's instruction
callback that peeks VRAM does: it sees the bytes before the transfer,
where SameBoy's sees them after. The API is not hardware, so the kind
stays (a).

Left for step 10: an armed HBlank transfer keeps its register's state
but runs no block; the transfer's conflicts with the CPU, the PPU's
VRAM lock (`vram_write_blocked`) and the OAM DMA, which SameBoy skips
bytes of while a transfer runs (`memory.c:1895-1897`), where gb-c's
OAM DMA copies on; double speed's 4 T-cycles a byte (step 12).

**The handoff without a boot ROM.** SameBoy's dumps gained the VRAM
DMA's addresses (`HDMA SRC D430 DEST 99D0 STEPS 00`, both paths), which
`gb_reset()` hands over and `test_post_boot` holds it to, with `HDMA1`-
`HDMA5` among the CGB's registers it reads. The boot ROM's licensee
check runs before it turns the LCD on, so its time moves the system
counter and CH4's alignment and never the PPU (measured on SameBoy, both
paths, `display_cycles` the same): from `$0478` it compares the old code
with `$33`, then with `$33` the new code's bytes with `'0'` and `'1'`,
otherwise the old code with `$01`, each failure leaving for `$04CE` at
once. That is 16 M-cycles for `$33` and a first byte that is not `'0'`,
17 for an old code that is not `$33`, 25 for `$33`, `'0'` and a second
byte that is not `'1'`: the counter `$2678`, `$267C` and `$269C` on the
DMG path, `$1E9C`, `$1EA0` and `$1EC0` on the CGB path, and CH4's
alignment 2 APU cycles back or 16 on (`cgb_licensee_clocks()`,
`test_post_boot`). `sameboy_compare_licensee-*` holds the figures
against SameBoy's run of the boot ROM rather than hand-read constants:
synthetic ROMs with old code `$00`, and `$33` with `"ZZ"`, `"02"` and
`"10"`, each with and without the CGB flag, read `DIV` every 12 clocks
from `$0100` (256 mod 12 is 4, so three reads find its edge to 4
clocks). Mooneye's header is `$33` and `"ZZ"`, so
`boot_div-cgbABCDE` now passes from the handoff too.

**One difference from SameBoy, of kind (b), narrowed.** A Nintendo
licensee sends the boot ROM to its search of titles, whose time depends
on the title and the CGB flag (measured: 3,088 to 5,472 more clocks on
the counter, and on a title the table holds, Zelda's, the PPU's place
too). The core follows none of it (D19): it hands over as for a code
that is not `$33`. With the boot ROM nothing differs.

**Compatibility mode's colours.** The DMG path's dump leaves palette set
`$00` in background palette 0 and object palettes 0 and 1: `$7FFF`,
`$1BEF`, `$6180`, `$0000` and `$7FFF`, `$421F`, `$1CF2`, `$0000`, which
the replicate rule widens to AGE's how-to colours (`#FFFFFF`, `#7BFF31`,
`#0063C6`, `#000000`; `#FFFFFF`, `#FF8484`, `#943939`, `#000000`): D10's
inference is checked. daid's three `.gb` ROMs carry licensee `$00`, so
set `$00` is the boot ROM's choice for them, as D19 gives them with no
boot ROM.

**The tests.** `tests/unit/test_hdma.c`: the transfer's bytes, time and
counter, its banks and sources, the wrap, the HBlank arming and
cancelling, and nothing outside CGB mode or on a DMG. The state round
trip holds the VRAM DMA (`state_cgb.c`: the addresses on a block, at
most 128 blocks, a block left while one is started or armed, never
both; `test_state`). A general transfer started by a step's last write
runs at the next step's fetch, so a state saved between the two keeps
it started (`test_hdma`, found by the review of PR #266). Each was
checked to turn red without its mechanism. Nine pending tests pass:
Mooneye's `boot_div-cgbABCDE` both ways; `dmg-acid2` on the CGB;
Mealybug's `m2_win_en_toggle`, `m3_lcdc_win_en_change_multiple`,
`m3_scx_low_3_bits` and `m3_window_timing` on the E, whose first 300
frames, the boot ROM's included, are now SameBoy's, where they differed
from frame 186 on; SameSuite's `gbc_dma_cont`, a step 10 test that needs
no HBlank transfer. New gate tests: `sameboy-compare` from `$0000` on a
CGB cartridge; `sameboy_frames_dmg-acid2` and `window-wx-static` on the
CGB-E in compatibility mode, objects ordered by X through the boot
ROM's `OPRI` (the DMG ROMs that write a register mid-line are step 7's,
a CGB's write landings); MagenTests' `key0_lock_after_boot` with and
without the boot ROM, against a picture of `$03E0` on every pixel,
stated from its README ("The screen should be all green!") and its
source (`GREEN EQU $03E0`), and written by
`tests/roms/references/make_references.py`.

**Budgets after the step:** DMA 343 of 600; the bus 964 of 1,000;
`state_cgb.c` and `state.h` 156 of 300; `state.c` 595 of 600.

## Step 6 as built: the CGB's line

The CGB-E's line in single speed, each point read in SameBoy
(`display.c`, `memory.c` and `sm83_cpu.c` at `ea667ad7`) and placed on
gb-c's dots (`ppu.c`: LY changes at dot 3, mode 2 starts at dot 4, mode 3
at dot 84).

**The locks (M7).** A CGB locks OAM writes from the line's first dot,
not from the dot LY changes on, and keeps them locked to the end of mode
2: the DMG's last four dots of mode 2, with OAM writes free and VRAM
reads locked, are not the CGB's (`display.c:1767-1771`, `:1818-1821`).
OAM reads stay locked for the first dot of mode 0 on a CGB-D and E
(`:2093`). On the first line after the LCD turns on, mode 3 leaves VRAM
free for the five dots before the fetcher starts (`:1698-1711`). A read
that only the write lock covers returns the byte, where a DMG reads
`$FF` and corrupts OAM (`memory.c:548`).

**`STAT` and `LY`.** On line 0, for the dot between LY's change and mode
2, `STAT` keeps mode 1 where a DMG reads mode 0 (`display.c:1780-1786`).
While the comparator sees no line, the D and E keep `STAT`'s bit 2 as it
was, where a DMG and the CGB-C clear it (`GB_STAT_update`, `:532`). On
line 153 the comparator sees 153 from dot 4, `LY` reads 0 from dot 8
with the comparator still on 153, and the comparator sees 0 from dot 12
(`:2218-2237`); a DMG's `LY` reads 0 from dot 6.

**The palette lock (M5).** The palette memories are locked from three
dots into mode 3, two on the first line after the LCD turns on, until
five dots into mode 0 (`cgb_palettes_blocked`, `display.c:1707`,
`:1842`, `:2113-2121`): a read gives `$FF`, and a write stores nothing
but still moves the index (`memory.c:705-707`, `:1681-1687`). The PPU
holds the dot mode 0 began on, `hblank_dot`, to time the lock's end.

**The window.** A single-speed CGB compares `WY` with the line being
drawn, never with the line the `LY` comparator sees (`wy_check`,
`display.c:512-515`), which differs on line 153's last dots. Its window
comparator holds the fetcher while it matches (`GB_update_wx_glitch`,
`:900-914`; `:954`, `:995`, `:1045-1052`): the map read keeps the
tile and attributes it had, and the fetch's last step does not push, so
the row enters the FIFO a dot late; the low byte's read takes the high
byte the fetcher held and the high byte's read the low (`:996`,
`:1046`). With `WX` = 0 it matches while the line's first tile is thrown
away, and on that tile's last pixel when the line scrolled by a fraction
of a tile (`:909-910`; the PPU holds that as `fractional`, SameBoy's
`line_has_fractional_scrolling`, `:701-703`). This, not the DMG's rule
for `WX` = 0,
is what makes a CGB's mode 3 one dot longer with `SCX` % 8 > 0 there
(AGE `stat-mode-window`), and it makes Mealybug's `m3_window_timing_wx_0`
match its CGB picture on the E: step 4's note for step 7 on that test is
settled here, with no `!cgb` removed.

**The map column.** A CGB's background fetcher takes the map column of
the pixel about to leave, one less than a DMG's, but while an object is
being fetched (`display.c:943`: `- (GB_is_cgb(gb) &&
!gb->during_object_fetch)`). It was found from the review's ROM, and
AGE's `m3-bg-scx-cgbBCE` and `-nocgb-ncmBCE`, listed for step 7, pass
with it; `cgb-window-wx0-1` shows no difference in its 1,700 frames.

**The CPU's side.** A halted CGB samples `IF` at the start of each
M-cycle, a DMG two clocks into it (`sm83_cpu.c:1625-1633`). A CGB's
write to `LYC` lands one clock later than a DMG's
(`GB_CONFLICT_WRITE_CPU`, `:34`, `:143-147`). A CGB's write to `STAT`
never passes through `$FF`: its bit 6 keeps the old value for the
write's first clock, the other bits landing at once
(`GB_CONFLICT_STAT_CGB`, `:36`, `:168-178`). Both maps are the
single-speed one; double speed has its own (step 13).

**Left out, each for a later step or behind D18.**

- *The six AGE ROMs that switch speed.* `ly-cgbE`, `lcd-align-ly-cgbE`,
  `oam-read-cgbE`, `oam-write-cgbBCE`, `vram-read-cgbBCE` and
  `stat-int-dmgC-cgbBCE` write `KEY1` and run `STOP` to repeat their
  checks in double speed, and Blargg's `cpu_instrs` does the same:
  SameBoy runs on and gb-c's CPU stops. D17's row for this step named
  them and "no divergence on `cpu_instrs`"; neither can be met before
  step 12, where they stay pending. Their `ncm` versions, which run the
  same checks in compatibility mode with no switch, pass, and
  `sameboy-compare` finds no divergence on any of the six before the
  switch.
- *`LYC` written at a line's edge.* SameBoy moves its own state machine
  when `LYC` is written in six of its states on a CGB
  (`memory.c:1462-1490`, "This hack is disgusting"). No registered test
  reaches them; they stay out (D18). Kind (b) until a test shows one.
- *The rest of the window comparator.* SameBoy's match for `WX` from 1
  on (`display.c:913`) and its update when `WX` is written
  (`memory.c:1432`) are not built: nothing registered tells them from
  their absence without a write in mode 3. Step 7's. Kind (b) until
  then. The first draft also left out the fraction's match and the
  swapped planes on the same ground, which was wrong: the review of PR
  #269 (B1) showed that a picture with nothing written after the LCD
  turns on tells them apart. Both are in, and the ROM is a synthetic
  one now, `window-wx0-static` and its `cgb-` variant (`WX` = 0 against
  every `SCX` % 8, only `OBP1` written). With them the picture is
  SameBoy's for `SCX` % 8 of 0 to 3; it still differs at 4, the frame
  both comparisons are pinned to, and the review found 5 differing too.
  Step 7 starts from that red test.
- *The CGB-C's family.* Three points here are the D's and E's alone in
  SameBoy: OAM reads locked for mode 0's first dot (`model >=
  GB_MODEL_CGB_D`, `display.c:2093`), the `LYC` bit kept (`:532`) and
  line 153's dots (`:2222-2232`). The code asks `gb_is_cgb()`, since
  `gb_init()` takes no other CGB model yet; steps 16 to 18 give each a
  model check when the C's family lands, with the test that tells them
  apart (review of PR #269, S2).
- *The scheduled `WY` check.* After a write to `WY` or `LCDC` a CGB's
  check falls on another dot of the 4-dot clock than a DMG's
  (`display.c:1542-1550`), and the dot after a check at the line's start
  skips the window test (`wy_just_checked`, `:1556-1558`, `:1880`). The three
  `window-wy` sweeps run in compatibility mode show the same frames with
  any phase, and `window-wy-3` differs from SameBoy at frame 525 with
  all of them, so the phase is not what it shows: step 7's. Kind (b).
- *`LCDC`'s landing and the first line.* A CGB's `LCDC` write lands a
  clock later than a DMG's and its PPU sleeps a dot less after turning
  on (`display.c:1661`), which cancel: the first line's dots stay the
  DMG's until step 7 moves the landing.
- *The frame after the LCD turns on.* SameBoy's CGB repeats the last
  picture for that frame where gb-c shows what the PPU draws
  (`display.c:211-218`, `:2206`). No test in this step reads that frame;
  step 7's frame comparisons decide it. Kind (b). Matched in step
  21 ("Step 21: the repeated frame").
- *`STOP`.* Step 8's, as step 4 noted.

**Seen and not this step's.** From `$0100`, `sameboy-compare` on
Mooneye's `vblank_stat_intr-C` reports a byte of HRAM the ROM never
writes (`$FF94`, read ahead of the program counter): the committed
post-boot dump is another header's. From `$0000` it shows no divergence
in 3,000,000 instructions, and the ROM passes both ways. Kind (a).

**The tests.** `tests/unit/test_cgb_line.c`, eleven cases, each on the
CGB-E and the DMG-B: the locks dot by dot and the read under the write
lock; the first line's locks; mode 1 at line 0; the `LYC` bit kept; line
153; the palette lock's two ends, its index and an LCD turned off under
it; mode 3's length with `WX` = 0 over `SCX` and the dots the match
holds for each `SCX` % 8; `WY` against the line; a
halted CPU's sample; and the landings of `LYC` and `STAT`'s bit 6, found
by sweeping the dot a write cycle starts on. `test_state` holds the
three new fields (`wx_glitch`, `fractional`, `hblank_dot`; a CGB's state
grows by four bytes, and a DMG's load clears them), and a load refuses
an `hblank_dot` outside mode 0, ahead of the PPU or before mode 3
(review of PR #269, S3). Each mechanism was checked to turn a test red
when removed: by the unit tests, and the map read held under the match,
the swapped planes and the map column by the frame comparisons and
AGE's ROMs. One mutant is equivalent: `<= 8` for `< 8` in the `WX` = 0
match, since position -8 never meets an address step on a line nothing
is written under. Twelve pending tests pass:
AGE's `ly-ncmE`, `oam-read-ncmE`, `oam-write-ncmBCE`, `vram-read-ncmBCE`,
`stat-mode-cgbE` and `-ncmE`, `stat-mode-window-cgbBCE` and `-ncmBCE`;
Mooneye's `vblank_stat_intr-C`; Mealybug's `m3_window_timing_wx_0` on
the E; AGE's `m3-bg-scx-cgbBCE` and `-nocgb-ncmBCE`. SameSuite's `blocking_bgpi_increase` keeps passing, now with the
lock. Of step 4's pinned frame comparisons, `cgb-window-wx0-1` shows no
difference now and three moved their first difference later
(`cgb-window-sweep-8` from frame 358 to 862, line 0 of
`cgb-objects-lcdc3` and `-scy`).

**Budgets after the step:** the PPU 2,356 of 4,000; the bus 980 of
1,000; the CPU 1,211 of 2,000; `state_cgb.c` and `state.h` 181 of 300;
`state.c` 595 of 600.

## Step 7 as built: a CGB's writes in mode 3, in single speed

D17's step 7: M9's first column and M6's fetcher cases, on the CGB-E.
It starts from the comparison step 6 left pinned red,
`sameboy_frames_window-wx0-static`.

**The landings (M9).** A single-speed CGB has a map of its own
(`cgb_conflict_map`, `sm83_cpu.c:31-42`), and `bus.c` now follows it
where it followed the DMG's:

| Register | DMG-B | CGB-E, single speed | SameBoy |
|---|---|---|---|
| `LCDC` | 2 clocks early, one clock of the old value OR the new | as the M-cycle starts | `GB_CONFLICT_LCDC_CGB`, `:263-281` |
| `SCX` | 2 clocks early | as the M-cycle starts | not in the map: `GB_CONFLICT_READ_OLD` |
| `SCY` | 1 clock early | as the M-cycle starts | the same |
| `BGP`, `OBP0`, `OBP1` | 2 clocks early, one clock of the OR | 2 clocks early, whole | `GB_CONFLICT_PALETTE_CGB` on a D and E, `:205-216` |
| `WX` | as the M-cycle starts, its flag up a clock | a clock in | `GB_CONFLICT_WRITE_CPU`, `:41`, `:143-147` |
| `WY` | as the M-cycle starts | the same | `GB_CONFLICT_READ_OLD` |

`LYC` and `STAT` were step 6's. The CGB-C and earlier land a palette
one clock early (`:209`); the code asks `gb_is_cgb()` and step 17 gives
it the model check.

**The first line.** A CGB skips the dot a DMG waits after the LCD turns
on (`if (!GB_is_cgb(gb)) GB_SLEEP(gb, display, 23, 1)`,
`display.c:1660-1662`), so its first line starts at dot 7 where a DMG's
starts at 6. Step 6 noted that this and `LCDC`'s landing cancelled; with
the landing moved, the dot moved too.

**The window comparator, the rest of it.** `GB_update_wx_glitch`
matches `WX` from 1 on at the position the window starts on, a pixel
later while the window's first tile is fetched (`display.c:911-913`),
and a write to `WX` takes the match again (`memory.c:1430-1433`). Both
are in `wx_glitch_update()`.

**The fetcher's high latch at a line's end.** If mode 3 ends between
the two data reads of a fetch, SameBoy copies the low byte to the high
one (`current_tile_data[1] = current_tile_data[0]`,
`display.c:2050-2053`). The next line shows it where the comparator
holds the fetcher from the start (`WX` = 0 with `SCX` % 8 of 4 or 5),
which was the pinned red frame. It is kept to a CGB: on a DMG nothing
reads the latch before a fetch fills it, and its states keep their
bytes. Kind (a).

**The row the fetcher keeps (M6).** A CGB-D and E read `SCY` once per
tile, as the map's address is set, and use that row for the tile's two
data reads (`fetcher_y`, `display.c:945-948`, `:974`, `:1023`, `model >
GB_MODEL_CGB_C`); a DMG reads it again for each. `fetch_row` holds it.
Asked with `gb_is_cgb()` until step 17.

**The scheduled `WY` check.** After a write to `WY` or `LCDC`, a
single-speed CGB runs the check when its clock since the LCD turned on
is 0 modulo 4, where a DMG runs it at 3 (`8 - ((wy_check_modulo + 0) &
7)` against `+ 2`, in half clocks, `display.c:1542-1550`). With the
first line's dot that is gb-c's dots 3 modulo 4 on a CGB and 1 on a
DMG. Measured: of the four phases, only this one leaves the
`window-lcdc5` sweeps with no differing frame on the CGB-E. And a check
that runs on a dot of mode 3 that looks for the window's start makes
the next dot look for none (`wy_just_checked`, `:1554-1558`,
`:1880-1882`); without the flag the same sweeps differ. The flag is
the pixels' loop's: a check on the dot mode 3 ends or inside an
object's fetch leaves none, and the LCD turning off drops it
(`:1647`), which the first version missed, leaving a state saved there
that the load refused (review of PR #273, B1).

**`LCDC.4` changed on the clock of a tile data read.** The write raises
a flag for its first clock (`tile_sel_glitch`). A read of tile data on
that clock, for a tile under `$80`, whose address differs between the
two sets, does not give the byte there:

- *bit 4 cleared:* it gives the tile's index. SameBoy has it
  (`sm83_cpu.c:272-281`, `data_for_tile_sel_glitch`,
  `display.c:874-898`, `:1003-1011`), and Mealybug's PPU document
  ("TILE_SEL") on every CGB but the D.
- *bit 4 set:* it gives the last byte the PPU read with unsigned tile
  numbers, a tile's or an object's (`sel_data`). SameBoy raises this
  one in double speed only (`:288-296`), so its CGB-E fails AGE's
  `m3-bg-lcdc-cgbBCE` and `-nocgb-ncmBCE` by 512 pixels; docboy has it
  (`handle_bg_tile_data_sel_change_low_glitch`,
  `last_unsigned_fetch_data`), Mealybug's document describes it, and
  AGE's two pictures, verified on the CGB-B, C and E, show both in
  single speed.

gb-c builds both, so the two AGE ROMs pass. **This is a difference from
SameBoy, kind (b) towards the hardware reference:** the gate names
AGE's `m3-*` pictures, the reference was taken on the model (`AGENTS.md`,
"Other models"), and the case is a mechanism (a flag of one clock and a
latch), not a table. The maintainer decided it so (2026-12-19); the
synthetic comparison `objects-lcdc4` on the CGB-E is pinned
to the difference it makes against SameBoy (frame 191, line 72, 2
pixels). On the cleared case docboy differs from both: it reads again
at the new address, where SameBoy, Mealybug's document and gb-c give
the index. And SameBoy's double-speed path would give the latch for a
tile from `$80` on as well (`data_for_tile_sel_glitch` with
`last_tileset` clear), unlike docboy and this step: step 13 reads it.
That is the first frame after the boot ROM, so the comparison
says nothing of that ROM's later frames on the CGB-E: the two AGE
pictures are what judge `LCDC.4` there. SameBoy does not apply
the first case on a CGB-D (`:1005`); step 16's.

**A batched line leaves the latches.** A line with nothing written
under it is drawn whole (`ppu.c`, "Batched mode 3"), and until now it
left the fetcher's latches as the line before had. A later line can
show them on a CGB, through the comparator's hold or a set `LCDC.4`, so
`batch_latches()` leaves the tile, its attributes, the two bytes, the
row and `sel_data` as the pipeline does: the line's 21st tile whole and
the 22nd as far as the fetcher gets, one step per dot `SCX` % 8 adds.
The unit test compares the two paths over `SCX`, `SCY`, both maps and
both tile sets. A CGB only, for the same reason as the latch.

**What stays out, and what is noted.**

- *Double speed.* The second column of M9's table and SameBoy's
  double-speed branches (`:288-296`, `display.c:1544`) are step 13's.
- *The CGB-D and the C's family.* Every point above that SameBoy keeps
  to some CGBs (`model > GB_MODEL_CGB_C`, `<= GB_MODEL_CGB_C`, the D's
  missing tile-index read) asks `gb_is_cgb()`; steps 16 and 17.
- *The frame after the LCD turns on* (step 6's note). No frame
  comparison of this step differs on it: the 85 comparisons show no
  differing frame as it is. Kind (b), for the closing review.
- *The window's extra dot with `WX` = 0* (PR #264, S2) needed nothing
  more: `m3_window_timing_wx_0` passes since step 6 and the
  `window-wx0` comparisons show no difference.
- *A state's new bytes.* A CGB's state grows by four (`fetch_row`,
  `sel_data`, `tile_sel_glitch`, `wy_just_checked`); a DMG's load
  clears them. `tile_sel_glitch` is up only inside a write, so it is 0
  in every state a frontend can save. Kind (a).

**An LCD turned off inside an object's fetch.** Found while testing
the above, and older than this step: the fetch's step outlived the
line, with no object selected, and `state.c` refuses that state. A
CGB reached it with any `LCDC` write that cleared bit 7, a DMG with
one that left bit 1 set. The write now ends the fetch. Kind (a):
nothing read the step before the next line reset it.

**The tests.** `tests/unit/test_cgb_mode3.c`, twelve cases: each landing,
found as the one clock at which a direct write gives the same line as
the CPU's for a write cycle started on every dot of a sweep; the two
`LCDC.4` reads, with tiles on both sides of `$80` and on a DMG; the
last unsigned byte from tiles and from an object's two reads; the
batched line's latches; the kept row; the comparator after a `WX`
write; the latch at a line's end; the `WY` check's dot and flag, and where the
flag is not left; and the LCD turned off inside an object's fetch.
Each mechanism was removed in turn (32 mutants) and a test turned red,
but for one equivalent mutant: `gb_is_cgb()` in the `LCDC.4` flag's
condition in `bus.c`, which a DMG's `LCDC` write never reaches.
Fourteen pending tests pass: AGE's `m3-bg-bgp-ncmE`, `m3-bg-lcdc-cgbBCE`
and `-nocgb-ncmBCE`; daid's `ppu_scanline_bgp`; and on the E Mealybug's
`m3_bgp_change` and `_sprites`, `m3_lcdc_bg_en_change`,
`_bg_map_change`, `_obj_en_change` and its variant, `_obj_size_change`,
`_win_map_change`, `m3_scx_high_5_bits` and `m3_scy_change`. Of the
frame comparisons pinned to a first difference, all sixteen of step 4
and step 6's two show none now, and the 65 window and object ROMs of
the DMG-B's list are also compared on the CGB-E, in compatibility mode:
85 comparisons with no differing frame in 1,700 frames each, but for
the pinned `objects-lcdc4`. `cpu_instrs` stays pinned at the speed switch (step
12).

**Budgets after the step:** the PPU 2,464 of 4,000; the bus 991 of
1,000; `state_cgb.c` and `state.h` 191 of 300; `state.c` 595 of 600.

## Step 8 as built: `HALT`, `STOP` and interrupts

D17's step 8: M13 on the CGB-E, in single speed.

**`HALT` and the interrupts.** Nothing to build: step 6 already samples a
halted CGB's `IF` at the start of its M-cycle (`sm83_cpu.c:1625-1633`).
AGE's three `halt/*-dmgC-cgbBCE` ROMs and Mooneye's timing tests pass on
the CGB-E as registered, and docboy's `interrupts` family, 27 ROMs that
SameBoy's CGB-E passes all of ("Step 1 as built, third part"), is
registered here as gate tests and passes whole.

**`STOP` with the LCD on.** A CGB's PPU runs on in `STOP` mode
(`display.c:1593-1599`, the DMG alone stops; docboy
`stopcontroller.cpp:30-39`, at `63fba7b0`). gb-c stopped it, as it
stops a DMG's: `sameboy_compare_stop-wake` on the CGB-E read `LY` `$95`
after the first wake where SameBoy reads `$26`. What the PPU can read
while it runs is SameBoy's mechanism: entering `STOP` mode latches the
reads the CPU was locked out of at that dot, and while `STOP` mode lasts
the PPU can make none of the others (`enter_stop_mode`,
`sm83_cpu.c:356-367`; `leave_stop_mode`, `:378-381`): OAM reads `$FF`
(`display.c:597-599, 631-633`), VRAM reads `$FF` (`:826-828`) and the
palettes give black, `$0000` (`:760-761, 784-785`). Mode 3 locks all
three, so a `STOP` there keeps the picture; outside it the screen is
black, Pan Docs' two pictures ("Reducing Power Consumption", "Using the
STOP Instruction"), which daid's `stop_instr` and
`stop_instr_gbc_mode3` photograph. The latch follows the palettes' own
lock, not the mode, so a `STOP` in the first dots of mode 0, with the
palettes still locked (`display.c:2113-2121`), keeps the picture too.
docboy draws the two pictures by the mode instead (its colour resolver,
`stopcontroller.cpp:98-112`; `ppu.cpp:1786-1796`), and blocks no OAM or
VRAM read; it was not followed.

gb-c latches the three blocks in `ppu.stop_blocked` as `STOP` mode is
entered (`gb_ppu_stop`, from `gb_cpu_div_reset`; `STOP`'s read of
`JOYP`'s lines has already caught the PPU up), from `gb_ppu_locks` and
the palettes' lock, and reads it only while the CPU is stopped, as
SameBoy clears its flags on the wake. A line drawn in `STOP` is never
batched (`mode3_batching_length`, `display.c:1475`), so a wake in mode 3
splits it on its dot: black up to the wake, then the tiles fetched in
`STOP` (VRAM read as `$FF`: tile colour 3), then the picture. The latch
is one byte of the CGB's state.

**No difference from SameBoy.** Step 4 noted one, open for this step:
SameBoy's `is_ppu_stopped` (`display.c:221`) blanks a DMG only, which
read as SameBoy showing a CGB's colours in `STOP`. It does not:
`enter_stop_mode` blocks the palettes on every model, and
`sameboy-compare frames` on `stop_instr` gives the same black frames on
both cores. The note is settled with no difference.

**A fault of steps 6 and 7, fixed here.** The CGB's line flags were
checked on a load against the PPU's mode, dot and `drawing` as the core
held them, not as the state did: a load's first pass stores nothing, so
a state taken in mode 0 with `hblank_dot` set was refused by a core
standing in another mode, and a state of a fresh core taken in `STOP`
by any other core. The walker now carries the state's three values
(`state.h`) for `state_cgb.c` to check against. `test_state` loads a
mode 0 state into the same core gone on to mode 2, and `test_cgb_stop`
a state taken in `STOP` into another core.

**The comparisons (D17).** Phase 6's `STOP` comparisons run on the
CGB-E with their scripts: `stop-wake` and `stop-frames`, and docboy's
four `stop_joypad*` ROMs and `stop_immediate_exit`, each ending asleep
at the count noted (`tests/sameboy-compare/cgb.cmake`). `stop-halt-dma`
and docboy's three timer ROMs are left out: they lean on the DMG boot
ROM's `JOYP`, `$CF`, with both rows selected, and the CGB-E's boot ROM
leaves `$FF`, so their first `STOP` enters `STOP` mode for good, held
button or not, 501 and 264 entries in, with both cores agreeing. Three
synthetic ROMs are new (`tools/sameboy-compare/stop_rom.c`,
`stop-cgb-mode0`, `-mode2` and `-mode3`): an object every four lines,
a red palette and a green one, `STOP` entered in that mode and woken by
A 61 times, the presses spread over every point of a line from 400,000
clocks after the handoff (a script counts from `$0100`), 420 frames
compared with no difference. Each block shows in SameBoy's frames:
without the palette block the first differs at frame 191 (mode 3's at
217), without the VRAM block at frame 196, without the OAM block at
frame 192 (mode 3's at 217) (review of PR #274, B1 and S1).

**For step 10.** SameBoy's `STOP` has two rules for HBlank HDMA: none
starts while the CPU is stopped (`display.c:2115`, `!gb->halted &&
!gb->stopped`), and a wake in mode 0 starts one if `STOP` was entered
outside mode 0 (`allow_hdma_on_wake`, set in `enter_stop_mode`,
`sm83_cpu.c:363`, read in `leave_stop_mode`, `:373-375`). gb-c has no
HBlank HDMA yet; step 10 builds both with it (review of PR #274, S2).

**The tests.** `tests/unit/test_cgb_stop.c`, six cases: black from
modes 0, 1 and 2 with the PPU running (lines pass, VBlank is
requested), the object selected only from mode 2; the picture and the
object kept from mode 3; colour and object back after the wake; a wake
in mode 3 splitting its line; a state taken in `STOP` keeping the latch;
the latch following the palettes' lock into mode 0. `test_state`
refuses an unknown latch bit, clears it on a DMG's load, and checks the
line's flags against the state's mode and `drawing` with the core
elsewhere. Each mechanism was removed in turn (13 mutants: each block,
each `cpu.stopped` guard, the batch's, the latch's call, the palettes'
lock read as the mode, the state's mask and its clearing) and a test
turned red. One guard that first stood in `gb_ppu_stop`, latching on a
CGB only, survived and was dropped as SameBoy has none: a DMG's PPU does
not run in `STOP`, so it never reads the latch. daid's
`stop_instr_gbc_mode3` passes on the CGB-E and leaves the pending list.

**Budgets after the step:** the PPU 2,506 of 4,000; the timer 283 of
500; `state_cgb.c` and `state.h` 201 of 300; `state.c` 595 of 600; the
bus 991 of 1,000, unchanged.

## Step 9 as built: the OAM DMA on a CGB

D17's step 9: M10's OAM DMA on the CGB-E, in single speed. Every rule is
SameBoy's at `ea667ad7`; the CGB-0 to D's branches of the same lines
are left to steps 16 to 18, and double speed to steps 12 and 13.

**The CPU against the DMA.** A CGB's WRAM, `$C000` and up, has a bus of
its own (`bus_for_addr`, `memory.c:15-27`), so the external bus holds
only ROM and cartridge RAM and an access to WRAM drives nothing on it
(`bus.c`, `on_ext_bus`). Which accesses the DMA takes is SameBoy's
`is_addr_in_dma_use` (`:253-269`) with its CGB branches: one at `$C000`
and up while the DMA reads anything but VRAM, and any access not to
VRAM while it reads `$E000` and up. Where a taken access goes
(`GB_read_memory`, `:785-801`; `GB_write_memory`, `:1838-1870`;
`dma.c`, `gb_dma_conflict`): an access to WRAM goes to WRAM, keeping its
offset in a 4 KiB bank whose bank is bit 12 of the DMA's last address,
unless the DMA reads WRAM itself; one to the external bus while the DMA
reads `$E000` and up reads `$FF` and writes nothing (SameBoy: "This is
cart specific!"); any other goes to the DMA's last address, as on a DMG.
A write taken below `$A000` first clears the byte the DMA has just
copied to OAM and then lands; at `$A000` and up it is lost, where a DMG
ANDs it into that byte (`gb_dma_cpu_write`; the CGB-E's branch,
`:1857-1867`). A transfer from `$E000` and up copies `$FF` (`GB_dma_run`,
`:1901-1907`). This settles step 3's note for this step ("Left for step
9"): a fetch from ROM during a DMA from WRAM no longer meets it.

**The PPU against the DMA.** Three rules of `display.c`:

- the OAM scan of a CGB reads each entry as its two dots start, a DMG's
  as they end (`:1807-1815`), which a DMA starting in the scan shows;
- with the CPU halted and the transfer frozen, the CGB-E's scan selects
  objects from the words it reads (`add_object_from_index`, `:621-629`;
  SameBoy: "CGB-0 to CGB-D: Halted DMA blocks Mode 2"), where the DMG
  selects none (phase 5's decision);
- the PPU's VRAM read against a transfer from VRAM (`vram_read`,
  `:834-857`, the CGB branch, which SameBoy marks "Research this when
  researching odd modes"): the PPU's bank is kept and the rest of the
  address is the DMA's last one alone if the DMA is between the two
  halves of its M-cycle, else the two ANDed, and that address is then
  held for the PPU's reads until the DMA's next copy
  (`dma_ppu_vram_conflict`); the byte the DMA copies comes from the
  CPU's bank, `VBK`. Step 4 kept the DMG's OR here; it is gone.

**The VRAM read on the dot after mode 3** (the maintainer's decision on
this step's card, 2026-12-19: in this pull request, a commit of its
own). On the dot from which `STAT` reads mode 0 (`display_state` 22,
`:2100`), a CGB's read of VRAM in single speed, the CPU's or the DMA's,
mixes with the fetcher's last addresses (`read_vram`, `memory.c:
307-336`): an address with bit 12 set reads the fetcher's last map
entry; one without reads its last tile data address, unless that has
bit 12 set, when the CGB-E gives the bus's last byte and latches the
new one. The CPU's VRAM reads now go through `gb_ppu_vram_bus_read`,
which keeps that last byte (`cpu_vram_bus`). `dma-ppu-vram` showed it:
before it, the DMA copied the plain byte at frame 224 where SameBoy
copied the fetcher's. The CGB-C family's `$00` and the D's missing
latch are steps 16 to 18's; SameBoy's DMG case (`:311-314`) is not
built, as no DMG test shows it.

**The tests.** `tests/unit/test_cgb_dma.c`, five cases: the sources at
`$E000` and up, the CPU's reads and writes against each kind of source
(the WRAM bank, the external bus, the clear below `$A000`, the loss
above), WRAM off the external bus, and the CPU's and the DMA's VRAM
reads on the dot after mode 3. `test_ppu`: the halted scan
selecting on the CGB-E, the scan's early read, the VRAM read crossing a
DMA (the held address, the phase, `VBK`), the same with the CPU halted
(nothing held, the two ANDed, the byte to `oam[dest]`), a held clash
keeping the PPU's bank, and the read after mode 3.
`test_state`: the new fields, their ranges refused. docboy's `dma`
family, 41 ROMs SameBoy's CGB-E passes whole, is registered here as gate
tests: 9 failed before the step, all pass. Mooneye's `oam_dma/*` pass on
the CGB-E. SameSuite's `dma/` is HDMA alone (step 10). Phase 4's
synthetic sweeps run on the CGB-E (`tests/sameboy-compare/cgb.cmake`):
the eight CPU sweeps, which all diverged within their first transfer,
show no divergence; of the six PPU sweeps, five show no difference in
520 frames and `dma-ppu-vram` is held to its first difference, below.
They run from `$0000`, with the boot ROM: gb-c's handoff without one
holds the power-on HRAM, where the CGB-E's boot ROM leaves its own bytes
at `$FF80-$FFAF` and on its stack, beside the routines these ROMs copy
to HRAM. That is a gap of step 3's post-boot state, of kind (b), noted
for the closing. Each mechanism was removed in turn (24 mutants: each bus
rule, each landing, the scan's two rules, the three cases of the VRAM
clash and of the read after mode 3, the reads through the VRAM bus, the
state's clearing and range) and a test turned red; the DMA's release of
the held address only in the frame comparisons.

**Open question: `dma-ppu-vram`, frame 249.** With `d` = 121 the
transfer starts on line 63's seventh M-cycle, so line 63's whole OAM
scan runs with it active, reads nothing and selects every entry at the
bus's last Y and X. Both cores select ten objects; their X differs:
SameBoy's is `$11`, the last entry line 62's scan read, gb-c's `$B7`,
the attributes of line 62's last object fetch (SameBoy's `mode2_x_bus`
and `object_flags` are one byte, `gb.h:606-611`, as gb-c's `oam_odd`
is). The scan's reads and the DMA's copies are the same byte for byte
in both cores; a first trace suggests SameBoy fetches no object on line
62 of that frame, where gb-c fetches seven, but it was not confirmed.
The mechanism is not found, so the
comparison is held to that difference (30 pixels of line 63 and 4 of
line 64) and turns red on any other.

*Closed in step 13:* SameBoy draws such a line in one batch that takes
each object's X from OAM; with its dot-by-dot path forced the frames
agree ("Step 13 as built").

**Differences from SameBoy.** Kind (a): none new. Kind (b): the HRAM
left by the boot ROM missing from the handoff without one (above); the
open question; and, until steps 16 to 18 give each model its branch,
three of the CGB-E's rules that `gb_is_cgb` gives the CGB-0 to D too,
whose Mooneye `oam_dma/*` tests already run (review of PR #275, S1):

- a write the DMA takes below `$A000` lands; on the CGB-0 to D it is
  lost after the clear (`memory.c:1867`, `model < GB_MODEL_CGB_E`);
- the halted scan selects objects; the CGB-0 to D select none
  (`display.c:621-623`);
- the read on the dot after mode 3 takes the E's branches; the CGB-C
  family reads `$00` for an address with bit 12 set, and the D does not
  latch (`memory.c:318-331`).

**For steps 12 and 13.** `gb_ppu_vram_bus_read` has no double speed
guard yet: SameBoy's case runs in single speed alone
(`!gb->cgb_double_speed`, `memory.c:316`), and step 12, which adds the
switch, adds the guard with a test (review of PR #275, N2).

**Budgets after the step:** the PPU 2,582 of 4,000; the DMA 440 of 600;
the bus 990 of 1,000; `state_cgb.c` and `state.h` 223 of 300; `state.c`
595 of 600, unchanged.

## Step 10 as built: the VRAM DMA in single speed

The step builds M10 on the CGB-E in single speed: the HBlank transfer,
which step 5 left armed and still, and the transfer's meetings with the
PPU, the CPU's `HALT` and `STOP` and the OAM DMA. The general transfer's
bytes and registers are step 5's. Code: `src/core/dma.c`, with the cut in
`ppu.c` that starts a block.

**When a block starts.** The PPU asks for a block 2 dots after `STAT`
reads mode 0 on a visible line (SameBoy `display.c:2113-2117`), unless
the CPU is halted or stopped. gb-c's block advance cuts mode 0 there
(`HDMA_DOTS`) and calls `gb_hdma_hblank`; the block itself runs after the
next opcode fetch, as the general transfer does (`gb_hdma_run`). A write
of `HDMA5` that arms a transfer while `STAT` reads mode 0 starts its
first block at once, but on the dot `LY` changes (`memory.c:1740-1742`,
`display_state` 7; `gb_ppu_hdma_starts`), and so does one armed with the
LCD off, whose `STAT` reads mode 0 (SameSuite `gdma_addr_mask`). Turning
the LCD off copies one block of an armed transfer (`GB_lcd_off`,
`display.c:569-571`; SameSuite `hdma_lcd_off`). No block starts in
VBlank.

**`HALT` and `STOP`.** A halted or stopped CPU starts no block
(`display.c:2115`). SameBoy keeps one flag, `allow_hdma_on_wake`, set as
the CPU halts or stops outside mode 0 with a transfer armed
(`sm83_cpu.c:364`, `:1051`, `:1645-1658`) and read as it wakes: a wake in
mode 0 then starts the block the halt held back (`:373-375`, `:447`).
gb-c holds the same flag (`gb_hdma.wake`, in the state) and sets and
reads it at the same points (`gb_hdma_halted`, from the halt's first
M-cycle and from `STOP`'s reset of `DIV`; `gb_hdma_woken`). The flag is
SameBoy's as it stands, not an edge: it is not cleared when a block runs
for another reason, where docboy asks for the block on mode 0's edge.
Nothing registered tells the two apart but docboy's
`hdma_halt_resume_with_stat_vblank`, which SameBoy fails and gb-c with it
(below). The flag is read at every dispatch, the CPU running too
(`sm83_cpu.c:1654-1658`), so it needs no `HALT` nearby: once a `HALT`
has been entered outside mode 0, an interrupt dispatched in mode 0 after
that line's block has run starts a second block in the same HBlank,
where docboy's edge (`hdma.cpp:228-245`) starts none. A timer or serial
interrupt can do it; a mode 0 `STAT` interrupt cannot, since its dispatch
comes before the block's start. The unit case "a dispatch reads what
HALT last saw" pins it. It is a disagreement between the oracles with no
hardware test on either side; the closing kept it ("The differences from
SameBoy, one at a time").
These are the two rules step 8 left for this step.

**The bytes and the buses.** A transfer takes 2 dots before its first
byte, 2 a byte and 2 after its last (step 5). While it runs:

- the PPU's VRAM reads return `$00` (`display.c:829-832`,
  `hdma_in_progress`), so a line drawn through a transfer shows colour 0
  of palette 0 for the tiles fetched then;
- a byte is written to both VRAM banks when the PPU has VRAM locked for
  writes (`memory.c:1951-1953`), which is what leaves a copy in the other
  bank during mode 3 and for the four dots before it;
- an OAM DMA 2 T-cycles into its step sees the transfer's byte on the
  bus: the byte lands in OAM at the low byte of the transfer's source, if
  below `$A0` (`:1943-1945`), and the OAM DMA's own copies are skipped
  while a block runs, but for the last byte of the last block
  (`:1895-1897`; `gb_hdma.busy`).

**The lost byte (maintainer's decision, 2026-12-19).** In mode 3 the
transfer and the PPU want the VRAM bus at once. SameBoy's CGB-E writes
the byte to an address made of the destination and the PPU's, and its
other CGBs drop it (`memory.c:1956-1968`, "only on my CGB-E"); docboy
loses the write when the PPU reads VRAM in that T-cycle (`hdma.cpp`,
`vrambus.tpp`), and its 83 `gdma_ppu_on_pixel_transfer_conflict*` ROMs,
verified on hardware, show which bytes survive with the background, the
window and objects on the line. The maintainer chose docboy's lost byte:
a mechanism, a bus held by another reader, with hardware tests behind
it, where SameBoy's address mix is one console's observation and fails
69 of those 83 ROMs. As built: a byte is lost when the PPU held the VRAM
bus on the dot before the one the PPU has run to as the byte is written
(`ppu_has_bus`). The background fetcher's read holds the bus for the 2
dots of its step, from the dot before the read; an object's two data
reads hold it for 4 dots from the low read's. Against a plain background
one byte in four lands: the fetcher's three reads hold the bus for 6 of
a tile's 8 dots. The PPU records the frame dot of its last read of each kind
(`gb_hdma.ppu_dot`, `obj_dot`, set only while a transfer runs and not in
the state: a transfer runs inside one `gb_step`). All 83 ROMs pass.

A line whose mode 3 gb-c had batched is replayed dot by dot when a
transfer starts in it (`gb_ppu_unbatch`), and no line is batched while
a transfer is pending (SameBoy refuses the same, `display.c:1475`).

**Differences from SameBoy.** Kind (a): none. Kind (b):

1. The lost byte, above: gb-c loses it, SameBoy's CGB-E writes it to a
   mixed address. The maintainer's decision; for the closing's list.
2. A general transfer started in a mode 3 that SameBoy drew as a batch:
   SameBoy's batch reads the whole line's tiles at its start, so its
   picture shows the tiles and nothing collides; gb-c replays the line,
   shows `$00` for the reads made during the transfer and loses bytes.
   gb-c follows SameBoy's unbatched line, which is its accurate path; the
   difference is the batch's, but it is seen (`hdma-gdma-line` differs in
   frames either way), so it is noted as (b). No frame comparison of a
   transfer in mode 3 is registered for it; the unit test fixes the
   pixels.
3. `oam_read` during an OAM DMA with a transfer running reads at the
   transfer's source (`display.c:601-603`). Only a mode 3 object fetch
   reaches it; no test does, so it is not built.
4. `STOP` entered through SameBoy's halt branch (a button held, no
   interrupt pending) reads the mode one M-cycle later than SameBoy, both
   to start a block and to leave the flag: SameBoy does it with the
   second byte's M-cycle still pending (`leave_stop_mode`,
   `sm83_cpu.c:370-383`, and `:447`), gb-c after it (`gb_cpu_woken`).
   Measured at the closing ("The differences from SameBoy, one at a
   time", 14).
5. Until steps 16 to 18 the CGB-0 to D get the E's rules here, as in
   step 9.
6. Not a difference from SameBoy but one between the oracles: the wake
   flag read at every dispatch, above, which gb-c takes from SameBoy and
   docboy's edge does not have (review of PR #276, S1).

**The tests.** `tests/unit/test_hdma_hblank.c`, eleven cases: a block
each HBlank and its dot, swept; none in VBlank; armed in mode 0; the LCD
turned off; `HALT`, and the block at the wake; `STOP`; the lost byte
(the mask of bytes that land against a plain background and with an
object at four X positions, both banks, and the `$00` pixels); a long
transfer across lines and across a frame's start; the OAM DMA's skipped
steps and the byte it takes. `test_state`: the flag, its range. Each
mechanism was removed in turn, 40 mutants, and a unit test turned red.

Nine synthetic CGB ROMs (`tools/sameboy-compare/hdma_rom.c`) each start
one kind of transfer at a delay that moves one M-cycle a frame through
128, more than a line: `hdma-gdma` (VBlank, VRAM read back),
`hdma-gdma-line` (a visible line; `HDMA5`, `LY`, `STAT` and `DIV`),
`hdma-hblank`, `hdma-halt`, `hdma-halt-ime`, `hdma-irq`, `hdma-lcd-off`,
`hdma-stop` and `hdma-dma`. All show no divergence from SameBoy's CGB-E
over 1,400,000 instructions from `$0000` (`hdma-stop` from the handoff,
under step 8's inputs). On `main` before the step the two general ones
already agreed and the other seven diverged at their first armed
transfer. `hdma-gdma-line` and the two `HALT` ROMs read no VRAM back: a
block in mode 3 loses bytes, difference 1. A delay moves in M-cycles, so
a transfer starts on every fourth dot; the dots between need double
speed (step 12).

SameSuite `dma/`: `hdma_mode0`, `hdma_lcd_off` and `gdma_addr_mask` left
the pending list and pass with `gbc_dma_cont`. MagenTests
`hblank_vram_dma` is registered and passes, with the boot ROM and
without. Mealybug `hdma_during_halt-C` passes; `hdma_timing-C` switches
to double speed first and waits for step 12.

**docboy's `hdma` family** (D20), 641 ROMs, registered as gate tests,
with no boot ROM: 576 pass, 64 fail and one never ends. Step 1's run on
SameBoy's CGB-E had 506 passes. Every one of the 65 is a failure of
SameBoy's too, and from `$0000` with the boot ROM gb-c's trace is
SameBoy's instruction by instruction in 572 of the 641; the 69 that
diverge are the collision ROMs SameBoy fails and gb-c passes. So the 64
are registered `EXPECT fail` and the one `EXPECT timeout`:

| ROMs | Count | What SameBoy's model has there |
|---|---|---|
| `hdma_remaining_length_*` | 20 | `HDMA5` read while a block runs |
| `hdma_tima_timing_trigger*` | 10 | a block's start, measured with `TIMA` |
| `hdma_source_vram_scx*`, `gdma_source_vram*`, `gdma_source_from_vram_to_ram` | 12 | a source in VRAM |
| `gdma_source_echo_ram`, `_hram`, `_io`, `_oam`, `_not_usable`, `_overflow_source_illegal` | 6 | a source at `$E000` and above |
| `*_source_wram_dma_source_ram_*` | 15 | a transfer beside an OAM DMA from WRAM |
| `hdma_halt_resume_with_stat_vblank` | 1 | the wake flag, above |
| `gdma_stop_remaining_length` | 1 (timeout) | waits in `STOP` for a button; docboy keeps the same file under `hdma/interactive/` |

`gdma_source_overflow_source_rollback` was a failure in step 1's run and
passes in gb-c with and without the boot ROM, with no divergence and no
differing frame from SameBoy here; that run's verdict was not reproduced
and is checked again when the closing repeats the run (step 1, third
part).

**For steps 12 to 14.** Double speed's 4 T-cycles a byte and the
transfers started on the dots between (step 12, with `hdma_timing-C`);
docboy's `double_speed/hdma` is held out (D25).

**Budgets after the step:** the DMA 552 of 600; the PPU 2,650 of 4,000;
the bus 993 of 1,000; the timer 284 of 500; `state_cgb.c` and `state.h`
225 of 300; `state.c` 595 of 600, unchanged. The bus has 7 lines left
and steps 12 to 14 touch it, so step 12 starts with the review of its
design that anti-hack rule 7 asks for (review of PR #276, S3).

## Step 11 as built: the CGB-E's APU in single speed

The step builds M11 on the CGB-E in single speed. The frame sequencer,
the channels and the mix are phase 8's; what follows is each place where
SameBoy's `Core/apu.c` asks for the model. Where it asks "a CGB", the
code asks `gb_is_cgb()`; where it tells the CGB-D and E from the CGB-C
and older (`model > GB_MODEL_CGB_C`, or the two by name), `apu.c` asks
its own `cgb_de()`, which is every CGB until steps 16 to 18 split the
family, since only the CGB-E can be initialised. Code: `src/core/apu.c`,
with one call from the bus and one from the timer.

**The pulse channels.** A CGB's output is the duty `NRx1` holds now at
the duty position, not a bit latched at the last duty step
(`update_square_sample()`, 462-482), and its duty clock stops with the
channel (1022). On the CGB-D and E a trigger keeps its wait (`delay`,
6 or 4 less `lf_div`) and, when `NRx4` clears period bit 10 and the
count left, less that wait, halved, has bit 10 clear, steps the duty
position at once, the channel then feeding its DAC before its first
step; a trigger from on that brings the period to `$7FF` with no step
since the last trigger waits 2 cycles more (1939-1985). An `NRx2` write
goes through the glitch once, not through `$FF` (555-569).

**The sweep.** On the CGB-D and E `NR10`'s overflow check adds the old
negate bit, where a DMG adds 1 (1857-1866); the write during a
calculation only reloads the shift (1271-1289); the trigger's calculation
is 2 steps away, never 3 (1995-2020), and the trigger's hold is 2 cycles
longer on every CGB but the CGB-D (2019), an exception step 16 takes out
of `gb_is_cgb()` there (SameSuite `channel_1_sweep_restart_2`).

**CH3.** A CGB's CPU reaches wave RAM at any time, at the byte CH3 is
playing (1209-1218, 1790-1796); a retrigger corrupts nothing
(2084-2117); `NR30` turning the DAC off just after a read reads nothing
on the CGB-D and E (2045-2061). Once its length has stopped CH3 with the
DAC on, CH3 goes on reading wave RAM, which is then addressed by the
CPU's address bus (`read_wave_sample_bus()`, 873-883; `address_bus`,
`sm83_cpu.c:90`, `:318`, `:331`): the bus tells the APU each address it
drives (`gb_apu_address()`), and a CGB's read takes the byte the low
four bits select, where a DMG's meets the bus pulled high.
`sameboy_audio_apu-wave@cgb-e` differed at change 309,716 (frame 228)
without it.

**The lengths.** With the APU off a CGB takes no write but `NR52`'s, the
length registers included, so turning it on finds them cleared
(1779-1788, 1843-1848).

**CH4.** A CGB starts CH4 at once, with no delayed start (2236-2246), so
a trigger may come 2 cycles off a multiple of 4, where SameBoy's
countdown rules differ (1293-1430); `NR42` turning the DAC off leaves
the counter running in the background unless CH4 was playing with a
divisor (2167-2180); the LFSR shifts in the feedback of the instant, not
a latch (865-871). An `NR43` write on the CGB-D and E moves the selected
counter bit from the old shift to the new through one selection between,
the old shift with the new bit 7, not through `$FF`: a rising edge
steps the LFSR, and so does a pulse of the selection between, low or
high, when the new bit 7 is clear (1441-1775, 2196-2231).

**H3, behind `GB_HACKS`.** With the new bit 7 set, SameBoy's CGB-E gives
a pulse of that selection two tables of observed results: for a high
pulse, the LFSR's bits rewritten by what the last clock found
(1536-1575); for a low one, a map by the old and new shift (1668-1750).
D18 kept them out until a registered test needed one.
`sameboy_audio_apu-noise@cgb-e`, phase 8's synthetic `NR43`/`NR42` ROM
of the gate, is that test: without them the audio differs at change
5,987 (frame 188), and with them there is no difference in 700 frames.
They entered as H3 (maintainer's decision, 2026-12-20; `docs/HACKS.md`).
The two bits of state they read are kept by a CGB at every clock of the
LFSR and saved in the CGB's block.

**`STOP`.** A CGB's APU runs on while the CPU is stopped, with `DIV`
still and so no DIV-APU event; a DMG's stands (`timers_run()`,
`timing.c:299-304`).

**Save states.** The CGB's block gains 4 bytes: the two triggers' waits
and the two bits H3 reads (`state_cgb.c`, `walk_cgb_apu()`). A DMG
family model's state keeps its bytes.

**Left for later steps.** SameBoy's branches for an odd 2 MiHz alignment
and for `lf_div` at 0 are double speed's (step 14): the envelope's tick
put off (736-738), the `NR10` glitch with `lf_div` clear, CH4's
countdowns of 1, the `PCM12`/`PCM34` masks of the CGB-C and older. The
CGB-0 to D get the E's rules until steps 16 to 18.

**The differences from SameBoy.**

1. Phase 8's two (D17 there), unchanged on a CGB: the sample index
   step-back on an `NRx4` write (1915-1929) and the sweep reload on a
   `DIV` write (673-677) stay out; no gate test of this step needs
   either. Kind (b) until a test shows one.
2. A DMG's stopped CH3 keeps phase 8's model of the bus, the last APU
   write's address; a CGB's follows the CPU's address bus as SameBoy's
   does. Kind (a) on a DMG, whose read meets `$FF` either way.
3. SameBoy keeps the two bits H3 reads on every model; gb-c on a CGB
   only. Kind (a): nothing else reads them.
4. The third M-cycle of an interrupt's dispatch. gb-c's CPU puts `SP`
   on the address bus there, as GBCTR describes the cycle, and a
   stopped CH3 reads wave RAM by it; SameBoy's `cycle_no_access` leaves
   its `address_bus` at `PC` (`sm83_cpu.c:1665-1681`). Observable only
   by a CGB's CH3 stopped by its length with the DAC on that reads in
   that M-cycle and is then retriggered; no test reaches it. Not
   internal to SameBoy, and towards GBCTR's account, not away from the
   hardware as far as is known; the closing review kept it
   (review of PR #277, B1). The other cycles of the dispatch, the `PCL`
   push among them, drive the bus as SameBoy's do.

**Tests.** `tests/unit/test_cgb_apu.c`, 15 cases, one for each mechanism
above, the DMG-B beside the CGB-E where the two differ; each model test
in `apu.c` replaced by a constant turns one of them red, and so do the
three calls from the bus, the one from the timer and H3's branches
(the last two in the comparisons). Blargg `cgb_sound`: the twelve
singles and the combined ROM pass. SameSuite `apu/` on the E: the 16
ROMs that stay in single speed pass (`channel_1_nrx2_glitch`,
`_sweep_restart`, `_sweep_restart_2`, `_volume`, `channel_2_nrx2_glitch`,
`_volume`, and CH4's `delay`, `equivalent_frequencies`, `freq_change`,
`frequency_alignment`, `lfsr`, `lfsr15`, `lfsr_15_7`, `lfsr_7_15`,
`lfsr_restart`, `lfsr_restart_fast`); the other 20 switch to double
speed first and wait in the pending list for steps 12 and 14, so the
gate's "SameSuite `apu/` on the E" is met only for those 16 here.
`tools/sameboy-compare audio` on the CGB-E finds no difference on the
twelve singles nor on phase 8's five synthetic ROMs (`apu-pulse`,
`apu-wave`, `apu-noise`, `apu-mix`, `apu-stop`), registered as
`sameboy_audio_*@cgb-e`.

**docboy's `apu/ch1`, `ch2` and `ch3` families** (D20), 1,270 ROMs,
registered as gate tests with no boot ROM: 1,253 pass and 17 fail. The
17 are CH1's sweep written or retriggered while a calculation is under
way (`ch1_period_sweep_change_*_during_recalc_*`, 13, and
`ch1_period_sweep_disable_on_double_trigger_*`, 4). Each is a failure
of SameBoy's CGB-E in step 1's run, and from `$0000` with the boot ROM
gb-c's trace is SameBoy's instruction by instruction on all of them, so
they are registered `EXPECT fail`. Four more that SameBoy failed in
that run, through the boot ROM, pass here with no boot ROM
(`ch1_change_volume_sweep_pace_1_timer_1_div_apu_4_round1`,
`ch1_period_sweep_change_step_during_recalc_0_to_4_round0_period_round1`,
`ch1_write_nr12_92_a0`, `_ad_a0`); with the boot ROM gb-c's trace is
SameBoy's on them too, so the difference is the boot ROM's time, and
the closing's run with no boot ROM reads them again (step 1, third
part). `apu/ch4` is held out (D25).

**Budgets after the step:** the APU 1,961 of 2,500; the bus 997 of
1,000; the timer 289 of 500; `state_cgb.c` and `state.h` 240 of 300;
`state.c` 595 of 600, unchanged. The bus has 3 lines left: step 12
starts with the review of its design (step 10's note).

## Step 12 as built: the speed switch, the timer and the DMA

The step builds M8 on the CGB-E: `KEY1`, the switch `STOP` makes, its
pause, and what follows the CPU's clock in double speed, the timer, the
OAM DMA and the general transfer. Code: `src/core/cgb.c`
(`gb_cpu_speed_switch()`, `gb_cgb_switch_run()`), with the unit of the
bus in `cgb.h` (`GB_TICKS_PER_T()`).

**The review of the bus's design** (step 10's note; anti-hack rule 7).
The bus was 997 lines of 1,000 with three steps left that touch it.
Read whole, its lines are the memory map (about a third), the lazy
advance (`run_stretch()`, `run_owed()`, `run_now()`, `m_cycle_rest()`,
`gb_bus_stall()`) and the map of where each register's write lands in
its M-cycle. Double speed adds no path to it: it changes one figure,
the 8 MiHz ticks a T-cycle of the CPU is worth, 2 in single speed and 1
in double. So the step made that figure a macro, `GB_TICKS_PER_T(gb)`,
which is `2 >> double_speed`, folded the three places that owed the PPU
its ticks into one helper (`owe()`) and removed two wrappers with a
single caller. The speed switch itself, the only new mechanism, lives
in `cgb.c`, which had the room. The bus ends the step at 993 lines.
What does not fit in the 7 left is step 13's side: SameBoy lands some
registers' writes on other T-cycles in double speed, and the landing
map is the part of the bus that would grow. Before step 13 adds a row
to it, the maintainer is asked whether that map moves to a unit of its
own with its own row; nothing was moved here.

**The switch** (SameBoy, `sm83_cpu.c:385-453`, `stop()`;
`timing.c:472-516`, `GB_advance_cycles()`). In CGB mode `KEY1` reads `$7E`,
bit 0 as written and bit 7 the speed, and only bit 0 is written
(`memory.c:718`); outside it the register reads `$FF`. `STOP` with bit 0 set clears it and arms the switch instead of
stopping. To double speed the speed changes 6 T-cycles later
(`speed_switch_countdown`), with one T-cycle withheld from everything
but the CPU's own clock (`speed_switch_freeze = 1`); to single speed it
changes at once, and 2 T-cycles are withheld when the LCD is on and
the switch lands off the phase the LCD was turned on at
(`double_speed_alignment & 7`), which puts the CPU back in step with
the dots. A switch that pauses withholds 5 instead, either way
(`sm83_cpu.c:431-434`). `gb_cgb_switch_run()` runs this a T-cycle at a time and is
called only while a switch or its pause is under way (`switching`), so
the bus's ordinary path pays nothing for it. A withheld T-cycle passes
for the CPU, the timer, the OAM DMA and the pause's count, and gives no
tick to the PPU nor to the core's count of time. `DIV` is reset by the
`STOP`, as on a DMG.

**The pause.** With no interrupt requested (`IE & IF & $1F` clear) the
CPU halts for `$20008` of its T-cycles
(`sm83_cpu.c:431-433`, `speed_switch_halt_countdown`), and a request
that comes during the pause ends it early (AGE's `caution/` ROMs). With
a request already pending there is no pause: `STOP` is one byte long
then, and the instructions run on. Measured in gb-c, where it follows
SameBoy clock by clock on the eight `speed-*` synthetic ROMs below:
from the start of `STOP` to the start of the next instruction a switch
to double speed takes 65,546 clocks of 4 MiHz as the core counts time
(8 and a pause of 65,538), and a switch back to single speed 131,079
(4 and a pause of `$20003`, the 5 withheld T-cycles not counted). **Pan Docs'
figure differs**: "Speed switch" gives 2,050 M-cycles, 8,200 T-cycles,
where SameBoy counts `$20008`, 131,080. gb-c follows SameBoy, and the
tests agree with it: AGE's `spsw-div`, `spsw-mode0` and
`spsw-stop-prefetch`, daid's `speed_switch_timing_div`, `_ly` and
`_stat` and docboy's `double_speed/core` all pass with it. The four
docboy ROMs that time the pause against `DIV`
(`speed_switch_to_double_duration_div_*`) are held out (D25) and were
not run.

**No odd tick outlives an instruction** (step 2's notes 2 and 3). The
pause is a whole number of clocks each way, and so is every instruction
across a switch: a unit test steps through both switches, with and
without a request, and checks the core's count of ticks is even at
every instruction's end (`state_round_trip`, `pause`). The joypad's
delay and the external bus's decay are stamped at the start of an
M-cycle, and the only writes that land early on a CGB are `BGP`, `OBP0`
and `OBP1`, 2 T-cycles, so on the CGB-E nothing the state holds is ever
an odd number of ticks. The state therefore keeps its clocks and gains
no half-clock byte; a time that would not fit is still refused on load.

**What follows the CPU's clock.** The timer counts the CPU's T-cycles,
so it runs twice as fast against the dots with no change but the
DIV-APU's bit, 12 in single speed and 13 in double
(`timing.c:284`). The OAM DMA copies a byte
each M-cycle of the CPU: `dma_owed` was already in T-cycles (step 2),
and the PPU's `dma_sync()` turns the dots it has run into them. The
general transfer takes 4 T-cycles a byte in double speed, 2 in single,
and has no trailing 2 T-cycles in double speed (`memory.c:1921`,
1983); step 14 has the HBlank transfer and the conflicts. The
APU's `gb_apu_count()` counts 8 MiHz ticks, so that SameSuite's `apu/`
ROMs, which switch to double speed before they measure, run: 18 of the
20 step 11 left pending pass with that alone. The other two read
`PCM12` and `PCM34` in double speed and stay pending for step 14, with
AGE's `spsw-ch2-lc-delay`, which gb-c already fails as SameBoy does.

**The line as a CPU in double speed reads it.** Step 6's seven deferred
ROMs repeat their checks in double speed, so the step brings in the
read side of the line, which SameBoy keys on `cgb_double_speed`:
`STAT` reads mode 3, and OAM and VRAM are locked, one dot longer at the
end of mode 3 (`display.c:2090-2103`); the palettes open 3 dots after
the last pixel, not 5 (2113-2121); the first line after the LCD turns
on locks VRAM from the start of its mode 3 (1698-1711); and OAM writes
lock 2 dots into the line (1767-1770). A dot of the PPU runs on the
first of its two ticks (`half_dot`): a CPU in double speed that reads
one tick into a dot sees that dot done, which is the reading SameBoy's
`GB_SLEEP` gives (step 2's measurement). Step 13 has the write side,
the `WY` comparison's phase (`display.c:513`, 1542, 1556) and a write
in mode 3 (`m3-bg-lcdc-ds`), and keeps the dot on its first tick
("Step 13 as built"). The cases SameBoy keys on `model <= CGB_C`
(1775, 532, 2224, 2232) are step 17's.

**The state.** Seven bytes, last in the CGB's block (`walk_speed()`,
`state_cgb.c`): the speed, the T-cycles to the change (at most 6, and 0
once in double speed), the T-cycles withheld (at most 5), the pause's
count in three bytes (at most `$20008`) and the LCD's phase (at most
7). `switching` is rebuilt on load, and the PPU's `half_dot` is cleared:
no instruction ends on it.

**Differences from SameBoy.**

1. *The change after exactly 6 T-cycles.* SameBoy toggles the speed
   when its countdown equals the cycles of an advance and otherwise
   subtracts them (`timing.c:497-505`), which is the same instant on
   every path `stop()` takes. Kind (a).
2. *The byte SameBoy's `STOP` copies.* When a switch pauses, SameBoy's
   `stop()` calls `GB_dma_run()` once more before it halts the CPU
   (`sm83_cpu.c:444`), with the cycles of the advance that has just run
   it still in `dma_cycles`: an OAM DMA under way copies one byte more
   than the CPU's clock gave it. gb-c copies a byte each M-cycle of the
   CPU and none for the `STOP` itself. docboy's `double_speed/dma`, a
   switch each way one M-cycle into a transfer, tells the two apart on
   the M-cycle OAM opens again: gb-c passes its 14 ROMs, SameBoy's
   CGB-E fails five (`speed_switch_to_double_during_dma_round1` and
   `_alt_round1`, `speed_switch_to_single_during_dma_round1`,
   `_alt_round1` and `_b_round1`), reading OAM one M-cycle early, and
   with that extra byte copied gb-c's trace is SameBoy's on all 14 and
   it fails the same five. Neither kind (a) nor (b): it moves away
   from SameBoy towards the hardware as docboy's ROMs show it, as
   step 10's lost byte did, and the maintainer chose it (2026-12-20).
3. *A dot on its first tick* is gb-c's stand-in for SameBoy's signed
   `display_cycles`. No ROM or comparison of this step tells them
   apart, nor of step 13, which keeps it. Kind (a).
4. *Mode 3 taken as 300 dots.* With objects on a line and no HBlank
   `STAT` interrupt enabled SameBoy runs mode 3 as one batch of 300
   dots until something reads the PPU (`mode3_batching_length`,
   `display.c:1471-1505`), and an OAM read from the DMA in that window
   sees OAM locked. It is SameBoy's bookkeeping, known since step 9;
   the `speed-dma` ROMs put no object on a line so as not to measure
   it. Kind (a).

**Tests.** `tests/unit/test_cgb_speed.c`, 17 cases, each citing its
source: `KEY1`; the pause each way, with a request pending, ended by a
request and with a button held, and the mode its first M-cycle notes
for an HBlank transfer's wake (`pause_notes_the_mode`; review of PR
#279, S1); the units (`cpu_clocked_units`,
`dots_per_t_cycle`, `dma_keeps_cpu_phase`, `pause_holds_dma`), which
turn red when `run_stretch()`, `run_now()`, `m_cycle_rest()` or the
DMA's count take the wrong one (step 2's note); the realignment with
the LCD; the dot on its first tick; the general transfer's time; the
line and the first line in double speed; and the state, round trip and
refusals. Eight synthetic ROMs (`tools/sameboy-compare/speed_rom.c`)
are compared with SameBoy's CGB-E instruction by instruction from
`$0000`, 1.5 million instructions each, with no divergence: a switch
each way once per frame at a delay swept one M-cycle at a time across
more than a line, reading `DIV`, `TIMA`, `LY`, `STAT` and `KEY1` after
it (`speed-switch`); the same with a request pending, with `IME` set,
woken early by the timer, and with the LCD off; a switch during an OAM
DMA, and with an interrupt (`speed-dma`, `speed-dma-irq`; neither
reads OAM on the M-cycle the transfer ends, so neither sees difference
2); and a general transfer in double speed (`speed-gdma`).
`dma-stat-ds` is step 9's `dma-stat` in double speed. Blargg
`cpu_instrs` on the CGB-E, which switches speed, shows no divergence in
100 million instructions from the handoff, and Blargg `interrupt_time`
passes.

**Mutations.** 43 mutants of the step's lines; 39 turn a unit test or a
ROM red. Four survive and are recorded for the steps that can see them.
Three need a picture in double speed with an OAM DMA under way, step
13's sweeps: `run_owed()` cutting its stretches at an M-cycle of single
speed, `dma_sync()` without the turn from dots into T-cycles, and the
switch changing speed without first running what is owed. One is the
time stamp `gb_apu_count()` gives the audio callback, which only the
audio comparison in double speed reads (step 14). A fifth,
`run_owed()`'s `early` in the wrong unit, is equivalent on the CGB-D
and E, where only the DMG palette registers land early and CGB mode
ignores them in double speed; step 17's family lands more of them
early and brings its test.

**The deferred ROMs and the three that fail as SameBoy does.** Step
6's seven pass or are settled: Blargg `cpu_instrs`, and AGE's
`oam-read-cgbE`, `oam-write-cgbBCE`, `vram-read-cgbBCE`,
`stat-int-dmgC-cgbBCE` and `stat-mode-cgbBCE` (which need 196 frames,
since a switch back pauses for nearly two; the budget is 400). The
seventh, `lcd-align-ly-cgbE`, fails, and so does `spsw-tima-cgbE`: on
both SameBoy's CGB-E logs "PPU odd mode, which is currently not
supported" (`sm83_cpu.c:412-417`), the half-dot offset between the CPU
and the PPU that a switch at an odd dot leaves on hardware, and fails
them; gb-c's trace is SameBoy's on each, instruction by instruction to
the verdict (`sameboy_compare_age_*`), so they are registered `EXPECT
fail` (topic 16). (The first one's failure turned out to be `LY` read as
it changes: "Step 21, before the review".) Mealybug's `hdma_timing-C` fails on SameBoy's E too;
gb-c differs from it there only in `SC`'s bit 1 read back, the fast
clock of step 15, and fails the same way: `EXPECT fail`. All three
leave the pending list, which keeps four ROMs: two of SameSuite's
`apu/` and `spsw-ch2-lc-delay` (step 14) and `m3-bg-lcdc-ds` (step 13).

**docboy's `double_speed/core`, `dma` and `interrupts`** (D20), 268
ROMs, registered as gate tests with no boot ROM: 254 pass. The 14 that
fail are in `interrupts`: a `STAT` or VBlank request aligned with the
`STOP` of a switch to double speed
(`speed_switch_to_double_interrupt_*_aligned_with_stop_*_round2`, 5)
and one raised while a switch meets an OAM DMA
(`..._during_dma_*_round1`, 9). They are the 14 SameBoy's CGB-E failed
in step 1's run, and from `$0000` with the boot ROM gb-c's trace is
SameBoy's on each for 3 million instructions, so they are registered
`EXPECT fail`. `double_speed/dma` is difference 2. `double_speed/ppu`
is step 13's, `double_speed/apu` step 14's, `double_speed/serial` step
15's; `double_speed/hdma` and `double_speed/timers` are held out.

**Speed** (D26) is read on the maintainer's machine; this step's run
there is in the pull request.

**For step 14: a general transfer during an OAM DMA** (review of PR
#279, S2). SameBoy writes every byte of a general transfer to OAM in
double speed while an OAM DMA runs (`dma_cycles_modulo == 2 ||
gb->cgb_double_speed`, `memory.c:1942`); gb-c asks only the DMA's
phase, which stays fixed through a transfer of 4 T-cycles a byte, so it
agrees only when the transfer starts on phase 2. The reviewer's ROM, an
OAM DMA from `$8000` started 40 M-cycles before `HDMA5` with OAM read
back, diverges at the first transfer in double speed, and in single
speed too, later, so part of it is step 10's source read during an OAM
DMA. Step 14 has the transfers' conflicts in double speed and starts
with that ROM; docboy's `double_speed/hdma` is held out and may meet
it.

**For step 13.** The PPU's signed balance of ticks in place of
`half_dot`; the write side in double speed and the landing map's home
(above); double-speed frame sweeps with an OAM DMA, which the three
surviving mutants wait for. **For step 14:** `PCM12` and `PCM34` read
in double speed, the audio comparison in double speed, the HBlank
transfer. **For step 15:** `SC`'s bit 1.

**Budgets after the step:** the bus 993 of 1,000; `cgb.c` and `cgb.h`
360 of 400; `state_cgb.c` and `state.h` 270 of 300; the DMA 555 of 600;
the PPU 2,681 of 4,000; the APU 1,961 of 2,500; the timer 291 of 500;
`state.c` 595 of 600 and the joypad 250 of 250, unchanged.

## Before step 13: the landing map leaves the bus

Step 12's review of the bus's design ends here. The map of where each
register's write lands in its M-cycle, by register and model (SameBoy's
`dmg_conflict_map`, `cgb_conflict_map` and `sgb_conflict_map`,
`sm83_cpu.c:30-82`, and the cases that read them, `:113-306`), moves out
of `bus.c` into a unit of its own, `src/core/write_land.c` and its
header, with a strict row of 400 lines (maintainer's decision,
2026-12-20). It is a refactor with no change of behaviour: the code moves
as it was, `land_write()` becomes `gb_land_write()`, and the bus exports
the three steps the map runs the M-cycle with, `gb_bus_run_owed()`,
`gb_bus_run_now()` and `gb_bus_cpu_write()` (`bus.h`): one-line
wrappers around `run_owed()`, `run_now()` and `cpu_write()`, which stay
`static` and keep their names, so the notes above that name them still
hold. The M-cycle around the write (`m_cycle_rest()`) and the dispatch's
push stay in the bus. Step 13 adds SameBoy's `cgb_double_conflict_map`
there.

**Speed.** The review of the move measured `gb-link-bench`, one DMG-B
core, a frame a call, 1,200 frames: with GCC 13 at `-O3` a loop of
register writes ran at 19.8-19.9x against `main`'s 20.8-21.1x, and a
loop with no writes at 24.1-24.5x against 25.5-26.1x, about 5% slower;
with Clang 18 at `-O3` the loss is under 1%. Most of it came from the
bus's own `run_owed()` and `run_now()` losing `static`, which changed
how GCC inlines the rest of `bus.c`; the wrappers keep them `static`
and recover about a third of the loss on the loop with no writes
(24.6-24.9x). The rest, a call into another translation unit, is
accepted; link-time optimization is left for phase 24's performance
work. D26 is read on the maintainer's Mac, with Apple Clang.

**Budgets after the move:** the bus 830 of 1,000; `write_land.c` and
`write_land.h` 220 of 400; every other row unchanged.

## Step 13 as built: the PPU's side of double speed

The step builds M9's second column on the CGB-E: where a write to the
PPU's registers lands in an M-cycle of double speed, and the PPU's
cases SameBoy keys on `cgb_double_speed` that step 12's read side left.
Code: `src/core/write_land.c` (the map), `src/core/ppu.c`.

**The landing map.** SameBoy's `cgb_double_conflict_map`
(`sm83_cpu.c:44-54`) has seven registers, and gb-c's map follows it
when `cgb.double_speed` is set:

| Register | SameBoy's case | In gb-c |
|---|---|---|
| `LCDC` | `LCDC_CGB_DOUBLE` (`:283-295`): the value with the old bits 0 and 7 two T-cycles early, then whole | two steps, a dot apart; the first dot also carries the `LCDC.4` glitch |
| `SCX` | `SCX_DMG_AND_CGB_DOUBLE` (`:296-300`) | lands 2 ticks early, as on a DMG |
| `STAT` | `STAT_CGB_DOUBLE` (`:301-309`): the old bit 3 kept for one T-cycle | the kept bit is 3, not single speed's 6 |
| `IF` | `WRITE_CPU` | unchanged |
| `LYC`, `WY`, `WX` | `READ_OLD` | written as the M-cycle starts; single speed's `WRITE_CPU` for `LYC` and `WX` is not double speed's |
| `NR10` | `NR10_CGB_DOUBLE` | step 17's, with the early models' sweep |

A register outside the map (`SCY`, the palettes' ports) lands as the
M-cycle starts too; on the CGB-C's family `SCY` lands with `SCX` ("Step
17, Gambatte: the pictures"). In double speed an M-cycle is 2 dots, so the CPU's
accesses only ever fall on one parity of dot.

**`half_dot` stays.** The dossier and step 12 expected the PPU's "dot
on its first tick" to give way to a signed balance of ticks, SameBoy's
`display_cycles`. It does not: with every landing of the map in, the 43
double-speed sweeps and the three trace ROMs below show no access that
tells the two apart, since the CPU reads and writes only at a tick
where both have run the same dots. `half_dot` is one byte of state that
is already in the CGB's block; a signed balance would be SameBoy's
bookkeeping under another name. Step 12's difference 3 is therefore
final, kind (a).

**The next line's mode 2 a dot later.** The `STAT` condition of the
next line's OAM scan is up from the line's last dot, not its last two
(`DOT_NEXT_OAM`, `LINE_DOTS - 1`; `display.c:2135-2138`). The double
speed `STAT` sweep showed it; single speed's ROMs do not tell the two
dots apart, since no access of theirs falls on dot 454 with the select
freshly written, and every verdict registered before stays
(`test_next_line_mode2`). Not measured: single speed after a switch
made with the LCD on, if that leaves the CPU's M-cycles on the other
phase of the line; step 12's switch ROMs still show no divergence
(review of PR #283, Q1). For the closing. *Corrected in step 17:* the
condition is up from the next line's first dot; see "Step 17, Gambatte:
the line's edges".

**The VRAM bus after mode 3.** The read of the dot after mode 3, which
mixes the fetcher's last address into the CPU's, is single speed's only
(`memory.c:316`, `else if (!gb->cgb_double_speed)`):
`gb_ppu_vram_bus_read()` asks the speed. The double-speed OAM DMA
sweeps from VRAM turned red without it.

**The `WY` comparison.** In double speed the window's `WY` check
compares with the line the `LY` comparator sees, as a DMG's does, and a
single-speed CGB's with the line being drawn (`display.c:512-515`);
`wy_check()` asks the speed (`test_wy_compares_the_line`). Only line
153 tells them apart, and the condition is cleared as it ends, so no
picture shows it. The phase of the check a `WY` or `LCDC` write
schedules is single speed's, the dots that are 3 modulo 4: SameBoy's
figure differs (`+ 6` against `+ 0`, `:1542-1547`), but so do its
clock's origin and where its CPU's writes stand, and each of the other
three phases differs from SameBoy on the `ds-window-lcdc5-3`,
`ds-window-wy-3` and `ds-objects-window-lcdc5` frames. A first reading
of SameBoy alone, writing `WY` at each half clock after `LY` changes
with no CPU, gave the dots that are 0 modulo 4, and the sweeps refuted
it: the phase is pinned by the frames, not by the formula
(`test_wy_check_phase`).

**Two cases with no mechanism, behind `GB_HACKS`** (maintainer's
decision, 2026-12-20; `docs/HACKS.md`, H4 and H5). The double-speed
trace ROMs reach two cases SameBoy keys on its PPU's state number:

- H4: a CGB's `LYC` write in a line's first two dots (dots 0 and 1;
  this step took 1 and 2, corrected in step 17)
  evaluates nothing, and the comparison is seen again as `LY` changes
  (`memory.c:1474-1480`, `display_state == 35`). It is not keyed on
  the speed, so
  it also moves single speed's landing by a dot there; a single-speed
  `LYC` and `STAT` sweep shows no divergence with it.
- H5: a double-speed `STAT` write that sets the mode 2 select a dot
  after the OAM scan starts requests the interrupt, in place of the
  write's own update, so the interrupt line stays up until mode 3
  starts (`memory.c:1568-1579`, "Annoying edge timing case";
  `stat_write_keeps_the_line_up`; review of PR #283, B1).

docboy's PPU has neither as a case of its own: it keeps the `LYC` flag
through the dots where the comparison is off (`ppu.cpp:536-542`,
634-651) and stores the selects as written (805-810, 3772-3774).
Without the hacks `ds-lyc-write` diverges at entry 1,150,027 and
`ds-stat-write` at 1,155,565, which the build without hacks expects.

**The `LCDC.4` glitch byte: one rule at both speeds** (maintainer's
decision, 2026-12-20). Step 7 follows AGE's `m3-bg-lcdc` pictures where
SameBoy's single speed fails them. In double speed SameBoy passes AGE's
`m3-bg-lcdc-ds` and so does gb-c with the same rule, AGE's and
docboy's (`sel_data`), at both speeds; but SameBoy's byte differs from
that rule's on `ds-objects-lcdc4`, a case AGE's picture does not reach
(frame 191, line 108, 4 pixels). The comparison goes on past the first
frame that differs (`frames --every-frame`) and is held to the sweep's
count, 322 of 1,700 frames and 2,487 pixels; step 7's single-speed
`objects-lcdc4`, which was held to its first frame alone, now to 1,218
frames and 14,698 pixels (review of PR #283, B2). A count does not say
what each pixel is: AGE's pictures judge that.

**The OAM DMA in double speed, and step 9's open question.** Four
double-speed variants of step 9's sweeps (`dma-ppu-rom-ds`, `-wram-ds`,
`-vram-ds`, `-halt-ds`) kill two of step 12's three surviving mutants.
They first differed from SameBoy, and the cause was the one behind
step 9's open question (`dma-ppu-vram`, frame 249): with objects on a
line and no HBlank `STAT` interrupt enabled, SameBoy draws the line in
one batch (`render_line`, `display.c:1166`; `mode3_batching_length`,
`:1471-1506`), which takes each object's X from OAM and not from what
the scan's bus held, so a scan that ran under an OAM DMA shows other
objects than SameBoy's own dot-by-dot path does. The sweeps now enable
`STAT`'s mode 0 interrupt (with `IME` clear) around the picture, which
keeps SameBoy on its dot-by-dot path, and all ten, the six of single
speed too, show no differing frame on the CGB-E, `dma-ppu-vram` with
them; the three that run on the DMG-B and the MGB keep their verdict.
Step 9's question is closed: it was SameBoy's shortcut, kind (a), and
step 12's difference 4 is the same one.

**An M-cycle with no access.** SameBoy advances the PPU and the DMA at
each access, and adds an M-cycle with no access (an internal cycle) to
the next access's advance, the PPU first: its OAM scan sees an OAM DMA
one M-cycle late after such a cycle. gb-c's `run_owed()` cuts a
stretch M-cycle by M-cycle while a transfer is active, as the hardware
runs both every cycle (Pan Docs, "OAM DMA Transfer"). Tried with the
sweeps' wait made of `ADD HL,HL`, which has such a cycle: with the cut
gb-c differs from SameBoy, and with the cut removed it matches on all
of them but `dma-ppu-vram-ds` (frame 212). The cut stays;
the sweeps wait with instructions that access the bus on every M-cycle,
where both agree, and a unit test holds the cut
(`test_scan_sees_each_m_cycle`). Kind (b) in the letter, towards the
hardware; the closing kept it.

**docboy.** `double_speed/ppu` is registered whole, 353 ROMs, all
passing; SameBoy fails one of them,
`single_speed_ppu_s3_px_round2`. The single-speed `ppu` family is
registered in step 21, by the maintainer's decision (2026-12-22): 285 of
322 pass, and the 37 that fail are `ly_bug_*`, on SameBoy too ("Step 21,
before the review").

**Differences from SameBoy.** Kind (a): `half_dot` for the signed
balance; the batched line (above). Kind (b): `ds-objects-lcdc4`'s byte
(the maintainer's choice, above); the M-cycle with no access (above).
Not a difference: docboy's `single_speed_ppu_s3_px_round2`, which gb-c
passes.

**Tests.** `tests/unit/test_cgb_mode3.c`
(`landings_in_double_speed`, the `WX` landing at each speed),
`test_cgb_line.c` (`write_landings` with and without hacks,
`next_line_mode2`, `stat_write_as_the_scan_starts`,
`wy_compares_the_line`, `wy_check_phase`), `test_ppu.c` (the VRAM read
after mode 3 at each speed), `test_cgb_dma.c`
(`scan_sees_each_m_cycle`) and `test_cgb_speed.c`
(`dma_keeps_cpu_phase`, each way). 43 "ds-" variants of the window and
object sweeps (`tools/sameboy-compare/ppu_rom.c`), 1,700 frames each
against SameBoy's CGB-E: 42 with no differing frame and
`ds-objects-lcdc4` held to its difference. Three trace ROMs
(`speed_rom.c`: `ds-stat-write`, `ds-if-write`, `ds-lyc-write`), a
write swept one M-cycle at a time across the line in double speed, 1.5
million instructions each with no divergence. AGE's `m3-bg-lcdc-ds`
leaves the pending list.

**Mutations.** Sixteen: the map's rows one at a time (no early landing,
`SCX` not early, `LCDC` whole in one step, `STAT`'s kept bit, `LYC` and
`WX` as in single speed), the next line's dot, the VRAM read at either
speed, each hack's window, `run_owed()`'s cut at a
single-speed M-cycle and with no cut, `dma_sync()` without its turn of
dots into T-cycles, and the `WY` check's phase; fifteen turn a test or
a comparison red. The survivor is step 12's third: `gb_cgb_switch_run()`
changing speed without first running what is owed. What is owed there
is the PPU's ticks alone, which are not counted in T-cycles, so nothing
changes (the review of PR #283 found four more, guards of the two
hacks: two were dead code, the first line after the LCD turns on
starting past those dots, and left; H4's visible-line guard changed
nothing a probe of every line and dot could see, and left; H5's has a
test now); step 14's audio comparison in double speed is where owed
T-cycles of the APU would show, and it is noted there.

**For step 14.** The general transfer during an OAM DMA in double speed
(the reviewer's ROM of step 12); the audio comparison in double speed;
the surviving mutant. **For step 17:** `NR10`'s double-speed landing.

**Budgets after the step:** `write_land.c` and its header 243 of 400;
the PPU 2,723 of 4,000; the bus 835 of 1,000; the rest unchanged.
Hacks: 5.

## Step 14 as built: HDMA and the APU in double speed

The step is M10's and M11's double-speed side on the CGB-E: the VRAM
DMA with the CPU at 8 MiHz, and the cases of SameBoy's `apu.c` that an
APU cycle of one M-cycle reaches. Code: `src/core/apu.c`, `timer.c`
(two calls) and `state_cgb.c`; `dma.c` does not change.

**The VRAM DMA needed no code.** Step 12 had already given the
transfer 4 T-cycles a byte and no trailing wait in double speed
(`memory.c:1921`, 1983). What the step adds is the evidence: step 10's
nine synthetic ROMs again in double speed ("-ds", the delay swept over
256 M-cycles, more than a line's 228), and a new pair, `hdma-dma-vram`
and its "-ds", the ROM the review of PR #279 asked for: an OAM DMA
from `$8000`, the block the general transfer writes, started before
the delay, so the transfer starts on each of the OAM DMA's M-cycles
and OAM is read back. None diverges from SameBoy's CGB-E from `$0000`.
SameBoy writes every byte of the transfer to OAM in double speed
(`dma_cycles_modulo == 2 || gb->cgb_double_speed`, `:1942`); gb-c asks
the OAM DMA's phase alone, and that is the same rule: a byte takes one
M-cycle there, the transfer starts on the CPU's M-cycle, and so each
byte is read with the OAM DMA 2 T-cycles into its step. The divergence
the review saw in single speed does not show either: `hdma-dma-vram`
runs 12,000,000 instructions at each speed with none.

**The envelope's step waits for the counter** (M11;
`GB_apu_div_event()`, 736-738; `timers_run()`, `timing.c:318-321`). In
double speed a CGB-D's and E's frame sequencer event does not step the
armed envelopes: it leaves the step pending, and the system counter
runs it after its next step, an M-cycle later. A `DIV` write starts
the counter's own steps over (`memory.c:1583-1589`), so a pending step
then comes after the second step that follows. gb-c holds it as a
count, `env_pending`: the event sets 1, a `DIV` write that finds it
makes it 2, `gb_timer_m_cycle()` counts it down and steps the
envelopes at 0, and turning the APU off drops it with the rest of the
APU's state.

**`NR10` on the odd APU cycle** (`nr10_write_glitch`, 1282-1288). On
a CGB-D and E a shift written over a shift of 0 with `lf_div` clear,
the odd 2 MiHz cycle, steps the calculation's countdown once when it
is above 1.

**CH4's start on its four alignments** (`prepare_noise_start()`,
1293-1437). In single speed the APU counts in pairs and a start falls
on an even alignment of CH4's 2 MiHz clock; in double speed it falls
on any of the four, and the countdown to the first step follows the
divisor, the alignment and whether the counter ran on in the
background (1317-1320, 1348-1371). Those are the D's and E's branches;
the ones SameBoy keys on the CGB-C and older are step 17's.

**Two hacks, H6 and H7** (D18; `docs/HACKS.md`; the maintainer's
decisions, 2026-12-21). H6 is SameBoy's step back of the duty position
on an `NRx4` write that leaves period `$7xx` beside a duty step
(1913-1929), which its own comment calls a hack around write timing
that is not exact to the T-cycle; SameSuite's
`channel_1_freq_change_timing-cgbDE` fails its double-speed row
without it. It needs one byte of state a channel, `did_tick`: a duty
step has come since the trigger. H7 is the LFSR left at `$0055` by a
start of a playing CH4 with divisor 0 on alignment 3 (1428-1432), a
number SameBoy measured and does not explain; the double-speed audio
comparison of the synthetic noise ROM differs without it. docboy's
ROMs do not settle either: H6 gains two of its ROMs and loses three,
H7 gains 14 `round1` ROMs and loses their 14 `round2` twins, in each
case to SameBoy's verdicts. The maintainer approved H7 first on a
figure this thread gave wrong (28 ROMs gained) and again with the
right one.

**The audio comparison in double speed, and its clock.** The four
synthetic APU ROMs take a suffix: "-ds" switches to double speed before
anything else, "-rt" switches there and back. SameBoy's sample count
then runs ahead of the clock: while its `speed_switch_freeze` holds
the clock, 5 T-cycles of the faster speed, the timers and the sample
counter still run, less one `DIV` step that straddles the change, so a
paused switch to double speed leaves the count 4 clocks ahead and one
back to single speed 5 more. `tools/sameboy-compare/sameboy_side.c`
takes them off the time stamp of each change. Kind (a): the tool's
reading of SameBoy's bookkeeping; the trace comparisons, which read
the clock itself, never showed it. A third ROM, `apu-div`, writes
`DIV` a little under and over one event apart with an envelope at pace
1, at each speed: it is the one comparison that reaches the pending
step's restart.

**AGE `spsw-ch2-lc-delay-cgbBCE` fails as on SameBoy** (the
maintainer's decision, 2026-12-21). The ROM measures CH2's length
counter after a switch to double speed and expects it one M-cycle
late, the delay toggling with each switch; AGE's own emulator carries
a flag for it and neither SameBoy nor docboy models it. gb-c fails the
same rows SameBoy does (1, 2, 3, 7 and 8), registered `EXPECT fail`
with a comparison pinned at no divergence over the whole run (228,377
instructions from the handoff).

**docboy `double_speed/apu`** (D20), 2,770 ROMs, registered `gate` by
channel, with no boot ROM:

| Family | ROMs | gb-c fails | of those SameBoy fails |
|---|---|---|---|
| `double_speed/apu/ch1` | 613 | 115 | 115 |
| `double_speed/apu/ch2` | 63 | 0 | — |
| `double_speed/apu/ch3` | 169 | 0 | — |
| `double_speed/apu/ch4` | 1,925 | 127 | 127 |

The 242 failures are `EXPECT fail` (17 of them only with `GB_HACKS`,
the hacks' lists), and each was compared with SameBoy's CGB-E from
`$0000` for 2,000,000 instructions with no divergence, as were 855 of
the ROMs that pass. Three ROMs pass here that step 1's run of SameBoy,
taken with the boot ROM, failed; from `$0000` their traces match
SameBoy's to the end, so the verdict follows the phase the boot ROM
leaves. `double_speed/hdma` and
`double_speed/timers` stay held out, and `apu/ch4` with them.

**SameSuite.** The two `apu/` ROMs step 12 left pending pass:
`channel_4_align` by mechanism, `channel_1_freq_change_timing-cgbDE`
with H6. The pending list is empty.

**Differences from SameBoy.** Kind (a): the audio tool's clock
(above); `env_pending` as a count where SameBoy has a flag and its
counter's state machine. Kind (b): none new. Carried over, not new: a
byte of a VRAM DMA that meets the PPU's read in mode 3 is lost at
either speed (step 10's decision), where SameBoy writes it to a mixed
address, in double speed on every model; no ROM registered here reads
such a byte back in double speed, and docboy's held-out
`double_speed/hdma` may. Towards the hardware and away from neither
emulator: AGE's length delay (above), for the closing. docboy says an
OAM DMA takes a general transfer's bytes "once each two bytes" at
either speed; gb-c follows SameBoy.

**Save states.** The CGB's block gains 3 bytes: `env_pending` (0 to 2)
and each pulse channel's `did_tick`. A DMG family model's state keeps
its bytes and clears them on load.

**Tests.** `tests/unit/test_cgb_apu_ds.c`, eight cases
(`envelope_step_waits`, `_after_div_write`, `_pending_state`,
`nr10_on_the_odd_cycle`, `noise_start_alignment`,
`noise_start_counter`, `nrx4_step_back`, `did_tick`);
`test_hdma_hblank.c`'s OAM DMA case in double speed (16 bytes to OAM, a
block of 34 clocks after the fetch); `test_state.c`'s layout and
refusals. Comparisons with SameBoy's CGB-E: eleven trace ROMs
(`hdma-dma-vram` and the ten "-ds"), fifteen audio ROMs (the four
synthetic ROMs' "-ds" and "-rt", and `apu-div` at each speed) with no
difference, and AGE's pin. The build without hacks passes with the
expectations above: the two noise comparisons held to their first
difference (changes 3,031 and 3,039), SameSuite's ROM and docboy's
lists swapped.

**Mutations.** Fifteen of the APU's lines: every one turns a unit test
red, and ten of them a ROM or a comparison too; the pending step's
restart on a `DIV` write and its count died only in the unit test
until `apu-div` was added, which kills both against SameBoy. Four of
the transfer's double-speed lines (the wait, the trailing wait, the
OAM write's phase, the OAM write itself): all four diverge on the
"-ds" ROMs, and the unit test sees them too. Of the earlier steps'
survivors, the time stamp `gb_apu_count()` gives the audio callback
now turns `apu-pulse-ds` red. The speed switch changing speed without
first running what is owed (`gb_cgb_switch_run()`) still changes
nothing, in sound either: the APU owes ticks of 8 MiHz and the OAM DMA
T-cycles of the CPU, and neither unit depends on the speed. It is an
equivalent mutant, and the call stays as the plain reading.

**For step 15:** `SC`'s bit 1; SameSuite's two ROMs diverge from
SameBoy's trace only there, after their verdict. **For step 17:** the
CGB-C's and older models' branches of `prepare_noise_start()` and of
the `NRx4` case (`sample_countdown & 1`), `NR10`'s double-speed
landing, the `PCM12`/`PCM34` masks.

**Budgets after the step:** the APU 2,053 of 2,500; the timer 293 of
500; `state_cgb.c` 278 of 300; `dma.c` 555 of 600, unchanged. Hacks: 7.

## Step 15 as built: the fast serial clock and two linked CGBs

**The clock** (M12, D14). `SC` bit 1 in CGB mode moves the internal
clock from counter bit 7 to bit 2: `serial.c` picks the bit at each
falling edge the counter reports, from `SC`'s bit 1 and the mode, and
the timer reports the falls of both bits (`timer.c`). The counter
counts the CPU's cycles, so double speed doubles both clocks: a bit
every 512, 256, 16 and 8 clocks of 4 MiHz, Pan Docs' 8,192, 16,384,
262,144 and 524,288 Hz. A CGB keeps bit 1 in `SC`, forced to 1 out of
CGB mode (SameBoy `memory.c:1747-1756`), and its `SC` reads `$7E`
after the boot ROM with bit 1 set (`gb.c:1743`); a DMG keeps none, so
a DMG family model's state keeps its bytes and its committed digests.
`tests/unit/test_cgb_serial.c` times the eight bits of a byte at each
of the four rates, compatibility mode and a DMG writing `$83`, and
`SC` as read: four of its seven cases fail before the change.

**The link library.** `gb_link_init()` accepts the CGB models. A
general transfer stops the CPU from the write to `HDMA5` to its last
byte, so the step that starts one of 2,048 bytes is 4,112 clocks long
with `LDH` in single speed and 4,104 in double, measured: 4,100 past
its instruction. The library's lead then left the range its state's
load accepts, the longest step of phase 14, 114 clocks, and a session
saved there could not be loaded back
(`test_link`, "a general transfer is one long step", red before). The
bound is now 4 + 2 × 2,048 + 24 = 4,124 clocks; the state's version
stays 2, since the range only widens and every earlier state loads.

**Two consoles at different speeds** (phase-14.md, difference 9). The
lead counts clocks, which a CGB's double speed does not change: the
two pairs with the consoles at different speeds agree with two linked
SameBoys, whose offset weights each console's clock rate, the same
for a CGB at either speed. M12's inference is measured, and the
library needs no weighting.

**The comparison.** `sameboy-compare link` compares a CGB's pictures
as 15-bit colours, as `frames` compares one console's (D10), with the
digest over both bytes of each colour; a DMG's stay shades and keep
their digests. `--reference` and `--output` are shades, so a CGB is
refused there (`sameboy_link_refuses_a_cgb_reference`, in place of
`sameboy_link_refuses_cgb_pictures`). Seven synthetic pairs
(`link_rom.h`) run on two CGB-Es with `cgbE_boot.bin`: the normal and
the fast clock in single speed and in double, the master moving from
one to the other in the middle of a byte and the slave writing `$82`;
two pairs with the consoles at different speeds, the master in double
speed and in single; and a DMG cartridge in compatibility mode writing
`$83`. Each is registered three times, as phase 14's: against itself,
against two SameBoys with no cable (each diverges) and against gb-c,
130,000 entries, past the last round of every pair and the pause of
each switch: no divergence on either trace. The fast pair and the
compatibility pair are also compared picture by picture for 300 frames
from power-on, through the boot ROM's logo: no difference. With the
clock left on bit 7 the fast pairs diverge within 70 entries and the
normal ones at the master's switch, near entry 4,930; with the mode
not read the compatibility pair diverges at entry 61; the unit test
fails on both.

**Tests registered.** docboy's `serial` (17) and `double_speed/serial`
(4), the SC read back and transfers on both clocks at both speeds:
all 21 pass, as on SameBoy's CGB-E; 13 fail before. Three ROMs whose
traces left SameBoy's only at `SC`'s bit 1, after their verdict
("Step 12 as built", "Step 14 as built"), now trace from `$0000` to
their end with no divergence and are registered so: Mealybug's
`hdma_timing-C`, still `EXPECT fail` as on SameBoy, and SameSuite's
`channel_4_align` and `channel_1_freq_change_timing-cgbDE`.

**The bench.** `gb-link-bench` takes the model, `dmg-b` or `cgb-e`, as
its fifth argument, for D26's two linked CGBs in double speed, read on
the maintainer's machine.

**Differences from SameBoy.** Kind (a): the clock select is read from
`SC` where SameBoy keeps `serial_mask`, set at each `SC` write; the two
differ only before the first write, when bit 1 reads 1 and SameBoy's
clock is the normal one, which no transfer sees, since the write that
starts one drives the stage low first. Kind (b): none.

**Budgets after the step:** the serial port 228 of 500; the timer 295
of 500; the link library 338 of 400.

## Step 16 as built: the CGB-D

The CGB-D is the E with its differences (D3), each where SameBoy
`ea667ad7` puts it ("Evidence: differences by revision, as SameBoy has
them", "CGB-D alone", and the sites where SameBoy tells the E from the
D). `gb_init()` accepts `GB_MODEL_CGB_D`; `gb_is_cgb_e()` (`cgb.c`)
names the E where a mechanism is the E's alone, and every predicate
that asks for a CGB keeps giving the D what it gives the E. What the
D shares with the E against the C and earlier (line 153, `STAT` bit 2,
the fetcher's Y, the palette writes in mode 3, the OAM edges, `PCM12`
and `PCM34`, the APU's ≤ C cases) is already the E's, and the
early family gets its own in step 17.

**What the D does apart from the E**, each with a test that is red
without it:

- **Power-on RAM** (`gb.c`, `power_on_ram`; SameBoy `gb.c:1456-1513`):
  each WRAM byte is a random draw ANDed with a second where address
  bit 11 is set and ORed with one where it is clear; HRAM stays plain.
  `test_power_on_ram` compares the D's whole WRAM, HRAM and `$FE00`-
  `$FEFF` with SameBoy's.
- **`$FEA0`-`$FEFF`** (`cgb.c`, `gb_cgb_fea0`; `bus.c`; SameBoy
  `memory.c:513-517`, `:1340-1345`): 96 bytes of RAM, an address from
  `$FEC0` on reaching the byte of its low nibble at `$FEFx`, locked as
  OAM is and written by neither the CPU nor the VRAM DMA while an OAM
  DMA runs; the E keeps none. Its bytes start random, after WRAM and
  HRAM, and the D's state stores them at the end of the CGB block
  (`state_cgb.c`), so the E's and the DMG family's states keep their
  bytes. `test_cgb`, `oam_tail_d`; `test_state`'s layout.
- **`RP`** (`cgb.c`; SameBoy `memory.c:725-727`): bit 4 reads 1 on
  every model but the E. The two post-boot dumps of SameBoy's D
  (`post-boot-cgbd-dmg.txt`, `-cgb.txt`) differ from the E's at `RP`
  and at the palettes the boot ROM's PRNG leaves, nothing else.
- **A VRAM read on the dot after mode 3** (`ppu.c`,
  `gb_ppu_vram_bus_read`; SameBoy `memory.c:322-329`): the D returns
  the byte on the PPU's bus without latching the CPU's; the E latches
  it. `test_cgb_dma`, the VRAM reads after mode 3.
- **The OAM scan with the CPU halted during an OAM DMA** (`ppu.c`,
  `scan_oam`; SameBoy `display.c:621-629`): models before the E select
  no object. `test_ppu`, `cgb_d_halted_dma_selects_no_object`.
- **A CPU write the OAM DMA takes below `$A000`** (`dma.c`,
  `gb_dma_cpu_write`; SameBoy `memory.c:1867`): the D writes `$00` and
  the write is lost; on the E it lands. `test_cgb_dma`.
- **The VRAM DMA's bytes for `$FEA0` and above while an OAM DMA runs**
  (`dma.c`, `hdma_oam_write`): they reach the D's RAM, where the E has
  none. `test_hdma_hblank`.
- **Channel 1's restart hold** (`apu.c`; SameBoy `apu.c:2019`): the
  DMG's, two clocks shorter than the E's. `test_cgb_apu`; on the D the
  trace of SameSuite's `channel_1_sweep_restart_2` leaves SameBoy's at
  entry 1,266,074 with the E's hold.
- **`NR43` writes whose selection ends high**: SameBoy's CGB-D maps,
  behind `GB_HACKS` as H8 (`docs/HACKS.md`); H3, the E's, is now the
  E's alone.

**Left out, by decision.** The CGB-D's own `LCDC.4` glitch, which
SameBoy draws from Mealybug's document (`display.c:874-895`): the D
reads the tile index as the E does, since the DMG-B photographs and
AGE's pictures show that byte and nothing taken on a D shows `$00`
(maintainer's decision, 2026-12-21). `objects-lcdc4` and
`ds-objects-lcdc4` are held to their difference on the D.

**Measured against SameBoy's CGB-D.** `sameboy-compare` takes
`--model cgb-d` with `cgb_boot.bin`, the boot ROM the B, C and D share.
The boot ROM from `$0000` with each kind of cartridge and the handoff
after each licensee show no divergence. Every comparison registered on
the E, 237 of them, was run once on the D: 230 give the E's verdict;
of the rest, the two post-boot dumps are the D's own files, the two
`LCDC.4` ROMs keep the difference above, and the three noise ROMs
differ without H8 and match with it. Those that read what the D does
apart from the E, or hold its boot ROM, are registered on the D (41,
`tests/sameboy-compare/cgb.cmake`, "Step 16"), with the two Mealybug
pictures below held to SameBoy's D frame by frame.

**The ROM lists.** Every test D11 registers on the D runs (210): all
pass but four, each failing as on SameBoy's D, registered `EXPECT
fail`: Mealybug's `m3_lcdc_obj_size_change_scx` and
`m3_wx_4_change_sprites` against their `_cgb_d` pictures (15 and 10
pixels off on SameBoy's D, as on its E, where D11 already left them
out); `hdma_timing-C`, as on the E; and SameSuite's
`channel_1_sweep_restart_2`, which needs the E's hold (maintainer's
decision, 2026-12-21). `cgb-d` leaves `GB_ROM_PENDING_MODELS`.

**Mutants.** Thirteen, on each mechanism above (the WRAM pattern's
AND and OR swapped; the RAM's read, write, lock and mask; `RP`; the
latch; the halted scan; the lost write; the VRAM DMA's byte; the hold;
the state's bytes) and on `gb_is_cgb_e()` itself, all killed by the
unit tests or the comparisons on the D; H8 by the build without hacks.

**Differences from SameBoy.** Kind (b): the `LCDC.4` glitch above.
Kind (a): none. The VRAM DMA byte lost to the PPU in mode 3 (step 10)
is lost on SameBoy's D as well, so the D matches SameBoy there.

**Budgets after the step:** the CGB's registers 388 of 400; its state
280 of 300; the APU 2,132 of 2,500; the DMA 568 of 600; the bus 846
of 1,000; the PPU 2,725 of 4,000.

## Step 17 as built: the CGB-C

The CGB-C is the first model of the early family, the CGB-C, B (and A)
and 0, which SameBoy `ea667ad7` names `model <= GB_MODEL_CGB_C` and
which keeps much of the DMG's behaviour that the CGB-D changed
("Evidence: differences by revision, as SameBoy has them", "CGB-0 to C
(≤ C) against D and later"). `gb_init()` accepts `GB_MODEL_CGB_C`, at
the CGB's clock; `gb_is_cgb_early()` (`cgb.c`) names the family, and
the APU's and the PPU's `cgb_de()` helpers, which steps 11 and 16 gave
every CGB, now ask for a CGB outside it. So every branch SameBoy keys
on the D and E against the C and older now takes the C's side without
a check of its own; the cases below are those where the C does
something neither the D nor a DMG does, or where a test was missing.
The B and 0 stay in `GB_ROM_PENDING_MODELS` until step 18, though the
predicate already names them.

**What the C does apart from the D**, each with a test that is red
without it:

- **Power-on RAM** (`gb.c`, `power_on_ram`; SameBoy `gb.c:1456-1513`):
  WRAM is 0 where address bits 3 and 11 differ, with no draw, and the
  OR of five draws elsewhere. `sameboy_power_on_ram@cgb-c`.
- **`$FEA0`-`$FEFF`** (`cgb.c`, `gb_cgb_fea0`; SameBoy
  `memory.c:518-524`, `:1337-1348`): the D's 96 bytes of RAM, with
  address bits 3 and 4 ignored, so `$FEA8`, `$FEB0` and `$FEB8` reach
  `$FEA0`; the state keeps them as the D's does. `test_cgb`,
  `oam_tail_c`; `test_state`'s layout.
- **Line 153 and `STAT` bit 2** (`ppu.c`; SameBoy `display.c:532`,
  `:2222-2232`): `LY` reads 0 earlier in single speed, `LY`=`LYC` then
  compares with nothing and clears the bit; the events of the last line
  are the DMG's. In double speed the C keeps the D's comparison.
  `test_cgb_line`, `cgb_c_line`.
- **OAM's locks at the edges** (`ppu.c`, `gb_ppu_locks`; SameBoy
  `display.c:1775`, `:2093`): no read lock on the first dot of mode 0
  in single speed, and none at the start of mode 2 in double speed.
  `test_cgb_line`, `cgb_c_line`.
- **The fetcher's Y** (`ppu.c`, `tile_row_addr`; SameBoy
  `display.c:945-948`; Pan Docs, "Scrolling"): read again for each bit
  plane, as on a DMG. `test_cgb_mode3`, `row_is_kept`.
- **A palette written in mode 3** (`write_land.c`; SameBoy
  `sm83_cpu.c:205-216`): lands one clock before its M-cycle, not two.
  `test_cgb_mode3`, `landings_on_cgb_c`.
- **A VRAM read on the dot after mode 3** (`ppu.c`,
  `gb_ppu_vram_bus_read`; SameBoy `memory.c:318-320`): `$00` at an
  address with bit 12 set when the fetcher's last tile data address has
  it clear. `test_ppu`, `cgb_vram_read_after_mode_3`.
- **`PCM12` and `PCM34`** (`apu.c`, `mask_pcm`; SameBoy
  `memory.c:637-646`, `apu.c:1040-1042`, `:1128-1130`): a channel that
  steps from a level of 0 on the last cycle the read runs reads its old
  level, 0: a pulse channel on its duty step, CH4 on a counter step in
  single speed. SameSuite's `channel_1_freq_change_timing-cgb0BC`, the
  C's own test, needs it; `test_cgb_apu`, `pcm_mask`.
- **The APU's ≤ C cases** (`apu.c`): the `NRx2` write through `$FF`,
  `NR10`'s negate flag taken as used, the `NR30` byte when the wave was
  just read, the `NR43` write through `$FF` with the counter ORed with
  its neighbour, the sweep's reload timer (`apu.c:2003`), the delay to
  a pulse channel's first step in double speed (`:1954`), `NR10`'s
  write glitches in double speed (`:1250-1270`), CH4's countdowns on a
  trigger (`:1321-1423`), and the envelopes, which step on the frame
  sequencer's event in double speed as on a DMG (`:736`). The DMG's
  feedback latch stays the DMG's: the C clocks its LFSR with the
  feedback of the instant (`clock_lfsr()`).
- **The `NRx4` step back** (`apu.c`, `nrx4_step_back`, H6; SameBoy
  `apu.c:1913-1929`): on the C only with an odd countdown. SameSuite's
  ROM passes without it, but the C's audio then leaves SameBoy's in
  either speed, so the hack covers the C (maintainer's decision,
  2026-12-22). `test_cgb_apu_ds`, `nrx4_step_back`;
  `sameboy_audio_apu-nrx4@cgb-c`.

**Found by the independent review, on older models too.**

- **A program's write to `$FEA0`-`$FEFF`** was lost on the D (step 16)
  and the C: the CPU's write takes `oam_bug.c`'s path, which dropped it,
  and the unit tests wrote through `gb_bus_write()`. The path now stores
  it with `gb_cgb_oam_store()`, which HDMA's write shares. `test_cgb`,
  `oam_tail_cpu_write`.
- **The sweep in double speed**, on every CGB: a busy sweep cut the run
  into steps of 2 APU cycles, two M-cycles there, where SameBoy runs the
  APU at every advance (`apu.c:898`), so the trigger's hold could cover
  a calculation it had ended before. The step is now an M-cycle's.
  `test_cgb_apu_ds`, `sweep_steps`; `sameboy_audio_apu-sweep-ds`.

**Left as it is, at the closing.** After a round trip through double speed,
SameBoy's audio stamps the sweep's stop of CH1 one sample, 2 clocks,
later than gb-c, on the E, D and C alike (`apu-sweep-rt`). A trace that
reads `NR52` 16 times after each write shows no divergence, so no read
at M-cycle grain sees it; whether it is SameBoy's sample bookkeeping or
the APU's phase after the switch is not settled. The maintainer left it
on 2026-12-23.

**Left out, with the reason.**

- **`NR10`'s corruption table** (`apu.c:1229-1248`): a write with the
  timer at 1 and `lf_div` clear in double speed corrupts the countdown
  by a table its author calls "instance-specific", listing six units
  that disagree. Out under D18: no registered test needs it.
- **The `PCM12`/`PCM34` mask on an envelope step in double speed**
  (`apu.c:577-598`, `:624`): SameBoy clears its mask at every CPU
  advance ("sort of hacky", `timing.c:490`), so the mask lasts until
  the end of the M-cycle the envelope steps in, a window gb-c's runs do
  not have; gb-c clears its mask at every run of the APU, so a step
  that ends a run the frame sequencer starts within the read's M-cycle
  masks in SameBoy and not here. No test registered on the C reads
  either case (SameSuite's `channel_1_nrx2_speed_change` is not
  registered on the C, D11).
- **`NR10`'s double-speed landing** (step 13's map, "For step 17"):
  SameBoy's `GB_CONFLICT_NR10` sets `square_sweep_disable_stepping`
  (`sm83_cpu.c:310`), which nothing reads at `ea667ad7`: no behaviour.
- **The C's `STOP`** that vibeEmu ends with an immediate interrupt
  ("Before step 18"): no test registered on the C reaches it.

**Measured against SameBoy's CGB-C.** `sameboy-compare` takes
`--model cgb-c` with `cgb_boot.bin`. The post-boot dumps are the D's
but for the palette memories the power-on draws leave. Every
comparison registered on the E, 237 of them, was run once on the C: 235
give the E's verdict, and `objects-lcdc4` and `ds-objects-lcdc4` keep
the E's difference to the pixel (step 13's `LCDC.4` byte). Those that
hold the C's boot ROM, handoff and APU, and those that read what it
does apart from the D, are registered on the C (58,
`tests/sameboy-compare/cgb.cmake`, "Step 17"); built without
`GB_HACKS` the two noise ROMs in double speed report the E's first
difference (H7, which every CGB takes).

**The ROM lists.** Every test D11 registers on the C runs. All pass
but eleven, each failing as on SameBoy's C, registered `EXPECT fail`:

- AGE's `lcd-align-ly-cgbBC`, `spsw-tima-cgbBC`,
  `spsw-interrupts-cgbBC`, `stat-mode-ncmBC` and `stat-mode-dmgC-cgbBC`,
  the "odd mode" SameBoy leaves out ("Before step 18"), and
  `spsw-ch2-lc-delay-cgbBCE`, as on the E: SameBoy's C fails each, and
  gb-c's trace from `$0000` shows no divergence from it to the ROM's
  end (maintainer's decision, 2026-12-22). vibeEmu's model of the odd
  mode stays a candidate to read, never one to follow, until a hardware
  source backs it. (`lcd-align-ly-cgbBC` failed for another reason, `LY`
  read as it changes, and passes since "Step 21: LY read as it changes".)
- Mealybug's `m3_lcdc_obj_size_change_scx` and `m3_wx_4_change_sprites`
  against their `_cgb_c` pictures, with no frame differing from
  SameBoy's C in 600; and `m3_lcdc_tile_sel_change2` and
  `m3_lcdc_tile_sel_win_change2`, 93 pixels off on the C, D and E
  alike: the byte `LCDC.4`'s change shows, which step 13 settled for
  every CGB with one rule (maintainer's decision); SameBoy's C is
  further off, and the two are held to their first differing frame.
- Mealybug's `hdma_timing-C`, as on the E and D.

`cgb-c` leaves `GB_ROM_PENDING_MODELS`. AGE's DMG-C ROMs named for the
CGB-B and C run up to 195 frames on a CGB, the speed switches' pauses
included, so their budget there is 400 frames, as `cgb.cmake`'s AGE
ROMs have. Gambatte's `cgb04c` results (D21) are registered family by
family in the pull requests that follow this one, with Gambatte's
colour rule.

**Mutants.** Twenty-eight, each turning one guard of the early family
back to the D's or the DMG's (the APU's ≤ C branches one by one, CH4's
six countdown cases, `NR10`'s three double-speed paths, the sweep's
reload, the negate flag, the line's four cases and the two locks), and
eight on the `PCM` mask. The unit tests, the ROMs on the C or the
comparisons on the C kill all but one, which was equivalent, so its
guard is gone: the DMG's feedback latch, which no CGB reads, is no
longer kept from the C's `NR43` writes.

**Differences from SameBoy.** Kind (b): the envelope's `PCM` mask in
double speed and the mask's window, and `NR10`'s corruption table, both
above; no registered test reads either, though random `NR10` writes in
double speed do reach the table. Kind (a): none.

**Budgets after the step:** the CGB's registers 400 of 400, full,
which step 18 meets first; its state 280 of 300; the APU 2,203 of
2,500; the DMA 575 of 600; the bus 844 of 1,000; the PPU 2,843 of
4,000; the write landing 260 of 400.

### Step 17, Gambatte: the line's edges

The first part of D21. Gambatte's 3,154 `cgb04c` results and its 255
pictures ran on gb-c's CGB-C and on SameBoy's, 201 frames from the boot
ROM and 15 from the post-boot state, with the same verdict either way.
2,982 pass on both, 394 fail on both, 17 failed on gb-c alone and 16 on
SameBoy alone. The 394 are registered and read by family with the lists;
the 17 are every CGB's, not the C's, and are these, each located by
tracing both cores to the first access that differs:

- **A line's mode 2 condition rises on its first dot, 0**, not on the
  last line's last (`start_line`; `display.c:2135-2139`, the wait of 2
  dots to the line's end, then `mode_for_interrupt = 2`). Step 13 had
  put it on dot 455. Four ROMs: `m0enable/late_enable_1` and
  `m2enable/late_enable_m0disable_1`, `m2_late_m0disable_1` and
  `lyc1_m2irq_late_lyc255_ds_1`.
- **The mode 0 condition is up on the dot `STAT` first reads mode 0** in
  single speed, with the interrupt line updated a dot later (`mode3_end`;
  `:2090-2092`). Two: `m0enable/lycdisable_ff41_2`, `_ff45_3`.
- **H4's two dots are 0 and 1**, SameBoy's state 35, not 1 and 2. Five
  in `lycEnable/`:
  `ff45_enable_weirdpoint_2`, its `_ds_lcdoffset1_3` and `_4`,
  `late_ff45_enable_2`, `lyc0_late_ff45_enable_2`.
- **Line 153's gap, dots 8 to 11, holds no line on every CGB and in
  double speed**, with bit 2 kept as `stat_update` keeps it. SameBoy
  holds 153 there and leaves a `LYC` write out by its state (16,
  `memory.c:1481`); no line says the same with no case for the write.
  One: `lycEnable/lyc153_late_ff45_enable_ds_6`.
- **H5 needs the whole dot** (`half_dot` 0; SameBoy's `display_cycles ==
  0`, `memory.c:1572`). One,
  `m2enable/late_enable_ds_lcdoffset1_2`, and
  `late_enable_ly0_ds_lcdoffset1_1` now fails as on SameBoy.
- **`WX` = 166 starts the window on a CGB's last pixel, and the mode 0
  condition rises a dot after**, while the pixel waits for the window's
  tile and `STAT` reads mode 3 (`window_ends_line`; `display.c:1921-1923`,
  `:2037-2041`; SameBoy's comment, `:1874-1877`, has the pixel counter
  reach 160 there). Two: `window/m2int_wxA6_m0irq_2`, `_m0irq2_2`.
- **The APU's skipped first event reads bit 13 in double speed**, the
  bit that makes the events there, not 12 (`power_on`; `apu.c:1171-1175`;
  Pan Docs, "DIV-APU"). One, `sound/ch2_late_reset_nr52_ds_1a`, and
  `_ds_2b` now fails as on SameBoy.
- **Left as it is:** `dma/hdma_transition_speedchange_oamdma`, which
  reads the byte SameBoy's `stop()` copies once more in an OAM DMA. gb-c
  leaves it out (step 12, difference decided 2026-12-20), and Gambatte's
  own `oamdma/oamdmasrcC0_speedchange_readC000` agrees with gb-c and
  fails on SameBoy.

The first two are shared with the DMG, whose registered tests and
comparisons keep their verdicts. Three of Gambatte's `dmg08` results that
no list registers move, the same on the DMG-B, the DMG-C and the MGB:
`m0enable/lycdisable_ff45_scx3_3` and
`m2enable/lyc1_m2irq_late_lyc255_2` now pass, and
`m0enable/lycdisable_ff41_2` (`dmg08` 2, `cgb04c` 0) no longer does. The
last is a result from a DMG-CPU-08 of unknown revision against the mode 0
condition's dot on a DMG, while its CGB result asks for it. SameBoy's
DMG-B fails it too, with no divergence from gb-c, so the DMG-B stays
SameBoy's model (`AGENTS.md`).

### Step 17, Gambatte: the results by family

The second part of D21: `tests/roms/gambatte-cgb.cmake` registers the
3,154 ROMs whose name gives a `cgb04c` result, by Gambatte's
directories, on the CGB-C, from the post-boot state for 15 frames and in
native builds only (D20's reason). The digits are read as colours, black
on white. 2,806 pass and 348 are `EXPECT fail`. The figures here are
after the fixes above; the pictures come after.

SameBoy's CGB-C fails 347 of the 348, and on each of them it shows the
digits, or makes the sound or the silence, that gb-c does. They are
therefore what SameBoy's model does not reach, not gb-c's faults, and
D18 keeps cases with no known mechanism out. The other is
`hdma_transition_speedchange_oamdma`, above. (Since "Step 21: LY read as
it changes" three of `lcd_offset`'s pass, so 345 fail and that directory
has 17.)

The first column groups the failures by what the ROMs' names and
directories say they vary; no mechanism is claimed for any of them. Most
are one edge of a pair or a series whose other ROMs pass, so gb-c, with
SameBoy, places the event an M-cycle, or in double speed half of one,
from where the CGB-CPU-04 does.

| Failures | Directories | What the ROMs vary |
|---|---|---|
| 73 | `lycEnable` 10, `m0enable` 17, `m1` 15, `m2enable` 11, `miscmstatirq` 10, `ly0` 7, `lyc153int_m2irq` 3 | `STAT`, `LYC` or `IF` written beside an edge of the interrupt line. 25 expect a different result on the DMG for the same ROM, so part of them is a CGB's own order of the write and the edge: SameBoy keeps the old bit 6 for a dot (`GB_CONFLICT_STAT_CGB`) and nothing for the other selects |
| 70 | `dma` 59, `irq_precedence` 11 | An HBlank transfer that falls in a `HALT`, at the wake from it, in a speed switch or beside an interrupt's dispatch: whether the block is copied before, after or not at all, and which bytes the dispatch pushes. Nine are none of these: four short general transfers timed in double speed, four HBlank transfers started or stopped late in a line with `SCX` % 8 = 5, and one that meets the OAM DMA |
| 57 | `oamdma`, `busypush`, `busycall`, `busyrst`, `busyint` | A push while the OAM DMA holds the same bus, 57 ROMs over most source and destination areas: the bytes left where the push and the DMA meet differ, the first one pushed above all |
| 45 | `lcd_offset` 20, and the ROMs named `lcdoffset` in `lycEnable` 5, `window` 4, `m0enable`, `m1`, `m2enable`, `oam_access`, `vram_m3`, `cgbpal_m3` 2 each, `dma` 4 | The LCD turned on so that the PPU's line does not start on the CPU's M-cycle as it does after the boot ROM. In 15 of them gb-c returns to single speed with the PPU off the CPU's phase, SameBoy's "odd mode", which it puts back in phase; AGE's `cgbBC` ROMs fail for it too (above) |
| 31 | `speedchange` | `TIMA`, `NR52` and channel 1's duty read after one or more speed switches, an M-cycle or one step off. SameBoy notes that a switch takes 2 T-cycles more than it emulates (`sm83_cpu.c`, `stop()`, "Todo") |
| 25 | `window` 20, `window/arg` 5 | `LCDC.5` cleared, or set again, or `WY` written a dot or two before the window's match; 15 are `late_disable`. One is the mode 0 interrupt of `WX` = 166 with an object at X = 167 |
| 22 | `oamdma`, the others | The DMA's start against the scan of an object (`late_sp`, 13), a pop across the end of VRAM from a DMA in VRAM (6), a source changed as the DMA runs, a write to ROM, and a `HALT` |
| 10 | `sound` | Channel 1's duty step and the sweep's and envelope's counters at a trigger, one APU cycle off |
| 15 | `sprites` 8, `cgbpal_m3` 2, `serial` 2, `tima` 2, `enable_display` 1 | The object size changed during the scan and ten objects at X = 167 beside the mode 0 interrupt; the palettes' lock at mode 3's end with `SCX` % 8 = 3; `IF` read as a serial or timer interrupt is requested again; `STAT` counted over the first frame |

Twelve results depend on a hack and are labelled `needs-hack`: eleven of
those that pass need H4 (six, `lycEnable`) or H5 (five, `m2enable`), and
one of the 348, `m2enable/m2_late_m1disable_ly0_ds_2`, fails through H5.
Without `GB_HACKS` 2,796 pass. They are the first results from hardware
that show the two cases, which SameBoy models with no mechanism; the one
that fails says H5 is wider than the hardware's.

Five that pass on gb-c fail on SameBoy's CGB-C, so there the hardware is
on gb-c's side; all are differences of kind (b), for the phase's closing:

- `tima/tc01_late_tima_irq_1`: a `TIMA` write in the M-cycle after an
  overflow cancels the interrupt with the reload, where SameBoy still
  requests it (phase 3, D2, which had no ROM that observes it). The same
  result is named for the DMG-CPU-08, and SameBoy's DMG-B diverges alike.
- `oamdma/oamdmasrcC0_speedchange_readC000`: step 12's decision, above.
- `sprites/late_sizechange_sp00_ds_1` and `late_sizechange2_sp00_ds_1`,
  the object size changed during the scan in double speed, and
  `lycEnable/lyc153_late_ff45_enable_lcdoffset1_1`, `LYC` written on line
  153. Each differs first in the read that gives the result; the cause is
  not traced.

Two of the bench's rules changed with the list. `gambatte-hex` takes up
to 20 digits, a row of the screen, since the runner reads a name's digits
in either case (`testrunner.cpp`, `tileFromChar()`, `toupper`) and
`enable_display/disable_display_regs_*` show that many. And with it and
the stop `frame` an illegal opcode locks the CPU and the run goes on, as
on hardware, where another detector ends with the verdict hang: the ten
`undef_ops` ROMs show their result with the CPU locked.

### Step 17, Gambatte: the pictures

The last part of D21: the 198 ROMs with a picture of a CGB-CPU-04,
`<ROM>_cgb04c.png`, in the same list. The runner judges a CGB on no other
(`testrunner.cpp`, `main()`), so the plain `<ROM>.png` of the ROM
report's other 25 CGB rows gives them no reference. The pictures' colours
go through the runner's own formula, which mixes the channels, and which
no two of the 32,768 colours share, so `COLOURS gambatte` undoes it
exactly (`tools/gb-romtest/detect.h`). 195 pass and 3 are `EXPECT fail`.

- **`SCY` written in double speed lands with `SCX`, a dot before its
  M-cycle, on the CGB-C's family.** SameBoy's double-speed map moves `SCX`
  only (`sm83_cpu.c:44-54`), and its CGB-C fails 15 pictures, `scy/`'s
  `scy_during_m3_ds_*` and `_spx08_ds_*`, `_spx09_ds_*`, by 8 to 1,152
  pixels, as gb-c did. With `SCY` a dot earlier the 15 pass and no other
  ROM of the phase changes its verdict, on any CGB. The mechanism is
  `SCX`'s: both are scroll registers that the fetcher reads, and
  Gambatte's core lands both alike (`video.cpp:513-522`). It enters on the
  model the pictures were taken on, and its family; no reference shows it
  on a CGB-D or E, which stay as SameBoy (maintainer's decision,
  2026-12-22). A difference from SameBoy of kind (b), towards the
  hardware.
- **Nine of `bgtiledata` pass on gb-c and fail on SameBoy's CGB-C:**
  `LCDC.4`'s glitch byte, which the maintainer settled for AGE's pictures
  in steps 7 and 13. A second hardware reference agrees with the decision,
  on a CGB-C.
- **Three pictures show a colour nobody wrote.** `scx_during_m3_spx2`,
  its `_ds` and `scx_attrib_during_m3_spx2_ds` put an object on the
  screen's first pixel, for 8 lines, and never write an object palette:
  the picture holds `$4261`, what that console's palette RAM powered on
  with, colour 2 of palette 0 in the dump Gambatte starts from
  (`initstate.cpp`, `cgbObjpDump`). gb-c starts from SameBoy's (D9) and
  fails by those 8 pixels alone, as SameBoy does. The rest of each
  picture matches. Their `EXPECT fail` would accept any wrong picture, so
  a `sameboy_frames` comparison of each on the CGB-C holds the rest.

## Step 18 as built: the CGB-B, A and 0

The three oldest CGBs are the CGB-C's family (`gb_is_cgb_early`) with
four things of their own, each a mechanism that asks the model where it
lives. `cgb.c` is full (400 of 400) and did not grow: only the two
family ranges change there.

**The maintainer's five answers** (2026-12-23), to "Before step 18":

1. The CGB-0 takes its own OAM DMA collision, as SameBoy's.
2. The CGB-A is a model of its own, `GB_MODEL_CGB_A` = 13, as SameBoy's:
   it boots as the B, from `cgb_boot.bin`, and collides as the 0. It
   changes D3.
3. The CGB-0's `PCM12` mask in double speed stays out: kind (b), below.
4. The CGB-B's late stop of channel 3 enters behind `GB_HACKS` as H9
   (`docs/HACKS.md`): SameSuite's
   `channel_3_extra_length_clocking-cgbB` needs it. "Before step 18" had
   said that no registered test needs one of vibeEmu's A and B cases;
   it was wrong about this one. The other two, the interrupt on leaving
   `STOP` and the `NR43` bit, stay out: no registered test reads them.
5. The extra length clock reaches `NR44` too, as a mechanism: kind (b),
   below.

**What was built:**

- **The extra length clock** (`apu.c`, `write_length_enable`; SameBoy
  `Core/apu.c:2025`, `:2138`): an `NRx4` write that finds the length
  disabled, at a step that will not clock it, clocks it once whatever
  the write's bit 6. On the C and later the bit must be set. SameSuite's
  sources state the rule for "NRx4" and for "revisions <= CPU CGB B",
  "fixed on CPU CGB C". Blargg's `cgb_sound` agrees from another source:
  on a real CGB-B its test 3 fails with code `$04` (c-sp's how-to), and
  `03-trigger` is registered on the CGB-B with that code as its result.
- **The collision** (`dma.c`, `gb_dma_cpu_write`; `Core/memory.c:
  1857-1867`): a CPU write the OAM DMA takes at `$A000` or above leaves
  the byte just copied ANDed with the value on the B, as on a DMG, equal
  to the value on the A and 0, and alone on later CGBs. SameBoy's
  condition on a CPU write to OAM (`:1865`) is never met:
  `is_addr_in_dma_use` refuses every address from `$FE00` up, so the
  core has no such case.
- **The handoff** (`apu.c`, `post_boot_cgb`): the boot ROM's chime
  writes `NR14` twice with the length disabled, so CH1's counter is
  `$3E` on the three, `$40` on the C.
- **The CGB-0's boot ROM** (`gb.c`, `apu.c`; "The boot ROMs", below): it
  hands over 524 clocks after `cgb_boot.bin` with the PPU and CH1 where
  that one leaves them, so the counter reads `$20AC` with a DMG
  cartridge and `$2888` in CGB mode, and it writes no wave RAM, which
  stays at SameBoy's power-on `$00`.

**Measured against SameBoy.** `sameboy-compare` takes `--model cgb-b`,
`cgb-a` and `cgb-0`. Every comparison registered on the E that needs no
local ROM, 240 of them, was run once on each of the three: all agree
with SameBoy as the E's do but two, `apu-noise`, by the `NR44` clock
below, and `ds-objects-scy`, by `SCY`'s landing in double speed, which
the early family takes from Gambatte's pictures (step 17's decision).
84 are registered (`tests/sameboy-compare/cgb.cmake`, "Step 18"): the
boot ROMs, the handoffs, the collision (`dma-write`), SameSuite's
`extra_length_clocking` ROMs and the two differences held to their first
entry.

**The ROM lists.** Every test D11 registers on the three runs, and no
CGB model is left in `GB_ROM_PENDING_MODELS`. The CGB-A runs what names
"≤ B": Mooneye's tests with no suffix, `-C`, `-cgb` and `-cgbABCDE`, and
SameSuite's `cgb0B` ROMs. Nine tests fail, each as on SameBoy's same
model with no divergence from `$0000` to the ROM's end, `EXPECT fail`:
AGE's six ROMs on the CGB-B, those the CGB-C fails, and Mealybug's
`hdma_timing-C` on the three. SameSuite's five `extra_length_clocking`
ROMs pass, two of which SameBoy fails: `channel_4_...-cgb0B` on the
three and `channel_3_...-cgbB` on the B.

**Mutants.** Eighteen: the family of the clock narrowed or widened by a
model, `NR44` left out, H9 on another model, on every channel, on a
write that triggers or enables, and without its second write; each
collision on another model; the wave RAM, the 524 clocks, CH1's length
and the divider's event. The unit tests and `test_post_boot` kill all
but one, a test of H9 that CH3 still plays, which is equivalent. The
review of PR #312 found two more alive, a trigger with bit 6 clear and
H9's second write with it set; the unit tests now kill both.

**Differences from SameBoy,** both of kind (b):

- **`NR44` gives the extra clock** on the B, A and 0. SameBoy leaves
  `NR44` out and fails SameSuite's `channel_4_extra_length_clocking-
  cgb0B`, a ROM checked on hardware; gb-c is on the hardware's side.
  `apu-noise` is held to its first difference on each model, and built
  without that clock it shows none in 700 frames.
- **The CGB-0's `PCM12` mask in double speed** (`Core/apu.c:583-597`,
  "instance specific and non-deterministic") is not modelled, nor is the
  mask of which it is a case, left out in step 17. No registered test
  reads it.

H9 differs from SameBoy on the B as well, behind its switch. Its ROM
does not say what stops CH3 when the length is enabled after the counter
has emptied: the next length step does, as in vibeEmu, since otherwise
CH3 would play for ever (review of PR #312, B1).

**For step 19:** SameBoy tints its own drawing of the console by model,
indigo on the CGB-0 and red on the CGB-A (`Core/display.c:261-266`), and
never a border a game sent; gb-c does not copy that drawing (the addendum
of D16, P5).

**Budgets after the step:** the CGB's registers 400 of 400; its state
280 of 300; the APU 2,263 of 2,500; the DMA 577 of 600. The save
state gains no field: the model's byte tells the three apart.

## The addendum of D16: the player (step 19)

**Status: approved by the maintainer on 2026-12-23, "For GB" included,
before any code.** D16, D27, D28 and phase 13's D25 and D35 say what the
player gains; this says how. Its items are numbered P1 to P8. SameBoy is
read at `ea667ad`. The curves were measured with a throwaway program
outside the repository that compiles SameBoy's own function beside the
tables proposed here.

Metaphor: the core is the console and the player is the shelf it stands
on. This step makes the shelf wider for one more console and hangs the
right lamp over its screen; it opens no console.

### P1. The models

"Model" gains the six CGB models after the seven it has, with the
benches' names as values (`cgb-0`, `cgb-a` to `cgb-e`) and "CGB-0" to
"CGB-E" as labels, and "Automatic" (`auto`) before them all (P2). SameBoy
splits the model and its revision into two entries (`SDL/gui.c:1228-1230`);
one list is what the player already has, and it stays one list.

| Models | Boot ROM file |
|---|---|
| CGB-0 | `cgb0_boot.bin` |
| CGB-A, B, C and D | `cgb_boot.bin` |
| CGB-E | `cgbE_boot.bin` |

Each is paired by the SHA-256 `tests/roms/bootroms.cmake` pins, as the
others are. A CGB's boot ROM is 2,304 bytes where every buffer and check
of the player takes 256 (`loop.c`, `model.c`, `config.c`, `app.h`,
`headless.c`), so the size becomes the model's: `gbf_loop_load()` checks
it against the model it is about to set up, `gbf_loop_reset_boot()`
against the one that runs. Today `gb-headless --model cgb-e` cannot run
with a boot ROM at all, which is the first test to fail (P7).

With no boot ROM a CGB starts from its post-boot state, and a DMG
cartridge on it gets palette set `$00` (D19). The colours a game has on a
real CGB need the file, and the player already says which file is missing.

### P2. "Automatic" and the model of the other games

(Replaced on 2026-12-26: `phase-16.md`, the addendum of D7, A8.)

With "Automatic" the player reads bit 7 of the header's byte `$0143` when
it loads a ROM: set, the CGB-E; clear, the model of a second entry, "For
GB" (`auto_gb`), which holds D28's "DMG family model the user chose". The
bit is set in both `$80` (runs on both) and `$C0` (CGB only) (Pan Docs,
"The Cartridge Header", "0143 — CGB flag"), and it is the bit SameBoy's
frontend reads (`SDL/main.c:1109`) and the core's compatibility mode
follows.

- "For GB" offers the seven models that are not a CGB, the DMG-B at
  first. It is needed because "Model" now holds "Automatic", so nothing
  else says which DMG was chosen. It does nothing while "Model" names a
  model. The alternative is no second entry and always the DMG-B: simpler
  by one line of menu, but not what D28 says.
- "Model" starts on "Automatic" in a new `settings.txt`, as SameBoy's
  does (`SDL/configuration.c:46`), and any text the player does not know
  reads as it. A file that exists keeps its value: the player has always
  written `model` in it, so whoever has `dmg-b` there changes it once by
  hand.
- The model is worked out where a ROM starts and at a reset, so the
  message of a reset names the model that runs ("Model: CGB-E"), not
  "Automatic". Each console of a linked pair works out its own.
- The choice lives in `loop/model.c`, with no SDL, and the core is told a
  model as always.

*Difference from SameBoy's player, of kind (a), its own presentation,
settled by D28:* its "Pick Automatically" also sends a game with SGB
functions to the SGB, and one licensed by Nintendo to the CGB for the boot
ROM's palettes (`SDL/main.c:1112-1122`). Here those games go to "For GB",
which may be an SGB.

### P3. Colour correction

A "Colour" entry on the "Video" page (`colour_correction`), applied at
once, in the order of SameBoy's menu (`SDL/gui.c:1341-1355`). "Balanced"
is the default (D27).

| Value | Label | SameBoy's mode | A CGB's colour |
|---|---|---|---|
| `off` | Off | disabled | `(x << 3) \| (x >> 2)` per channel |
| `curves` | Curves | correct curves | the CGB's curve per channel, 32 values (`Core/display.c:341`) |
| `balanced` | Balanced | modern balanced | the curve, then green mixed 3 to 1 with blue at gamma 1.6 |
| `accurate` | Accurate | modern accurate | the same mix at gamma 2.2 |
| `boost` | Boost | modern boost contrast | as balanced, then stretched back to the brightest and darkest channel it had |
| `reduced` | Reduced | reduce contrast | as accurate, then a little of each channel in the others and a narrower range |
| `low` | Low | low contrast | the same with a range narrower still |

The label and the value share 16 columns of a menu line, hence the short
names.

**What each picture gets,** as in `GB_convert_rgb15()`
(`Core/display.c:355-475`):

- a CGB's picture: the table above;
- an SGB's picture, its border included: the SGB's curve
  (`:351`) with any value but "Off", which has no mixing of channels;
- a borrowed border, around any model: the SGB's curve, the same way;
- a DMG's or an MGB's own picture: nothing, the palette stays its own.

So an SGB's colours change on the maintainer's screen with the default
value. That is what phase 13 left for this step, and it closes its
difference 12 ("The differences from SameBoy, one at a time").

**How.** A new file, `loop/colour.c`, fills a table of the 32,768 colours
when the value changes, with floating point then and a lookup per pixel
afterwards. **Measured** over every colour in the seven modes: no colour
differs from SameBoy's function; a table takes under 0.5 ms to fill in the
cloud. The rounding is safe on every target: the exact value nearest to
a tie is 0.0003 of a level away from it, and an error of `pow()` in double
is many orders of magnitude smaller. A SHA-256 of each table can therefore
be committed and must be the same on every CI target.

### P4. Blending, and an LCD that is off

- **Blending** stays phase 9's simple mode: the two frames, each through
  the colours of P3, half and half in linear light, as SameBoy's shader
  does after the conversion. A CGB has too many pairs of colours for a
  table of pairs, so the table is one of the 256 × 256 pairs of 8-bit
  channels, which replaces the SGB's of 32 × 32 and gives it the same
  values with "Off". **Measured:** 0.07 ms a frame in the cloud.
- **An LCD that is off** is white: the core already hands over `$7FFF`
  for it (step 4), which goes through P3 as SameBoy's does
  (`Core/display.c:227`), so with "Low" it is a pale grey. The player
  shows the same white before the first frame and for a pixel the core
  did not write.

### P5. The borrowed border on a CGB

`gbf_border_borrow()` already works for any model that is not an SGB: it
runs the ROM on a throwaway SGB (NTSC), and the running core is not
touched. What is missing is the middle of the picture, drawn as a DMG's;
it gets a CGB's colours. A game that carries both functions, such as
Link's Awakening DX (`$0143` = `$80`, `$0146` = `$03`), then shows its SGB
border around its colour picture. "Border" keeps its default, "SGB only",
so this is seen with "Always".

**A correction.** "Step 18 as built" said SameBoy tints the borrowed
border by model, indigo on the CGB-0 and red on the CGB-A. It tints its
own drawing of the console, shown only when the game sent no border
(`!gb->has_sgb_border`, `Core/display.c:254`), and gb-c does not copy
those drawings (`phase-13.md`, D25 and its difference 20). There is
nothing to tint, and step 19 adds nothing for it.

### P6. What should need no change, and is checked

- **Rewind, slots and `.sav`.** The rewind copies the whole core, whose
  size does not depend on the model. A slot holds its model, so one saved
  on a DMG-B is refused on a CGB-E and the player says so; `.sav` files
  are shared between models as before.
- **The link cable.** The library links every CGB (step 15), so two
  windows can be two CGBs, or a CGB and a DMG.
- **Sound and speed.** The clock the audio follows does not change in
  double speed, and the loop paces itself by the audio queue.

Left out: SameBoy's colour temperature, its accurate blending mode
(phase 9 chose the simple one) and its drawings of the consoles.

### P7. Tests, written first

| What | Test |
|---|---|
| The gate's hashes: `gb-headless` equals `gb-romtest`, and again through the rewind | `cgb-acid2` on the CGB-E from its boot ROM and from the post-boot state; `dmg-acid2` on each of the six models from its boot ROM (compatibility mode); Blargg `cgb_sound` and `interrupt_time`, the second in double speed |
| Boot ROMs | `frontend-boot-rom@cgb-0` to `@cgb-e` on the real files; a boot ROM of the wrong size for the model is refused and leaves the loop as it was |
| "Automatic" | `test_frontend_model`: `$00`, `$80`, `$C0`, bit 7 alone; each value of "For GB"; a named model wins over the header; an unknown text |
| The curves | `test_frontend_colour`: the SHA-256 of the seven tables and of the SGB's curve, with a few colours written out by hand for each; `sameboy-colour`, a new comparison, holds all 32,768 to `GB_convert_rgb15()` for a CGB, an SGB and a border |
| The pictures | `test_frontend_picture`: a CGB's picture, its blending, white for the LCD off, and the SGB with "Off" unchanged |
| The border on a CGB | `sameboy-border` run also for the CGB-E, on the border ROM with the CGB flag set; `headless-borrowed-border` on the CGB-E |

`cgb-acid-hell` is held out (D25) and is not among them. The window has no
automated test, as since phase 9, so P8 covers it.

**The work** is three pull requests: this addendum; the part with no SDL
(models, "Automatic", colours, headless mode and their tests); the window
(settings, menu, drawing). **Budgets:** the SDL3 frontend has 6,714 lines
of an indicative 7,000, and about 300 more are expected (an estimate), so
it may pass the figure; it is then reported at the phase's closing, as
`AGENTS.md` says. The headless mode has 921 of 1,200.

### P8. The maintainer's checklist

On the maintainer's machine, with `cgb_boot.bin`, `cgbE_boot.bin` and
`cgb0_boot.bin` in the boot ROM folder. The games are in the maintainer's
local folder; the headers were read there on 2026-12-23.

1. "Model" on "Automatic": Super Mario Bros. Deluxe starts as a CGB-E,
   Tetris as the model of "For GB".
2. "For GB" on "SGB (NTSC)": Donkey Kong starts on the SGB, and Super
   Mario Bros. Deluxe still on the CGB-E.
3. "Model" on "DMG-B": Tetris DX, a dual game, runs in four shades; after
   changing to "Automatic" and a reset, in colour, and the message names
   the CGB-E.
4. Donkey Kong with "Model" on "CGB-E": the boot ROM's colours, and
   others with a direction held during the logo.
5. Each of the other five CGB models starts a colour game with its boot
   ROM; without the file, the message names it and the game starts.
6. "Colour": the seven values on one scene change it at once, with no
   reset. The same scene beside SameBoy's player, both on "Balanced",
   looks the same.
7. "Colour" on Donkey Kong on an SGB: "Off" is the picture as it was
   before this step; the other values all give one and the same picture.
8. "Border" on "Always", Link's Awakening DX on the CGB-E: its SGB border
   around the colour game. Super Mario Bros. Deluxe, with no SGB
   functions: the plain picture.
9. Blending on and off on a CGB game with a flickering sprite.
10. On a CGB: a slot saved and loaded, a rewind, fast forward and a
    screenshot, in Super Mario Bros. Deluxe.
11. A slot saved on the DMG-B is refused on the CGB-E, with its message.
12. Two windows, Pokémon Gold and Silver on two CGB-E, on copies of
    their `.sav` files, which a trade rewrites: it ends well, with no cut
    in the sound.

## Step 19 as built: the player

Two pull requests of code after the addendum's, split otherwise than P7
says: first the colours (P3 to P5), then the models, their boot ROMs and
"Automatic" (P1, P2), each with its part of the window, so that `main`
had a player that works after each. What was built is what P1 to P8 say;
this records what the addendum left open or what differs from it.

**The colours.** `loop/colour.c` gives SameBoy's colour for all 32,768 in
the seven modes, on a CGB, an SGB and a borrowed border
(`sameboy_colour_correction@cgb-e`, tool `sameboy-colour`), and
`test_frontend_colour` holds the digest of each table on every CI target.
SameBoy leaves a colour whose green and blue levels are equal out of the
mix; mixing it gives the same value, so no test can tell the two apart.

**The border on a CGB.** `sgb-border-dual` is phase 13's border ROM with
the CGB flag `$80`. SameBoy's CGB-E borrows the border its DMG-B does, and
so does gb-c (`sameboy_border_sgb-border-dual_cgb-e@sgb`;
`headless-borrowed-border@cgb-e`, with the DMG-B's digest).

**The models.** "Automatic" is the value 0 of the options
(`GBF_MODEL_AUTO`), which is never a `gb_model`: `gbf_model_pick()` turns
it into a model before the loop is told one, and the loop refuses it. The
first test to fail was `gb-headless --model cgb-e` with `cgbE_boot.bin`,
"unreadable or too large". The headless mode now prints `gb-romtest`'s
hashes, straight and through the rewind, on the ten runs of P7
(`tests/roms/frontend.cmake`, "Phase 15").

**Differences from SameBoy.** None in the core, which this step does not
touch. In the player, that of P2, of kind (a): SameBoy's "Pick
Automatically" also sends a game with SGB functions to the SGB and one
licensed by Nintendo to the CGB. Difference 12 of phase 13, an SGB's
colours with no curve, is closed.

**Budget.** The SDL3 player ends at 7,157 lines of an indicative 7,000
(6,714 before); the figure was set to 7,500 at the closing (maintainer's
decision, 2026-12-23). The headless mode stays at 921 of 1,200.

**On the maintainer's machine:** every line of P8's checklist passed on
2026-12-23. Line 12, the cable, was played with the versus mode of Super
Mario Bros. Deluxe on two CGB-Es, at full speed with no slowdown, in place
of the Pokémon Oro and Plata trade it names. So two linked CGBs that each
write a `.sav` during a trade were not seen in the player on this step;
phase 14's checklist passed a trade between Pokémon Roja and Azul
(`docs/research/phase-14.md`), and the player writes a `.sav` the same
way on every model.

## Before step 18: what the CGB-0, A and B are, read again

Settled by the maintainer on 2026-12-23 ("Step 18 as built", above); kept
as it was read.

Read on 2026-12-21 for the maintainer, who asked that these points be
written down so step 18 does not miss them. SameBoy at `ea667ad`, the
oracle; vibeEmu at `ecee9df` and nubo at `208abe8`, two emulators that
also model every CGB revision, read for information only (`AGENTS.md`:
an emulator's model is never enough on its own). The full comparison,
with the DMG models, is a project file outside the repository
(`emulator-revisions/revisiones-emuladores.md`).

D3 makes the CGB-A a name for the CGB-B and the CGB-0 "the B with
`cgb0_boot.bin`". "Evidence: differences by revision" already shows that
SameBoy disagrees with both, and nothing in D3 says so. Step 18 starts by
settling these points with the maintainer, one at a time:

1. **The OAM DMA collision** (`Core/memory.c:1861-1866`; "CGB-B alone, and
   CGB-0 and A alone", above). A CPU write during an OAM DMA leaves the
   old byte ANDed with the CPU's on the CGB-B, writes the CPU's value on
   the CGB-0 and the CGB-A, and leaves the byte alone on the C, D and E.
   So in SameBoy the CGB-0 does not have the B's collision: a CGB-0 built
   as "the B with its boot ROM" moves gb-c away from SameBoy on a
   behaviour a program can see, a difference of kind (b). nubo models the
   same three answers (`address_bus/dma.rs:364-366`); vibeEmu does not
   model the collision at all.
2. **The CGB-A is closer to the CGB-0 than to the CGB-B** in SameBoy: the
   A and the 0 differ only by the boot ROM and the `PCM12` mask below,
   the A and the B by the collision above. If the A stays a name for one
   model, SameBoy's reading makes it the CGB-0 with `cgb_boot.bin`, not
   the B. No public test tells the A from either ("Evidence: what the
   tests can tell apart"), so this is the maintainer's choice, not a
   measure.
3. **The CGB-0's `PCM12` mask in double speed** (`Core/apu.c:583-597`):
   a behaviour of the 0 that is not its boot ROM. SameBoy calls it
   "instance specific and non-deterministic", which argues for leaving it
   out as D18 leaves out cases with no mechanism. nubo has a different
   CGB-0-only case on channel 2's envelope (`apu/envelope.rs:224`). Either
   way, D3's "the B with its boot ROM" should say that it leaves it out.
4. **vibeEmu tells the A from the B by other means**, none of them in
   SameBoy: an immediate interrupt on leaving `STOP` on the B and C
   (`cpu.rs:796`), channel 3 seeing its previous count on the B
   (`apu.rs:3442`) and an `NR43` bit on the B (`apu.rs:3265`). Its
   comments cite SameSuite and AGE, not a hardware mechanism; they are
   not candidates unless a registered test needs them, and then they go
   through D18. (Step 18: SameSuite's
   `channel_3_extra_length_clocking-cgbB` needs the second.)
5. **`NR44` and the extra length clock** (topic 6, above): SameBoy has no
   case on `NR44`, though SameSuite has
   `channel_4_extra_length_clocking-cgb0B`, which fails on all six of
   SameBoy's revisions. Step 18 reads the ROM's source before deciding.

Two readings from the same comparison concern step 17 and the
E's open failures, not step 18:

- **The "odd mode" after a speed switch.** SameBoy leaves it out and
  fails AGE `spsw-tima-cgbE`, which gb-c keeps `EXPECT fail`
  (`tests/roms/cgb.cmake`; `lcd-align-ly-cgbE`, read here as a second
  case, was `LY` read as it changes, step 21), and the `cgbBC` ROMs of
  `stat-mode`, `spsw-interrupts` and `spsw-tima` on every revision.
  vibeEmu passes all of AGE (119 of 119, its `TEST_STATUS.md`) with a
  model that fits SameBoy's own description of the case: the PPU keeps
  the speed it was enabled at, and a switch away from it moves the CPU's
  strobe by one dot (`ppu.rs:2194-2203`, `switched_lcd_double_speed`,
  `:4987`), with the B and C told apart from the E only in the timer
  (`timer.rs:248-253`, from AGE's `spsw-tima`). It is a candidate
  mechanism to read when step 17 reaches AGE `cgbBC`, never a model to
  follow: no hardware source is cited, and its author warns that the
  code is written by an agent that tends to fit tests.
- **The CGB-C's `STOP`**: vibeEmu also gives the B and C an immediate
  interrupt on leaving `STOP` (`cpu.rs:794-798`), which SameBoy does not
  have. Step 17 checks whether a registered test needs it before
  reading it further (D18).

If the maintainer changes D3, the change touches `include/gb/gb.h` (the
enumerator of `GB_MODEL_CGB_A`), the unit test that the A is the B, "The
models" above and the gate's line in `docs/ROADMAP.md`.

## Step 20 as built: the local programs and speed

No behaviour changes: the step registers D22's programs
(`tests/sameboy-compare/cgb.cmake`, "The local programs") and records the
speed.

**Super Mario Bros. Deluxe** (the gate's) runs 6,000 frames from power-on
on the CGB-E, on the picture and on the sound, with a script that plays it
(`scripts/cgb-super-mario-bros-deluxe.txt`): Start at the title, A through
the menu, the file and the map, then Right held and a jump every 50 frames
in world 1-1. The run goes past half of the level, loses its lives, and
continues from the game over. The frames were looked at on SameBoy, one in
80. gb-c shows no difference on either, and none in 3,600 frames with no
input, through the attract demo. The audio test also holds the count of
the APU's changes, 330,308, and their hash, so a script whose presses miss
turns it red.

**The held-out programs** (D25) are registered disabled, with no input and
on the picture alone. Their frame counts were chosen on SameBoy's CGB-E
alone; gb-c has not run them on a CGB, which is left to step 21.

| Program | Frames | Why |
|---|---|---|
| Prehistorik Man | 9,000 | the logo, the scroller and the intro's credits, once through; they start again before 9,000 |
| Demotronic | 18,000 | the demo's effects with its scroller once through, which starts again near 17,000 |
| GBVideoPlayer | 4,000 | the video plays once and stops at frame 3,866 |
| GBVideoPlayer2 (`mezase`) | 5,600 | the video loops; its last new picture is frame 5,503 |

**Speed** (D15, D26), read on the maintainer's machine (MacBook Air, Apple
M4, Apple clang 21, preset `release`, mains power) with `gb-link-bench ROM
6000 - 1500 cgb-e`: no boot ROM, no input, 1,500 frames of warm-up, the
lowest of three runs, times real time for each core. The
bench does not show the speed the CPU runs at, so a throwaway program,
outside the repository, ran the same frames of both ROMs and read `KEY1`
at the end of each: double speed in all 6,000.
The game is measured in its title and attract demo, not in play.

| | Super Mario Bros. Deluxe | `apu-pulse-ds` | D26 |
|---|---|---|---|
| one core, a frame a call | 14.8x | 18.3x | above 10x |
| one core, an instruction a call | 11.6x | 15.6x | |
| two cores that never meet | 7.4x | 9.1x | |
| two linked cores | 5.5x | 7.5x | above 5x |
| four cores that never meet | 3.7x | 4.6x | |
| four, the one behind runs | 2.9x | 3.8x | |

Both targets are met; two linked CGBs on the game have the least room, a
tenth over the bar. The last two rows are for phase 17, whose adapter
joins four cores.

**Differences from SameBoy.** None new.

## Step 21, before the review: docboy's last families

**What was missing.** The single-speed `ppu` family was left for the
closing (maintainer's decision, 2026-12-22). Going through docboy's
directories showed that ten small ones had been left out of every step
without a note: `banks`, `boot`, `ir`, `memory`, `mode`, `oam_bug`,
`stat_write_bug`, `undocumented` and the `interactive` ones of
`double_speed`, `hdma` and `timers`. All are registered now, 521 ROMs
more on the CGB-E, so every ROM that docboy's `cgb.json` enables and
judges by `$FFF0` is in a list, but for `mbc/mbc7` (17), phase 21's.
Seven of the `ppu` ones are in its repository and not in that file. Each
was also traced against SameBoy's CGB-E, from `$0000` through the boot ROM for
2,500,000 instructions and, but for `boot`, from the handoff for
1,500,000; from the handoff 30 of `boot` diverge, for what the handoff
leaves out (below).

| Family | ROMs | Fail | Against SameBoy |
|---|---|---|---|
| `ppu` | 322 | 37 | no divergence |
| `boot`, from the boot ROM | 68 | 3 | no divergence |
| `memory` | 33 | 13 | no divergence |
| `ir` | 1 | 1 | no divergence |
| `banks`, `mode`, `oam_bug`, `stat_write_bug`, `undocumented` | 18 | 0 | no divergence |
| `double_speed/interactive`, no button | 62 | 11 | no divergence |
| `double_speed`, `hdma` and `timers/interactive`, with docboy's buttons | 18 | 0 | no divergence |

So every failure is SameBoy's CGB-E's too, and `EXPECT fail` (D20) but
for the first group, which passes since. Read one by one:

- **`ly_bug_*_round1` (37).** `LY` read on the dot it changes: the read
  sees the counter's old and new value together, their AND. docboy writes
  the rule as a table (`ppu.cpp`, `generate_ly_update_table`), whose 153
  entries are all `LY & (LY + 1)`, and Gambatte as the expression
  (gambatte-core, `libgambatte/src/video.h`, `getLyReg`). SameBoy does not
  model it. The answer is often a line that is neither of the two; where
  only the lowest bit is set by the step it is the old line. The review
  of PR #323 tried the rule on dot 2 of the new line at both speeds: the
  37 pass, and so does AGE's `lcd-align-ly-cgbE`, checked on a CGB-E, so
  that ROM's failure is this and not the "PPU odd mode" step 12 put it
  down to. gb-c has the rule now, and the 37 pass ("Step 21: LY read as
  it changes").
- **`not_usable_*` (13), `rp_write_read`, `boot_regs_cgb`.** docboy's
  console has RAM at `$FEA0`-`$FEFF` and reads `RP` bit 4 as 1. SameBoy's
  CGB-E has neither and its CGB-D has both. On gb-c's CGB-D the 15 pass,
  and they are registered there as well. docboy calls its console a
  CGB-E; on these two points it answers as SameBoy's D, a disagreement of
  the oracles that no ROM settles.
- **`boot_hram`, `boot_regs_serial`.** They expect at `$FFFE` a byte of
  the stack, and `SC` `$7C` where the CGB-E gives `$7E`, that
  `cgbE_boot.bin` does not leave on gb-c nor on SameBoy; they fail on the
  CGB-C and D too.
- **`double_speed/interactive` (11).** A `STOP` with `KEY1` armed and an
  interrupt pending: `DIV`, `LY` or the serial interrupt one count off.

With no boot ROM 28 of the `boot_div_*` fail as well, the ones with a
Nintendo licensee: the time of the search of titles, which the handoff
leaves out (step 5, Q2). So does `boot_vram0`. They run from the boot
ROM, where the time is real.

**The pictures.** docboy judges 118 more ROMs by a picture, outside the
gate's `$FFF0`, and they stay unregistered. 112 of them were compared with
SameBoy's CGB-E on 420 frames: 103 show no difference and 8
(`change_{bg,win}_tile_data_glitch_*`) the `LCDC.4` byte already decided
(step 13). The ninth was a fault of gb-c's.

**The fault: a black frame in `STOP`.** `stop_during_pixel_transfer_alt`
sets `LCDC.7` and stops at once. The LCD does not show the first frame
after it is turned on, and gb-c filled it with shade 0, what a stopped
DMG shows, which as a CGB colour is black. SameBoy asks whether the console is
stopped only for a DMG (`display.c`, `is_ppu_stopped`, whose test begins
with `!GB_is_cgb`), so where a CGB's hidden frame is blank it is white,
stopped or not. SameBoy's CGB does not blank it after a short pause of
the LCD but repeats the picture (`display.c:211-218`): the next section.
`end_frame()` now does the same. `test_cgb_stop.c`, `first_frame_is_white`,
and the comparison `sameboy_frames_stop_during_pixel_transfer_alt` were
red before.

## Step 21: LY read as it changes

**The mechanism.** `LY` is a counter whose bits do not all change at once.
A read on the dot of the change sees the old line and the new one
together, and a bit reads 1 only where it is 1 in both: the AND of the two.
Line 143 to 144, `$8F` to `$90`, gives `$80`.

**The sources.** docboy has the rule as a table (`ppu.cpp`,
`generate_ly_update_table`) and Gambatte as `lyReg & (lyReg + 1)`
(`video.h`, `getLyReg`). AGE's `lcd-align-ly-cgbE`, checked on a CGB-E,
reads it at both speeds, and passes with the rule. SameBoy gives one line
or the other, and fails that ROM and docboy's 37 `ly_bug_*_round1`.

**How long it lasts.** One dot, dot 2 of every line but 0, on the CGB-D
and E at both speeds and on the CGB-C and older in double speed. In single
speed the CGB-C and older read it for two dots, 1 and 2, and hold line 153
for one dot more, through dot 6: AGE's `lcd-align-ly-cgbBC`, checked on a
CGB-B and a CGB-C, expects both, and its author's emulator has them
(`c-sp/AGE`, `age_gb_lcd_registers.cpp`, `read_ly()`). Three of Gambatte's
`cgb04c` results ask for the same: `offset1_lyc98int_ly_count_1` and `_2`,
for line 153, and `offset2_lyc98int_ly_count_2`, for the two dots.

**As built.** `ly_read()` in `ppu.c`. Before it a visible line still read
the old line on dot 2 and a line of VBlank the new one. No test names the
CGB-A or the CGB-0: they take the B's, as the rest of the early family's
line does. The comparator does not change, and nor does the DMG family. A
difference from SameBoy of kind (b), towards the hardware. The first
version kept the rule to the D and E; the review of PR #325 read AGE's
`cgbBC` table and showed that it holds on the others.

**The comparisons.** A loop that waits for a line reads this dot sooner or
later, so nearly any long trace would end there, `cpu_instrs` first.
`sameboy-compare` gives SameBoy's reads of `LY` the same rule on every
CGB (`sameboy_side.c`, `on_read`), so every comparison keeps its length
and still finds any other difference.

**The tests.** `test_cgb_line.c`, `ly_as_it_changes`, on a DMG-B and the
six CGBs, at both speeds; docboy's 37 ROMs; AGE's `-cgbE` on the E and D
and `-cgbBC` on the C and B; and the three of Gambatte's.

## Step 21: the repeated frame

**The difference.** Step 6 left one open: the LCD does not show the first
frame after it is turned on, and gb-c's CGB always went blank for it, as a
DMG does, where SameBoy's keeps the picture it had if the LCD was off only
for a moment (`display.c:211-218`). The maintainer chose to match SameBoy
(2026-12-23).

**The mechanism.** SameBoy starts a count at every line from 144 to 152
(`frame_repeat_countdown`, `display.c:2204-2212`): 144 lines and 1,820
clocks, "a few cycles less than 4 lines [...] measured and confirmed". The
hidden frame repeats the picture if its own VBlank comes before the count
ends, so the LCD has to be back within about four lines of the last line
of VBlank that started. gb-c keeps the clocks since that line, measured
at each frame boundary (`vblank_line_clocks`), and compares them in
`end_frame()`. The state of a CGB holds them, 3 bytes; the answer itself
is not held.

**What the core hands over.** The buffer of a repeated frame is blank, as
SameBoy's, and `gb_frame_repeated()` says so in the VBlank callback, as
its `GB_VBLANK_TYPE_REPEAT` does. The core keeps no copy of the picture:
the player and `gb-romtest` keep showing the last frame they were handed.
That one is itself blank when the LCD comes back more than ten lines after
VBlank, since the write that turns it on hands over a blank frame first,
as in SameBoy.

**What a state leaves out.** The picture, as SameBoy's leaves it out. If the
first frame after a load or a rewind is a repeat, the player shows for that
frame what it held before. The digests of the headless mode and of
`gb-romtest` are of the frame the core drew, blank for a repeat, so a run
that is cut, or goes back, gives those of the run that is not (review of PR
#324, B2).

**The format version stays 1.** A CGB's state grows by 3 bytes, so its
length refuses an older one, and the only CGB digest committed,
`link-session-basic-boot-rom@dmg-b+cgb-e`, changes. Raising the version
would change every digest of the DMG family, which this phase must not
(the gate; D23).

**The tests.** `sameboy_frames_lcd-repeat-cgb` turns the LCD off and on
after a VBlank with the pause swept one M-cycle at a time across the
limit, 760 frames with no difference; frame 190 was the first to differ
before. `test_cgb_line.c`, `repeated_frame` and `repeated_frame_state`;
`test_state.c`, the field's range; `test_loop.c`, "a repeated frame keeps
the picture".

## Step 21: the report rows

The ROM reports still had rows waiting for the CGB: those "Step 1 as
built, second part" left for the maintainer, MagenTests' with no step of
their own, and the shootout's `bully` and `rtc3test`. The maintainer had
them registered before the closing (2026-12-23). None needed a change of
the core: all pass.

| Rows | Model | Judged by |
|---|---|---|
| SameSuite, 17 ROMs with no suffix | CGB-C | their registers, from the boot ROM |
| Ashiepaws, 7 | CGB-D | the suites' pictures for the CGB; the scribbltests' author checked them on a CGB-D |
| `bully`, `rtc3test` (3), little-things-gb (2) | CGB-E | c-sp's pictures for the CGB |
| MagenTests, 6 | CGB-E | below |
| `mbc3-tester` | CGB-E | c-sp's picture, restated |
| Mealybug `mbc/mbc3_rtc` | CGB-C | its registers |
| `whichboot` v1.1 | CGB-0, CGB-E | gb-cycle's fixtures, each from its own boot ROM |
| `double-halt-cancel` and its CGB-only build | CGB-E | BGB's screenshot, which the README gives as the correct result |

**Pictures restated.** Five published pictures cannot be compared as
they are, and `tests/roms/references/make_references.py` rewrites each by
a rule it states: one colour of `mbc3-tester-cgb.png` (`#7BFF4A`, where
its own how-to says `#7BFF31`), the two greens of `scxly-cgb.png`, the
grey of the CGB's `whichboot` fixture (`#838583` is no 15-bit colour; the
CGB-0's has `#848484`), and MagenTests' two priority pictures, the
photograph of a CGB (a hardware reference) and SameBoy's window (an
emulator's). The other four of MagenTests ask for a green screen in
prose. gb-c gives SameBoy's picture in every frame of 400 on MagenTests'
six ROMs, `scxly` and `mbc3-tester`.

**What two of them do not show** (review of PR #326).
`oam_internal_priority`'s objects never overlap, so it passes with either
order of objects and is no evidence for `OPRI`; `cgb-acid2` is.
`mbc_oob_sram_mbc1` never leaves the MBC1's mode 0, so it does not reach
the wrap of a RAM bank that the MBC3's and the MBC5's do.

**Rows with no reference.** Mealybug publishes no picture of a CGB for
`m3_lcdc_win_en_change_multiple_wx`, `m3_wx_4_change`, `m3_wx_5_change`
and `m3_wx_6_change`: their five rows now say "no CGB reference", as
Gambatte's do. gb-c gives SameBoy's picture on the C and the D in every
frame of 260.

**Held-out.** wilbertpol's 16 CGB rows are registered with the label
`held-out`, disabled, for the closing's run (D25): the `-C` ROMs, and
with them `boot_regs-cgb` and `sprite_priority`. They ran at the end, below.

## Step 21: the state round trip of the CGB models

The gate asks for phase 11's round trip on every CGB model, its SHA-256
the same on all the CI's targets, and the dossier's review found none
registered: the CGB's state had unit tests and the digest of a linked
session only. `tests/roms/state.cmake` has them now:

- `cgb-acid2` on the six models, from each one's boot ROM;
- on the CGB-E, Blargg's `cgb_sound` and `interrupt_time` (double speed),
  `dmg-acid2` (compatibility mode) and MagenTests' `hblank_vram_dma`.

Each but `cgb_sound` and `hblank_vram_dma` is also saved by one process
of the headless mode and loaded by another. All pass, with and without
hacks, and nothing in the core changes. `hblank_vram_dma` runs from the
boot ROM so that one cut falls inside its transfer: from the post-boot
state none did, and the test passed with the transfer lost on each load
(review of PR #327). The held-out one of D25, a ROM outside this list, is
Blargg's `halt_bug` on the six models, as in phases 12 and 13.

## Step 21: the held-out run (D25)

Run on 2026-12-23, after the dossier's review, with
`GB_RUN_HELD_OUT=ON` in release with hacks, on the code of PRs #324 and
#325. The programs that are local ran on the maintainer's machine.

| Held-out | Result |
|---|---|
| `cgb-acid-hell` | pass |
| wilbertpol's 16 CGB rows: the `-C` tests, `boot_regs-cgb` and `sprite_priority` | pass, all |
| docboy `apu/ch4` (69 ROMs) | pass, all |
| docboy `double_speed/hdma` (50) | 46 pass, 4 fail |
| docboy `double_speed/timers` (76) | 70 pass, 6 fail |
| Blargg `halt_bug`, the state round trip on the six models | pass, all |
| Prehistorik Man in compatibility mode, 9,000 frames | no difference from SameBoy |
| Demotronic, 18,000 | no difference |
| GBVideoPlayer, 4,000, and GBVideoPlayer2, 5,600 | no difference |

**The ten failures are SameBoy's.** They are the ten SameBoy's CGB-E
fails, named in step 1. As that step asks, they were run again with no
boot ROM: from the handoff, for a million instructions, none of the 195
docboy ROMs diverges from SameBoy, nor for 2,500,000 through the boot ROM.
They are read as D20 says: four count `HDMA5`'s blocks left in double
speed with `SCX` 1 or 3, six a `TIMA` at 262 kHz over a speed switch. The
two oracles disagree, gb-c follows SameBoy, and they become `EXPECT
fail` when the phase closes. Nothing was debugged with any of them.

**One passes where the trace differs from SameBoy.** wilbertpol's
`ly_lyc_153_write-C` writes `LYC` as line 153 begins. gb-c takes the
interrupt one instruction before SameBoy, whose write skips the `STAT`
update in the states where `LY` changes: difference 11, below. The test
passes on gb-c, and the picture is SameBoy's after 400 frames.

**Two pass only with a hack.** Built without `GB_HACKS`, the same run
fails on wilbertpol's `ly_lyc_0_write-C` and `ly_lyc_write-C` too, and on
nothing else. Both write `LYC` in a line's first two dots, and turning H4
alone off is what fails them. H4 came in at step 13 for another test and
was not touched for these. They are `EXPECT fail` without hacks from the
closing on.

**Two had run before.** The review of PR #326 ran `cgb-acid-hell` and
`sprite_priority` by mistake, on a core it had changed for a mutation.
Both passed and nothing was debugged with them.

## Closing review

**The mechanisms.** Each of M1 to M13 is in the code as a mechanism, with
no case for a ROM, a test or a pattern of code; M14 lists what the phase
leaves out.

| Mechanism | Where it lives | What holds it |
|---|---|---|
| M1, M4 the two modes and the small registers | `src/core/cgb.c` | `test_cgb`; Mooneye `misc/bits/unused_hwio-C`; MagenTests `key0_lock_after_boot` |
| M2 the half clock | `bus.c`, `ppu.c`, `timer.c`: ticks inside, clocks in the API | every test before the phase; the committed state digests |
| M3 the banks, the boot ROM and the power-on RAM | `cgb.c`, `bus.c`, `power_on.h` | `sameboy_compare` on the three boot ROMs from `$0000`, `sameboy_post_boot_*`, `sameboy_power_on_ram` |
| M5, M6 the palettes and the picture | `ppu.c` | `cgb-acid2`, `dmg-acid2`, `test_cgb_ppu`, `sameboy_frames_cgb-*` |
| M7 the line | `ppu.c` | Mooneye `ppu/`, AGE, `test_cgb_line` |
| M8 double speed and the switch | `cgb.c`, `timer.c` | AGE `spsw-*`, daid's three, `test_cgb_speed`, `sameboy_compare_speed-*` |
| M9 where a write lands | `write_land.c` | `test_cgb_mode3`, Mealybug, the `sameboy_frames` sweeps at both speeds |
| M10 OAM DMA and the VRAM DMA | `dma.c` | `test_cgb_dma`, `test_hdma`, `test_hdma_hblank`, SameSuite `dma/`, `sameboy_compare_hdma-*` |
| M11 the APU | `apu.c` | Blargg `cgb_sound`, SameSuite `apu/`, `test_cgb_apu`, `test_cgb_apu_ds`, `sameboy_audio_*` |
| M12 the fast serial clock | `serial.c` | `test_cgb_serial`, `sameboy_link_cgb-*` |
| M13 `HALT` and `STOP` | `cpu.c`, `bus.c`, `ppu.c` | AGE `halt/*`, daid's two, `test_cgb_stop` |

`docs/HACKS.md` gains H3 to H9 in this phase, each approved by the
maintainer and behind `GB_HACKS`.

**The questions.** Q1 to Q11 are decided. D11's rows left for the
maintainer entered at the closing ("Step 21: the report rows"). One
question is deferred: whether every CGB-CPU-04 board carries a CGB-C, for
which gbhwdb could not be read; no verdict hangs on it.

**The gate, criterion by criterion.**

| Criterion | Evidence |
|---|---|
| The half clock | "Step 2 as built"; PR #257 on the seven targets |
| CGB-E: no divergence from SameBoy at the start | `sameboy_compare_cgb-*`, `sameboy_compare_cpu_instrs@cgb-e`; Mooneye's three `boot_*`, with the boot ROM and without; MagenTests `key0_lock_after_boot` |
| CGB-E: the acid tests | `cgb-acid2`, `dmg-acid2@cgb-e` |
| CGB-E: the line and mode 3 | the lists named, all pass; the sweeps show no differing frame but those decided below |
| CGB-E: `HALT`, `STOP`, the timing and the OAM DMA | the lists named, all pass |
| CGB-E: the VRAM DMA | SameSuite `dma/`, MagenTests `hblank_vram_dma`, `sameboy_compare_hdma-*` |
| CGB-E: the APU | the thirteen of `cgb_sound`; SameSuite `apu/`; `sameboy_audio_*` |
| Double speed | the lists named pass but AGE's `spsw-tima-cgbE` and `spsw-ch2-lc-delay-cgbBCE`, `EXPECT fail` as on SameBoy (steps 12 and 14); the pause measured in "Step 12 as built" |
| docboy's families | 6,122 tests, 5,747 of them passing; the 375 `EXPECT fail` are SameBoy's too, each read in the step of its mechanism, the held-out ten included |
| The fast serial clock | `test_cgb_serial`; `sameboy_link_cgb-*`, each with a pair that must diverge with no cable |
| CGB-D | "Step 16 as built" |
| CGB-C | AGE, Mealybug and Gambatte: every failure read by family in "Step 17 as built" |
| CGB-B, A and 0 | "Step 18 as built" |
| Unit tests | `test_cgb*`, `test_hdma*`; a DMG cartridge with no boot ROM on palette set `$00` in `test_cgb_ppu` |
| The state round trip | "Step 21: the state round trip of the CGB models" |
| Every earlier test keeps its verdict | the whole suite in release with SameBoy, the held-out tests on and the ten read above as `EXPECT fail`: 14,631 of 14,683 pass and none fails; the 52 skipped need local ROMs |
| Super Mario Bros. Deluxe | "Step 20 as built": 6,000 frames and their audio, no difference |
| Speed | "Step 20 as built": 14.8x one core, 5.5x each of two linked |
| The player | "Step 19 as built"; the checklist passed on the maintainer's machine on 2026-12-23 |
| Dossier review | this section and the next |
| Held-out | "Step 21: the held-out run" |
| Budgets | below |

The maintainer confirmed the closing on 2026-12-23: phase 15 is closed
and phase 16 is the active one. The held-out tests run as gate tests from
then on, docboy's ten as `EXPECT fail`.

**Budgets at closing.** With their headers: `cgb.c` 400 of 400 lines,
`write_land.c` 268 of 400, `state_cgb.c` 300 of 300, the CPU 1,229 of
2,000, the PPU 2,908 of 4,000, the APU 2,263 of 2,500, the timer 296 of
500, the DMA 577 of 600, the bus 844 of 1,000, the serial port 228 of 500
and `state.c` 596 of 600. The SDL3 player has 7,165 lines, over the
indicative 7,000 the phase began with; the maintainer set the figure to
7,500 (2026-12-23). `cgb.c`, `state_cgb.c`, `state.c` and the DMA have no
room for phase 16: its dossier looks at their rows first.

## The differences from SameBoy, one at a time

Every difference from SameBoy of kind (b) noted in this dossier, one that
a program could observe, gathered and put to the maintainer one at a time
at the closing. Those of kind (a), internal to how SameBoy works, change
nothing observable and stay where each step notes them.

Nine were decided while the phase was built, each in the decision log:

| Difference | Decided |
|---|---|
| A byte of a VRAM DMA written while the PPU reads VRAM is lost; SameBoy writes it to a mixed address (step 10) | 2026-12-19: lost, as docboy's hardware ROMs show |
| An OAM DMA copies no extra byte in the `STOP` of a speed switch (step 12) | 2026-12-20: as docboy, and Gambatte agrees |
| The `LCDC.4` glitch byte follows one rule at both speeds (steps 7, 13) | 2026-12-19 and 20: as AGE's pictures |
| The CGB-D's own `LCDC.4` glitch is left out (step 16) | 2026-12-21 |
| `SCY` in double speed lands a dot sooner on the CGB-C and older (step 17) | 2026-12-22: as Gambatte's results |
| The extra length clock reaches `NR44` on the B, A and 0 (step 18) | 2026-12-23: as SameSuite |
| The CGB-0's `PCM12` mask in double speed is left out (step 18) | 2026-12-23 |
| With no boot ROM the time of its search of titles is not counted (step 5) | 2026-12-16 (D19) |
| `NR10`'s corruption table is left out (steps 11, 17) | 2026-12-15 (D18) |

The review of PR #323 added one, and the closing put the rest, on
2026-12-23:

| # | Difference | Decision |
|---|---|---|
| 1 | The hidden frame after a short pause of the LCD: SameBoy repeats the picture (step 6) | Matched: "Step 21: the repeated frame" |
| 2 | With no boot ROM, HRAM holds its power-on values and not the bytes the boot ROM leaves (step 9) | Left: with the boot ROM they agree |
| 3 | A general transfer started in a mode 3 SameBoy drew as a batch shows the tiles as if nothing collided (step 10) | Left: the batch is SameBoy's shortcut, and its dot by dot path agrees with gb-c |
| 4 | The PPU's read of OAM with an OAM DMA and a VRAM DMA both running (step 10) | Left out: SameBoy marks its own case as doubtful, and nothing reaches it |
| 5 | The address bus in the third M-cycle of an interrupt's dispatch: `SP`, where SameBoy leaves `PC` (step 11) | Left: GBCTR describes `SP` |
| 6 | CH1's sweep reloads its timer with 1 during a `DIV` write in SameBoy (`Core/apu.c:673-677`; step 11) | Left out: SameBoy calls it a hack that "will probably break on odd mode" |
| 7 | An M-cycle with no access during an OAM DMA: gb-c runs the PPU and the DMA in it, SameBoy after it (step 13) | Left: the hardware runs both every cycle |
| 8 | SameBoy's audio stamps the sweep's stop of CH1 2 clocks later after a round trip through double speed (step 17) | Left: inaudible, and no read of `NR52` sees it |
| 9 | The `PCM12`/`PCM34` mask on an envelope step in double speed, on the CGB-C and older (step 17) | Left out: no registered test reads it |
| 10 | Four of Gambatte's results on a CGB-C that gb-c gives and SameBoy does not: `TIMA` written after an overflow, the object size changed in the scan (two) and `LYC` on line 153 (step 17) | Left: the hardware is on gb-c's side; the cause of the last three is not traced |
| 11 | The states in which SameBoy moves its own machine when `LYC` is written (`Core/memory.c:1462-1490`), past the one H4 follows (step 6) | Left out: "this hack is disgusting". Of the registered ROMs only a held-out one is known to reach one of them, and it passes on gb-c ("Step 21: the held-out run") |
| 12 | When CH3 of a CGB-B stops, once its length is enabled after the counter has emptied (H9, step 18) | H9 stays, behind `GB_HACKS`: SameSuite's ROM needs it and SameBoy fails it; the exact step is an assumption, as `docs/HACKS.md` says |
| 13 | `LY` read as it changes, on every CGB (reviews of PR #323 and #325) | The AND of both lines, towards the hardware: "Step 21: LY read as it changes" |

| 14 | A `STOP` with a button held, no request pending and an HBlank transfer armed: gb-c reads the mode one M-cycle after SameBoy (step 10) | Left: SameBoy marks its own order there "TODO: verify this", and no hardware test known to us measures it |

The fourteenth was measured with synthetic ROMs, each running `STOP` with
a button held at one M-cycle of a line, 236 positions in a row. After a
reset none diverges on the CGB-E. With the flag left at 1 by an earlier
sleep, one position does, where mode 3 ends in the M-cycle of `STOP`'s
second byte: gb-c sees mode 0 and copies a block, SameBoy still sees
mode 3 and copies none.

One that was on the list is not a difference. The flag a `HALT` leaves for
the VRAM DMA is read at every dispatch, as SameBoy does; it is docboy that
starts a block only on an edge (step 10). docboy's edge was tried at the
closing: of the 742 tests it could reach that run before the held-out
ones, none registered from hardware changes its verdict, and only the unit
case that pins the flag and SameBoy's traces `hdma-irq` and `hdma-irq-ds`
turn red. With no evidence on either side SameBoy's reading stays.

Phase 14's difference 9, the link's lead in plain clocks, is settled: step
15 measured two linked CGBs at each mix of speeds with no divergence, so
it needs no weighting.
## The notes' topics, one by one

| Topic | Where |
|---|---|
| 1. Which revisions enter | D3 |
| 2. The reference revision for the lists | D11 |
| 3. The board is not the chip | D11; deferred: gbhwdb could not be reached from the sessions that built the phase, at the closing either, and no verdict hangs on it, since each list names the model it was verified on |
| 4. Boot ROMs | D9: the pinned source has `cgbE_boot.bin` with the note's SHA-256; one post-boot dump per boot ROM and per mode |
| 5. Power-on RAM by revision | M3; each model's own pattern, with steps 3, 16 and 17; the committed digests are the DMG family's and do not move |
| 6. `NR44` and the extra length clock | step 18 reads both ROMs' sources first |
| 7. The CGB-D's `LCDC.4` glitch | step 16; left out until settled (D3) |
| 8. Cases with no mechanism | D12, D18 |
| 9. The ≤ C family is mostly the DMG | D5 |
| 10. Double speed multiplies the cases | D17: steps 12 to 14 |
| 11. The AGB | "The models" |
| 12. What stays outside the core | D10, D16 |
| 13. Save states and BESS | D13; BESS is phase 22 |
| 14. docboy's CGB tests | D11, D20 |
| 15. Evidence worth gathering | nothing new found by the closing |
| 16. AGE's B and C behaviours SameBoy lacks | step 17: researched or `EXPECT fail` with the analysis; the E's (`spsw-tima-cgbE`, `spsw-ch2-lc-delay-cgbBCE`) the same in steps 12 and 14; both `lcd-align-ly` ROMs pass since step 21 |
| 17. Pictures that live in a README | "Evidence"; MagenTests' rows enter with steps 4, 5 and 10 |
| 18. Local ROMs | step 20, D22 |

## Decision log

| Date | Decision |
|---|---|
| 2026-12-12 | The CGB's dossier is split into many small steps (maintainer; D4) |
| 2026-12-14 | The models follow what a test can tell apart (maintainer; D3) |
| 2026-12-14 | Four local programs are compared with SameBoy's CGB (maintainer; topic 18) |
| 2026-12-15 | Cases with no mechanism stay out until a test needs one, then behind `GB_HACKS` (maintainer; D18) |
| 2026-12-15 | A DMG cartridge on a CGB with no boot ROM gets palette set `$00`; no table by title (maintainer; D19) |
| 2026-12-15 | docboy's CGB ROMs: all, by family, on the native jobs only (maintainer; D20) |
| 2026-12-15 | Gambatte's `cgb04c` results run on the CGB-C, at step 17 (maintainer; D21) |
| 2026-12-15 | Super Mario Bros. Deluxe in the gate; Prehistorik Man, Demotronic and the videos held out (maintainer; D22) |
| 2026-12-15 | The CGB's state in a file of its own with its own row (maintainer; D23) |
| 2026-12-15 | `cgb.c`: a strict row of 400 lines (maintainer; D24) |
| 2026-12-15 | The held-out list (maintainer; D25) |
| 2026-12-15 | Speed: above 10x for one core and 5x each for two linked, in double speed (maintainer; D26) |
| 2026-12-15 | Colour correction: SameBoy's modes and default (maintainer; D27) |
| 2026-12-15 | "Automatic" under "Model", the frontend's choice at load (maintainer; D28) |
| 2026-12-15 | The CGB-E whole, then the other revisions, then the player and the games (maintainer; D29) |
| 2026-12-15 | Colours in the bench confirmed as proposed (maintainer; D10) |
| 2026-12-15 | The lists' models confirmed as proposed (maintainer; D11) |
| 2026-12-15 | docboy's held-out families: `apu/ch4`, `double_speed/hdma` and `double_speed/timers` (maintainer; D25) |
| 2026-12-15 | MagenTests' ROMs are registered with the steps of their mechanisms, 4, 5 and 10, not in step 1 (maintainer; D11) |
| 2026-12-15 | The half clock confirmed as proposed, SameBoy's split; the PPU's lone tick waits for step 13 (maintainer; D6) |
| 2026-12-16 | D5, D7, D8 and D9 confirmed as proposed; `state.h` counts in `state_cgb.c`'s row (maintainer; step 3) |
| 2026-12-16 | A CGB's frame with the LCD off is white, `$7FFF`; the palettes start as SameBoy's; objects are fetched with `LCDC.1` clear from step 4 (maintainer; step 4, Q1-Q3) |
| 2026-12-16 | The general transfer enters in step 5, HBlank transfers and the conflicts in step 10; with no boot ROM the handoff follows the time of the licensee check, not of the search of titles (maintainer; step 5, Q1-Q2) |
| 2026-12-19 | The CGB-E follows AGE's `m3-bg-lcdc` pictures where SameBoy's single speed fails them: a set `LCDC.4` on the clock of a tile data read gives the last unsigned byte (maintainer; step 7) |
| 2026-12-19 | A VRAM DMA byte written while the PPU holds the VRAM bus in mode 3 is lost, as docboy's hardware-verified collision ROMs show, where SameBoy's CGB-E writes it to a mixed address; a mechanism, not behind `GB_HACKS` (maintainer; step 10, D18) |
| 2026-12-20 | SameBoy's CGB-E `NR43` glitch tables enter behind `GB_HACKS` as H3: phase 8's synthetic `NR43`/`NR42` ROM of the gate differs in audio without them (maintainer; step 11, D18) |
| 2026-12-20 | `AGENTS.md`, rule 8, names D18's tables as a scoped exception to "no tables of observed results" in a hack (maintainer; review of PR #277, Q1) |
| 2026-12-20 | An OAM DMA copies no byte for the `STOP` of a speed switch, as docboy's `double_speed/dma` ROMs show, where SameBoy's `stop()` runs it once more and fails five of them (maintainer; step 12, difference 2) |
| 2026-12-20 | The landing map of writes leaves `bus.c` for `write_land.c`, with a strict row of 400 lines (maintainer; before step 13) |
| 2026-12-20 | SameBoy's `LYC` write case of a CGB and its double-speed `STAT` write case enter behind `GB_HACKS` as H4 and H5: the double-speed trace ROMs diverge without them (maintainer; step 13, D18) |
| 2026-12-20 | The `LCDC.4` glitch byte follows one rule at both speeds, AGE's and docboy's; `ds-objects-lcdc4` is held to its difference from SameBoy (maintainer; step 13) |
| 2026-12-21 | SameBoy's step back of the duty position on an `NRx4` write enters behind `GB_HACKS` as H6, on the CGB-D and E: SameSuite's `channel_1_freq_change_timing-cgbDE` fails without it (maintainer; step 14, D18) |
| 2026-12-21 | AGE's `spsw-ch2-lc-delay-cgbBCE` is registered `EXPECT fail` with a comparison pinned at no divergence: SameBoy fails it and gb-c follows SameBoy (maintainer; step 14) |
| 2026-12-21 | SameBoy's LFSR of `$0055` at a start of CH4 on alignment 3 with divisor 0 enters behind `GB_HACKS` as H7, on the CGB-D and E; confirmed the same day with the corrected figure, that it swaps 14 of docboy's ROMs for 14 and gains none (maintainer; step 14, D18) |
| 2026-12-21 | The CGB-D keeps SameBoy's short channel 1 restart hold; SameSuite's `channel_1_sweep_restart_2` is `EXPECT fail` on it, as on SameBoy (maintainer; step 16) |
| 2026-12-21 | The CGB-D's own `LCDC.4` glitch stays out: the D reads the tile index as the E does; a difference of kind (b) (maintainer; step 16) |
| 2026-12-21 | SameBoy's CGB-D `NR43` maps enter behind `GB_HACKS` as H8 (maintainer; step 16, D18) |
| 2026-12-22 | AGE's five `cgbBC` ROMs of the "odd mode" and `spsw-ch2-lc-delay-cgbBCE` are `EXPECT fail` on the CGB-C, each pinned to SameBoy's C with no divergence (maintainer; step 17) |
| 2026-12-22 | H6, the `NRx4` step back, covers the CGB-C too, with SameBoy's condition of an odd countdown, behind `GB_HACKS` (maintainer; step 17) |
| 2026-12-22 | `SCY` written in double speed lands a dot before its M-cycle, with `SCX`, on the CGB-C's family, as 15 of Gambatte's `cgb04c` pictures show; the CGB-D and E stay as SameBoy, which lands it as the M-cycle starts (maintainer; step 17) |
| 2026-12-23 | The CGB-0 takes its own OAM DMA collision, as SameBoy's: the byte copied becomes the CPU's value (maintainer; step 18) |
| 2026-12-23 | The CGB-A is a model of its own, as SameBoy's, no longer a name for the CGB-B (maintainer; step 18, changes D3) |
| 2026-12-23 | The CGB-0's `PCM12` mask in double speed stays out, a difference of kind (b) (maintainer; step 18) |
| 2026-12-23 | The CGB-B's late stop of channel 3 enters behind `GB_HACKS` as H9: SameSuite's `channel_3_extra_length_clocking-cgbB` fails without it (maintainer; step 18, D18) |
| 2026-12-23 | The extra length clock of the CGB-B, A and 0 reaches `NR44`, as SameSuite's `channel_4_extra_length_clocking-cgb0B` shows, where SameBoy leaves it out; a difference of kind (b) (maintainer; step 18) |
| 2026-12-23 | The addendum of D16, the player, approved as written: "Automatic" first in "Model" and the default of a new settings file, "For GB" for the games with no colour, SameBoy's curves on an SGB and a borrowed border too (maintainer; step 19) |
| 2026-12-23 | The SDL3 player's indicative budget goes from 7,000 to 7,500 lines: it ends the phase at 7,157 (maintainer; step 21) |
| 2026-12-23 | A CGB repeats its picture for the hidden frame after a short pause of the LCD, as SameBoy's does (maintainer; step 21) |
| 2026-12-23 | `LY` read on the dot it changes is the AND of the old line and the new one on the CGB-D and E, as AGE's `lcd-align-ly-cgbE` and docboy's `ly_bug_*` show, where SameBoy gives one of the two; a difference of kind (b) (maintainer; step 21) |
| 2026-12-23 | The same rule on the CGB-C, B, A and 0, two dots long in single speed, where line 153 is also held a dot longer, as AGE's `lcd-align-ly-cgbBC` shows (maintainer; step 21, after the review of PR #325) |
| 2026-12-23 | The other differences from SameBoy stay as they are, documented, H9 among them, each decided on its own (maintainer; step 21, "The differences from SameBoy, one at a time") |
| 2026-12-23 | The ROM reports' rows that waited for the CGB are registered before the closing, SameSuite's 17 on the CGB-C among them (maintainer; step 21, changes D11) |
| 2026-12-23 | The exception in `AGENTS.md` for gb-cycle's `whichboot` fixtures covers the CGB-E's picture committed here with one grey corrected, made by `make_references.py` from the pinned file (maintainer; step 21) |
| 2026-12-23 | Phase 15 is closed: every criterion of its gate is met (maintainer; "Closing review") |

## Evidence

What follows is the pre-research note of 2026-12-14, kept as it was
written but for its headings and for its list of topics, which the
table above replaces; topics 17 and 18 keep their text. Nothing in it
was run on gb-c.

## Evidence: the question

The maintainer's plan is that phase 15 brings every CGB revision SameBoy
has. Before that, the question is whether the revisions really differ in
SameBoy, or whether some are a name for another, as the DMG-A is for the
DMG-B (`docs/research/dmg-revisions.md`).

**Answer (read):** SameBoy has six CGB models, `GB_MODEL_CGB_0` and
`_CGB_A` to `_CGB_E`, and one AGB, `GB_MODEL_AGB_A`, with a Game Boy
Player variant, `GB_MODEL_GBP_A` (`Core/model.h:25-33`). `GB_MODEL_AGB_0`,
`_AGB_B`, `_AGB_E` and `_GBP_E` are named and commented out. **No two of
the six CGB models are the same in the core:** each is told from its
neighbour by at least one emulated behaviour. But they are far from evenly
spread. They form two families, 0–C and D–E, and inside the first one the
differences are few and narrow:

| Pair | Emulated differences | What they are |
|---|---|---|
| CGB-0 / CGB-A | 2 | the boot ROM (wave RAM left alone), one `PCM12` bit pattern in double speed |
| CGB-A / CGB-B | 1 | a CPU write that collides with an OAM DMA |
| CGB-B / CGB-C | 2 | the extra length clock on `NRx4`, the same DMA collision |
| CGB-C / CGB-D | about 30 sites | the PPU's line 153, `LY`=`LYC`, the fetcher, palette writes, OAM blocking, most of the APU's glitches, `PCM12`/`PCM34`, power-on RAM, `$FEA0`–`$FEFF` |
| CGB-D / CGB-E | about 12 sites | the boot ROM, power-on RAM, `$FEA0`–`$FEFF`, `RP`, VRAM reads, a halted DMA, the HDMA collision, the `NR43` glitch, two D-only cases |
| CGB-E / AGB-A | about 20 sites | the boot ROM, the APU's digital mix, wave RAM access, infrared, frame parity |
| AGB-A / GBP-A | 0 in the core | switch bounce only |

SameBoy's frontends default to the CGB-E (`SDL/configuration.c:51`,
`libretro/libretro.c:66-67`, `Tester/main.c:370`), and its author says the
`NR43` glitch "is currently only 100% accurate in CGB-E mode, where my
specific CGB-E is currently emulated" (`Core/apu.c:1453-1454`).

**A reading aid.** The models are ordered numbers, DMG-B `$002` to AGB-A
`$207`, so a test such as `gb->model <= GB_MODEL_CGB_C` is also true for
the DMG-B, the MGB and the SGBs. Most "C against D" sites below therefore
say "the CGB-D changed it; the CGB 0–C still behave as the DMG does", and
gb-c already has the older behaviour.

## Evidence: the boot ROMs

**Read.** SameBoy asks for four colour boot ROMs: `GB_BOOT_ROM_CGB_0` for
the CGB-0, `GB_BOOT_ROM_CGB` for A to D, `GB_BOOT_ROM_CGB_E` for the E and
`GB_BOOT_ROM_AGB` for the AGB-A and the GBP-A (`Core/gb.c:1665-1680`). Its
own open boot ROMs are three: `cgb0_boot`, `cgb_boot` and `agb_boot`, all
built from `BootROMs/cgb_boot.asm` with `CGB0` or `AGB` defined; there is
no `cgbE` one, and its SDL frontend falls back to `cgb_boot` when a
`cgbE_boot.bin` is missing (`SDL/main.c:1046-1049`). In the source, `CGB0`
drops the loop that writes `$00`, `$FF`, ... to wave RAM
(`cgb_boot.asm:21-30`), and `AGB` adds `inc b`, makes `F` `$00` instead of
`$80` and changes one colour of the animation (`:217-219`, `:592-596`,
`:913-929`).

**Measured**, on the five official images the maintainer keeps outside the
repository (each 2,304 bytes):

| Image | SHA-256 (first 8) | Against `cgb_boot.bin` |
|---|---|---|
| `cgb0_boot.bin` | `3a307a41` | 602 bytes differ, from `$00A2` to `$0601`: code moved by 11 bytes |
| `cgb_boot.bin` | `b4f2e416` | — |
| `cgbE_boot.bin` | `c56299be` | 2 bytes: `$0409`–`$040A`, `04 01` becomes `80 FF` |
| `cgb_agb0_boot.bin` | `fe2d4540` | 9 bytes, `$00F2`–`$00FB` |
| `cgb_agb_boot.bin` | `fe3cceb7` | the same 9 bytes and the 2 of `cgbE` |

The two bytes are the operand of `LD DE,$0104` at `$0408`, which becomes
`LD DE,$FF80`: the routine that draws the logo reads it from the copy in
HRAM instead of from the cartridge a second time. The check at `$00D0`
already compares HRAM with the boot ROM's own logo in both images. The 9
bytes of the AGB replace `JR +2` and two `NOP`s by a sequence that ends in
`INC B`.

**Inferred.** The CGB-E's boot ROM is the CGB's with the "logo TOCTTOU"
closed, the same fix Pan Docs describes between `AGB0` and `AGB` ("Power
Up Sequence", "Bypass"). Pan Docs lists nine official boot ROMs and no
CGB-E one; the image exists, and SameBoy and the SHA-256 above agree on
it, so Pan Docs is incomplete here. The change moves no timing (the same
instruction, the same length) and leaves the same registers, which fits
Mooneye having one `boot_div-cgbABCDE`. It can only be seen by a cartridge
that answers the two logo reads differently, which no test ROM does. The
CGB-0's boot ROM is shorter, so its `DIV` at `$0100` differs: Mooneye has
`boot_div-cgb0` beside `boot_div-cgbABCDE`.

## Evidence: differences by revision, as SameBoy has them

"≤ C" means the CGB-0, A, B and C, and with them the pre-CGB models where
the note says "as the DMG".

### CGB-0 only

- **Boot ROM** (above): wave RAM is not written. SameBoy's comment says
  "Initialized by CGB-A and newer, 0s in CGB-0", and its `reset_ram()`
  sets nothing for any CGB (`Core/gb.c:1583-1593`).
- **`PCM12` in double speed:** when channel 2's envelope ticks, the mask
  kept for the `PCM12` read glitch is `$1F` instead of `$3F` if the volume
  is 1 and the envelope goes up. "CGB-0 behavior is instance specific and
  non-deterministic. Emulated behavior follows my CGB-0"
  (`Core/apu.c:583-597`).
- Not emulation: the colour of the borrowed border's shell
  (`Core/display.c:261-263`, also `:264-266` for the CGB-A).

### CGB-0, A and B (≤ B)

- **Extra length clock:** enabling the length counter on `NR14`, `NR24`
  or `NR34` while the frame sequencer's next step does not clock length
  ticks it once. On the CGB-0, A and B the tick happens whatever bit 6 of
  the written value is (`Core/apu.c:2025`, `:2138`). SameSuite names it:
  `channel_1_`, `channel_2_` and `channel_4_extra_length_clocking-cgb0B`,
  and for channel 3 one ROM for the `cgb0` and another for the `cgbB`.
  **SameBoy has no such case on `NR44`** (`Core/apu.c:2262`), though
  SameSuite has the channel 4 ROM: see the topics.

### CGB-B alone, and CGB-0 and A alone

- **A CPU write while an OAM DMA uses the bus** (`Core/memory.c:1857-1867`):
  the OAM byte the DMA is writing becomes its old value ANDed with the
  CPU's on the CGB-B, as on the pre-CGB models; it becomes the CPU's value
  on the CGB-0, the CGB-A and the AGB, unless the CPU wrote to OAM; and it
  is left alone on the CGB-C, D and E. On the CGB-E and the AGB the write
  then goes on to memory at the DMA's source address when that is below
  `$A000`. A comment next to it says "This is cart specific! Everdrive 7X
  on a CGB-A or 0 behaves differently" (`:1841`). This is the only thing
  that tells the CGB-A from the CGB-B.

### CGB-0 to C (≤ C) against D and later

PPU and memory:

- **Line 153:** `LY` reads 153 for 4 counts and `LY`=`LYC` then compares
  with nothing; from the CGB-D, 2 counts, and the comparison keeps 153.
  In single speed, ≤ C also shows `LY` = 0 earlier
  (`Core/display.c:2222-2232`).
- **`STAT` bit 2 while no line is compared:** cleared on ≤ C in single
  speed, kept from the CGB-D and in double speed (`Core/display.c:532`).
- **The fetcher's Y:** ≤ C read `SCY` again for each bit plane, as the
  DMG; the CGB-D and later use the one taken with the tile
  (`Core/display.c:945-948`, `:974`, `:1023`). Pan Docs says the same
  ("Scrolling": "All models before the CGB-D read the Y coordinate once
  for each bitplane ... CGB-D and later use the same Y coordinate").
- **Palette writes in mode 3** (`BGP`, `OBP0`, `OBP1` on a CGB, single
  speed): they land one clock earlier from the CGB-D
  (`Core/sm83_cpu.c:37-39`, `:205-216`).
- **OAM reads at the edges of mode 2 and mode 0:** in double speed, ≤ C
  do not block reads at the start of mode 2; in single speed, the CGB-D
  and later keep reads blocked one count into mode 0
  (`Core/display.c:1775`, `:2093`).
- **VRAM reads at the end of mode 3** (single speed, tile data address
  with bit 12 set, the fetcher's without): ≤ C read `$00`
  (`Core/memory.c:318-320`).
- **`PCM12` and `PCM34`:** ≤ C AND the read with a glitch mask; from the
  CGB-D the read is clean (`Core/memory.c:641`, `:646`; `Core/apu.h:152`).

APU, where ≤ C keep the DMG's behaviour unless said:

- **`NRx2` written while the channel plays** ("zombie mode"): ≤ C apply
  the write as two, through `$FF` (`Core/apu.c:562-568`).
- **`NR10`:** the write glitches of `nr10_write_glitch()` are all ≤ C
  (`Core/apu.c:1226-`), one with a table its author calls "instance
  specific", listing six units that disagree (`:1229-1237`); the negate
  flag is taken as always used (`:1859-1861`); the sweep's reload timer on
  a trigger is longer by one in some phases (`:2003`); and in double speed
  a write of shift 0 holds the sweep for a clock (`Core/sm83_cpu.c:310`).
- **Channels 1 and 2:** the delay to the first sample after a trigger
  depends on the speed only on ≤ C (`Core/apu.c:1954`).
- **`NR30` cleared while channel 3 plays:** the sample byte is replaced
  on ≤ C when the wave form was just read (`Core/apu.c:2054`).
- **Channel 4:** the counter's reload on a trigger and on an `NR43` write
  has different offsets, most of them only in double speed
  (`Core/apu.c:1321`, `:1350`, `:1380-1395`, `:1421`, `:2200-2207`); the
  `NR43` write goes through `$FF` and sees the counter ORed with its
  neighbour (`:1470`, `:1749-1770`, `:2209-`). Its comment: "Restarting a
  channel in double speed mode under CGB-C and older is not accurate if
  the divisor is 0 or 1" (`:1304`).

Power-on RAM: the CGB-0 to C share one WRAM pattern (zero where address
bits 3 and 11 differ, mostly ones elsewhere); the CGB-D has its own (a
random byte, ORed or ANDed with another by bit 11); the CGB-E, the AGB and
the MGB have plain random bytes (`Core/gb.c:1456-1513`). HRAM is plain
random on every CGB, and OAM is left to the boot ROM (`:1517-1560`).

`$FEA0`–`$FEFF`: on ≤ C a RAM of its own, with address bits 3 and 4
ignored; on the CGB-D the same RAM with another mask (`$FEC0` and above
all map to `$FEFx`); on the CGB-E and the AGB no RAM: a read gives the
address's high nibble twice (`Core/memory.c:502-535`, `:1330-1363`). Pan
Docs agrees in outline ("Memory Map", "FEA0–FEFF range": "revisions 0-D
... masked with a revision-specific value"; "revision E, AGB, AGS, and
GBP, it returns the high nibble ... twice").

### CGB-D alone

- **The `LCDC.4` glitch:** when bit 4 changes during the fetch, the CGB-D
  reads tile data `$00` and other models take the tile index as data
  (`Core/display.c:874-895`, after Mealybug's PPU document).
- **The `NR43` glitch** has a table of its own (`Core/apu.c:1487-1493`,
  `:1578-`); "My CGB-D, under rare cases, samples a second intermediate
  value, and this is not currently emulated" (`:1454-1455`).
- **Channel 1's restart hold** is the DMG's, two clocks shorter than on
  every other CGB (`Core/apu.c:2019`).

### CGB-D and E together

- **Double speed:** the envelope tick of the frame sequencer is put off
  to the next pass of the `DIV` loop (`Core/apu.c:736-738`;
  `Core/timing.c:319-321`).
- **Channels 1 and 2:** a phantom duty step on a trigger and when the
  period's high bits change (`Core/apu.c:1922`, `:1947-1964`;
  `Core/apu.h:106` calls its `delay` field a "hack for CGB D/E phantom
  step"). SameSuite: `channel_1_freq_change_timing-cgbDE` against
  `-cgb0BC`.

### CGB-E alone, or E and later

- **Boot ROM** (above).
- **`RP` bit 4** reads 0 on the CGB-E and 1 on every other model
  (`Core/memory.c:725-727`).
- **A halted OAM DMA:** the CGB-0 to D (and the pre-CGB models) find no
  objects in mode 2 while a DMA is frozen by `HALT` or `STOP`; the CGB-E
  and the AGB scan normally (`Core/display.c:621-629`).
- **VRAM reads at the end of mode 3:** the CGB-E and the AGB return the
  last value of the CPU's VRAM bus and then latch the new one
  (`Core/memory.c:324-328`).
- **HDMA against the PPU's fetch:** in single speed only the CGB-E writes
  the byte to a corrupted address; "They happen only on my CGB-E"
  (`Core/memory.c:1956-1968`).
- **The `NR43` glitch:** the CGB-E and the AGB share its two tables
  (`Core/apu.c:1532`, `:1668`).

### AGB-A (and GBP-A) against every CGB

- **Boot ROM:** B is one more and F is `$00` at `$0100` (above; Pan Docs,
  "Power Up Sequence"; Mooneye `boot_regs-A`, `boot_div-A`).
- **APU mix:** digital, with no per-channel DAC, so a channel with its
  DAC off still counts; channel 3 is inverted; `NR51` works differently
  (`Core/apu.c:150-155`, `:196-216`, `:465-467`).
- **Wave RAM while channel 3 plays:** reads give `$FF` and writes are
  ignored (`Core/apu.c:1214-1216`, `:1792`; Pan Docs, "Audio Registers",
  citing SameSuite `channel_3_wave_ram_locked_write`); none of the CGB's
  wave glitches (`:897`, `:1081`, `:2051`); a case of its own when the
  length counter stops the channel (`:766-`).
- **`NR43`:** "AGB behavior is very glitchy and incosistent ... This is a
  *very* rough approximation" (`Core/apu.c:1495-1522`).
- **Infrared:** no receiver (`Core/timing.c:145`; `Core/memory.c:728`).
- **Frame parity and repeat:** `is_odd_frame` starts set and is counted
  in time, not in frames; turning the LCD off does not flip it; the
  repeated frame comes after another delay (`Core/gb.c:1770`;
  `Core/display.c:1517-1526`, `:2206`; `Core/memory.c:1544-1547`).
- **The OAM DMA collision:** as the CGB-0 and A (above).
- Not emulation of the chip: the colour curve (`Core/display.c:372`),
  the interference noise (`Core/apu.c:287-308`), the border and the
  bounce of the buttons (`Core/gb.c:127`; `Core/joypad.c:8-15`). The
  GBP-A differs from the AGB-A only in having no bounce.

### What SameBoy itself calls uncertain

- "Unverified": the AGB's power-on WRAM (`Core/gb.c:1459`).
- Instance specific, by its own comments: the CGB-0's `PCM12` mask
  (`apu.c:583`), the `NR10` corruption table (`apu.c:1229`), every `NR43`
  glitch (`apu.c:1444-1446`), the single-speed HDMA collision
  (`memory.c:1958`), the DMA collision (`memory.c:1841`), and a block on
  HDMA and the data bus that is compiled out as depending on "my specific
  GB-Live32" (`memory.c:1922-1928`).
- "TODO: Tested: 0, B and C" for one channel 1 and 2 case
  (`apu.c:1920`): the CGB-A's place in the ≤ C family is assumed there,
  not measured.

## Evidence: what the tests can tell apart

| Suite | Devices | Names that split CGB revisions |
|---|---|---|
| Mooneye | one unit each of CPU CGB, A, B, C, D and E, and AGB 0, A, B (README, "Hardware testing") | only `boot_div-cgb0` against `boot_div-cgbABCDE`; `-C` is every CGB, AGB and AGS, `-A` the AGB and AGS |
| AGE | CGB-B, CGB-C and CGB-E (c-sp v7.0 how-to); **no CGB-D** | `-cgbBC` against `-cgbE` (and `-ncmBC`/`-ncmE` in DMG mode) for `ly`, `lcd-align-ly`, `oam-read`, `stat-mode`, `spsw-interrupts`, `spsw-tima`; `-cgbBCE` for the rest |
| Mealybug Tearoom | references `_cgb_c` (27) and `_cgb_d` (20) | 7 of the 20 shared tests differ (measured): `m3_bgp_change` 864 pixels, `m3_bgp_change_sprites` 716, `m3_lcdc_obj_en_change_variant` 144, `m3_obp0_change` 42, `m3_scy_change` 6,217, `m3_window_timing` 138, `m3_window_timing_wx_0` 144; seven `*2` tests have a CGB-C picture only |
| SameSuite | not stated per test; c-sp: "some apu tests only work on CPU CGB E" | `-cgb0`, `-cgbB`, `-cgb0B`, `-cgb0BC`, `-cgbDE` (above) |
| Gambatte | `cgb04c`: a `CGB-CPU-04` board, "CPU CGB C" per c-sp | none: 3,154 results on that one device |
| Blargg (c-sp pictures) | CGB-B and CGB-E | `cgb_sound` fails its test 3 on a CGB-B and passes on C and E |
| docboy | one CGB, revision not published | none; its list runs SameSuite ROMs it names `-cgbE` and `-cgbDE`, so its unit is probably an E (inferred). 6,974 ROMs, 4,247 of them `double_speed` |

**Inferred from the names** (measured in the next section). The suites agree with SameBoy's two families: AGE's
`cgbBC`/`cgbE` split falls on line 153 and OAM blocking, Mealybug's C/D
split on palette writes and `SCY`, SameSuite's on the APU cases named
above. What they do not cover is the rest: **nothing but one boot test
tells the CGB-0 from the CGB-A, and no test found names the CGB-A alone.**
The CGB-A to B and D to E differences in SameBoy rest on its author's
units and on no public ROM found here, AGE's `cgbE` tests aside, which
cannot tell a D from an E.

## Evidence: the tests run on SameBoy at every revision

**Measured** (2026-12-14) with a throwaway harness outside the repository:
SameBoy's core at the pinned commit, the official boot ROM of each model,
and the 176 ROMs of c-sp v7.0's AGE, SameSuite, Mooneye `misc/` (both
copies) and Mealybug `ppu/` and `dma/` folders, each run on the CGB-0, A,
B, C, D and E and on the AGB-A. A ROM is judged by its registers at
`LD B,B`, or by the frame two VBlanks later against every CGB picture it
has. The archive is the one in the maintainer's `emu/roms/test` (same
SHA-256 on the files compared). This measures SameBoy's model of each
revision, not the hardware.

Verdicts in the order 0, A, B, C, D, E:

| Pattern | ROMs | Which |
|---|---|---|
| same on all six | 60 pass, 24 fail, 9 time out, 20 pictures | the time-outs are wilbertpol's `misc/`, which do not end in `LD B,B` |
| fail ≤ C, pass D and E | 38 | 34 SameSuite `apu/` ROMs with no revision in their name (c-sp: "only work on CPU CGB E"), `channel_1_freq_change_timing-cgbDE`, `channel_4_freq_change`, AGE `ly-ncmE` and `oam-read-ncmE` |
| pass ≤ C, fail D and E | 5 | AGE `ly-dmgC-cgbBC`, `ly-ncmBC`, `oam-read-dmgC-cgbBC`, `oam-read-ncmBC`; SameSuite `channel_1_freq_change_timing-cgb0BC` |
| picture of the C on ≤ C, of the D on D and E | 8 | Mealybug's seven C/D pairs above, each matched with 0 pixels on its side, `m3_scy_change2` (C picture only: 0 pixels on ≤ C, 280 on D and E), and AGE `m3-bg-bgp` (`ncmBC` on ≤ C, `ncmE` on D and E) |
| pass 0, A and B only | 3 | SameSuite `channel_1_` and `channel_2_extra_length_clocking-cgb0B`, `channel_3_extra_length_clocking-cgb0` |
| pass 0 only, or all but 0 | 2 | Mooneye `boot_div-cgb0`, `boot_div-cgbABCDE` |
| fail D only | 1 | SameSuite `channel_1_sweep_restart_2` |
| D alone further from the picture | 6 | Mealybug `m3_lcdc_tile_sel_change`, `_win_change` and their `2` versions; AGE `m3-bg-lcdc`, `m3-bg-lcdc-nocgb` |

So the two families are what the tests see: **51 of the 176 ROMs give one
answer on the CGB-0 to C and another on the D and E**, SameSuite among
them. Inside the families: three ROMs tell B from C, two tell the 0 from
the A, one tells the D from the E, and **none tells the A from the B**.

What the run also shows:

- **The CGB-D's `LCDC.4` case disagrees with the CGB-D's own picture.**
  On `m3_lcdc_tile_sel_change`, every model but the D is 8 pixels from
  both Mealybug pictures (which are the same); SameBoy's D is 520. On
  `_win_change` 8 against 260. The case SameBoy gives the D alone
  (`Core/display.c:884-895`) moves it away from Mealybug's CGB-D
  reference.
- **`channel_4_extra_length_clocking-cgb0B` fails on all six,** as
  `NR44` having no ≤ B case predicted; and
  `channel_3_extra_length_clocking-cgbB` fails on all six, the B
  included, while the `-cgb0` one passes on the 0, A and B.
- **AGE separates B and C from E where SameBoy does not.** SameBoy fails
  `stat-mode-dmgC-cgbBC`, `stat-mode-ncmBC` and `spsw-interrupts-cgbBC`
  on every revision and passes their `cgbE` twins on every revision; it
  fails both `lcd-align-ly` and both `spsw-tima` ROMs and
  `spsw-ch2-lc-delay-cgbBCE` everywhere. On some of them it logs "ROM
  triggered a PPU odd mode, which is currently not supported". For those
  behaviours SameBoy's CGB-B and C answer as its E does, so they are not
  an oracle of the B and C there.
- The AGB-A differs from the CGB-E on ten ROMs: it passes Mooneye's
  `boot_regs-A` and `boot_div-A` and SameSuite's
  `channel_1_freq_change_timing-A`, and fails `boot_regs-cgb`,
  `boot_div-cgbABCDE`, `channel_1_freq_change_timing-cgbDE`,
  `channel_4_freq_change` and three channel 3 ROMs
  (`channel_3_restart_during_delay`, `_wave_ram_locked_write`,
  `_wave_ram_sync`).

## Evidence: reference pictures that live only in a README (topic 17)

**Reference pictures that live only in a README (MagenTests,
nitro2k01).** Maintainer's note (2026-12-14): the MagenTests release
the report list names (0.5.0, `tests/roms/reports/magen.toml`) ships
no reference pictures, so gb-cycle's fixtures
(`crates/gb-test-runner/data/magen/fixtures`) were made by hand from
the pictures in the README; nitro2k01's
(`crates/gb-test-runner/data/nitro2k01`) the same way. gb-c has no
nitro2k01 report yet. gb-cycle's fixtures are not hardware truth for
the CPU or the PPU (`AGENTS.md`, "Oracles and their role"), so gb-c
does not copy them. **Proposal:** fetch the pictures from the
author's repository, pinned by commit with a SHA-256 each, as docboy's
ROMs are fetched; where one cannot be compared as it is, the bench
converts it by a rule written in the test list (crop, integer scale,
colour map), and the dossier records the rule.

What follows was checked on 2026-12-14. **Read** is the README's
text; **measured** is counted on the downloaded files, and on
gb-cycle's fixtures on the maintainer's machine, compared by shade
after the stated conversion; **inferred** is neither.

*MagenTests* (`alloncm/MagenTests`; tag `0.5.0` is `3f9c090`, also
the head of `master`). Read: the README links three pictures under
`images/` and gives two ROMs prose only.

| Picture | Measured | Used by |
|---|---|---|
| `hardware_screenshot.jpg` | JPEG, 960×640: a 640×576 picture (4×) at (160, 32) inside black bars, 185 colours from the compression; green about (0, 215, 0), blue about (0, 15, 255) | `bg_oam_priority`; read: "Screenshot from Original CGB hardware", run by ISSOtm |
| `oam_internal_priority_expected_sameboy.png` | PNG, 318×295, three colours: white, (0, 213, 0), (255, 0, 0) | `oam_internal_priority`; by its name a SameBoy screenshot, not hardware |
| `expected_green_screen.png` | PNG, 641×574: (0, 255, 0) over 640×574, and one column of window edge | `hblank_vram_dma`, `ppu_disabled_state`, the three `mbc_oob_sram_*` |

- Measured: `hardware_screenshot.jpg`, cropped to its 640×576, taken
  one sample per 4×4 block and each channel cut at half, is gb-cycle's
  `bg_oam_priority.png` pixel for pixel. So that fixture is a
  mechanical conversion, and gb-c can repeat it from the author's
  file.
- Measured: the SameBoy screenshot is exact 2× blocks at every even
  row offset from 0 to 8, since its margins are white, and it is 318
  wide and 295 high, not 320×288. gb-cycle's fixture matches it at
  offset (0, 8), with two columns and one row of white added. The
  picture alone does not say where the screen sits in it: the offset
  has to come from the ROM's source (its objects' coordinates), or
  this row is compared with SameBoy's own CGB output instead, which
  is what the picture is.
- Read: `key0_lock_after_boot` has no picture, only "The screen
  should be all green!". Inferred: gb-cycle reuses `green.png` for
  it.
- Measured: `expected_green_screen.png` is not a multiple of 160×144.
  Inferred: an "all green" reference is better stated as what the
  README says (every pixel the one colour) than as a converted
  picture.
- Measured: the three pictures show three greens, (0, 215, 0),
  (0, 213, 0) and (0, 255, 0), and gb-cycle's fixtures use
  (0, 255, 0). Inferred: each is one CGB colour through a different
  colour curve, so a reference must name the colour as the CGB holds
  it (15-bit) or the curve its picture was taken with, as the suites'
  palettes are declared for the DMG (`docs/research/phase-4.md`, D2).
- Measured: the eight ROMs are assets of the release (one fetched,
  HTTP 200; gb-cycle's `sources.report.toml` holds a SHA-256 for
  each, which `AGENTS.md` lets gb-c reuse after checking it). Not
  checked here: the list of the release's assets, which the session
  could not read; that it holds no pictures is the maintainer's
  word.

*nitro2k01*, three tests in two repositories.

- `whichboot.gb` (`nitro2k01/whichboot.gb`, `main` at `137c95d`; the
  ROM is the only file in the release's `whichboot-v1_1.zip`).
  Read: "Reference values for hardware" has a picture per console,
  `screenshots/whichboot-{dmg0,dmg,gbp,sgb,sgb2,gbc0,gbc,gba}.png`,
  and the registers and timing as text beside each. Measured: all
  eight are 320×288, exact 2×; BGB's green palette on the DMG ones,
  greys on the three CGB and AGB ones. **Measured: none is the
  reference of the released ROM.** Each differs from gb-cycle's
  fixture in the version digit at the top right, `1.0` in the README
  and `1.1` in the fixture (27 pixels), and the SGB and SGB2 pictures
  in one more digit of the timing line, 5 against 8 (37 pixels in
  all). Read: the README says the SGB's timing value moves with the
  header's contents. Inferred: v1.1's header differs from v1.0's at
  least in its global checksum, so the value may move on hardware
  too; and gb-cycle's eight fixtures were redrawn, or taken from an
  emulator running v1.1, so the SGB's digit is that emulator's
  answer. No hardware picture of v1.1 was found in the repository. The choices for gb-c: run the
  v1.0 ROM (tag `v1.0`, if its release still has it) against the
  README's pictures, or judge v1.1 on the README's text (registers,
  `LY`, the `DIV` range) and say that no hardware picture backs the
  SGB rows.
- `windesync-validate` (`nitro2k01/little-things-gb`, `main` at
  `ce015ca`, the commit of the tags `Win-desync-v1.0` and
  `Double-halt-cancel-v1.0`). Read: its README names
  `windesync-validate/images/windesync-reference-sgb.png` as the
  reference, "digitally captured from my Super Gameboy using a Saleae
  logic analyzer clone"; `images/screenshot.png` is BGB's. Measured:
  the reference is 160×144 in three greys, (255, 255, 255),
  (191, 191, 191), (63, 63, 63), and equals, shade for shade, both
  BGB's screenshot at half size and gb-cycle's fixture. This one is
  a hardware reference, on an SGB, usable as it is once its three
  greys are declared.
- `double-halt-cancel` (same repository and commit). Read: the
  README shows emulator screenshots only; `images/bgb-dmg.png` and
  `images/bgb-gbc.png` are captioned as the correct result, which
  BGB, SameBoy and Gambatte give. Measured: both are 320×288, exact
  2×, two colours, and equal gb-cycle's `-dmg` and `-cgb` fixtures at
  half size. They are an emulator's output that the author vouches
  for, not a capture; the list should say so.

Decided on 2026-12-14 for the rows that run on models gb-c has
(`tests/roms/nitro2k01.cmake`): `windesync-validate` and
`double-halt-cancel` are judged on the author's pictures, the bench
reading a picture at a whole multiple of the screen's size;
`whichboot` runs v1.1 only, judged on gb-cycle's fixtures, an
emulator's output, by a scoped exception in
`AGENTS.md` (maintainer's decision). Measured before that: the v1.0
release is still published and matches the README's pictures on the
DMG-0, the DMG-B and the MGB; on the SGB and the SGB2 gb-c reads
`DIV:D8.13`, as SameBoy, against the picture's `D8.15`, inside the
README's range. Searched the same day: neither
GBEmulatorShootout nor c-sp's game-boy-test-roms holds these ROMs or
pictures. docboy (`63fba7b`, `tests/results/`) holds 160×144
pictures of `whichboot` v1.1 on the DMG and the CGB, of
`double-halt-cancel` on the DMG and of MagenTests' three, with no
stated origin: a second source to compare the CGB rows with.

Questions for the dossier. Only MagenTests and the CGB and AGB rows
of the others belong to phase 15: `windesync-validate`, the DMG row
of `double-halt-cancel` and five of `whichboot`'s rows run on models
gb-c already has, so whether a nitro2k01 report is added, and when,
is the maintainer's to decide. Each reference's kind (a hardware
capture, an emulator's screenshot the author vouches for, prose)
should be written in its test list, since they do not weigh the same
against SameBoy. And `whichboot` reads the boot ROM's leftovers, so
its rows need each model's real boot ROM, never the post-boot state.

## Evidence: the local programs (topic 18)

**Local ROMs to check for graphical errors against SameBoy.**
Maintainer's request (2026-12-14): on the CGB, compare four programs
with SameBoy and look for errors in the picture: Super Mario Bros.
Deluxe, Prehistorik Man, the Demotronic trick and GBVideoPlayer.
Read: SameBoy's README names the last three as what its LCD timing
was written for, "T-cycle accurate emulation of LCD timing effects,
supporting the Demotronic trick, Prehistorik Man, GBVideoPlayer and
other tech demos" (`README.md`, master, read 2026-12-14), so SameBoy
is a fair oracle for them; it makes no such claim for Super Mario
Bros. Deluxe, which is there as a common commercial game. They are
`AGENTS.md`'s first-class tests (anti-hack rule 6), and all are
local: never committed or downloaded, verified by SHA-256 and
`skipped` when missing (rule 10).

Measured on the maintainer's machine (2026-12-14; header bytes
`$0134`–`$0142`, `$0143`, `$0147`, the size and the SHA-256):

| Program | File, under the local ROM folder | Title, CGB flag, type | Size | SHA-256 |
|---|---|---|---|---|
| Super Mario Bros. Deluxe | `Super Mario Bros. Deluxe (Europe) (Rev 2).gbc` | `MARIO DELUXAHYE`, `$C0`, `$1B` (MBC5, RAM, battery) | 1 MiB | `c06af1a1c2a804e4169fd9bfd6eee7073545d88c97febc96c345dd10efd77547` |
| Prehistorik Man | `Prehistorik Man (USA, Europe).gb` | `PREHISTORIK MAN`, `$00`, `$01` (MBC1) | 128 KiB | `b81ff42ea4168aed1f8da3b36a61d1c6d6d6a646268aebee0a7c75dc1c26814e` |
| Demotronic | `test/mb-dtrnc.gbc` | `DEMOTRONIC 100%`, `$C0`, `$1A` (MBC5, RAM) | 512 KiB | `72c96a1a488e29c031cc4e3dd69537fdc29f4d547790da0965b5675b32d9ae30` |
| GBVideoPlayer | `test/video/video.gbc` | `GBVideo`, `$C0`, `$19` (MBC5) | 7,582,798 bytes | `24c5f7f835074ba86438c265a9cd88d3678d0e40b56888ee73f356da51e9bd27` |
| GBVideoPlayer2 | `test/mezase.gbc` and five more under `test/video/` (`butterfly`, `gatonovela`, `guren`, `jiyuu`, `zelda`) | `GBVP2`, `$C0`, `$19` (MBC5) | 4 to 8 MiB | `260cb096e102230b607688cf2d25cbe9bb9e06f4de5bce9bff4ec5d5aa34d47d` (`mezase`) |

The same folder holds seven more ROMs of the same author's players
(`test/zord.gbc` and `test/music/`, titled `GBvisualize` or with the
maker code `GBVP`), which were not asked for.

Questions for the dossier:

- **Prehistorik Man is a DMG ROM** (CGB flag `$00`). Phase 4 compared
  it with SameBoy on the DMG-B for 3,600 frames and found no
  difference (`phase-4.md`, "Held-out run"). On a CGB it runs in
  compatibility mode, where its palette writes in the middle of mode
  3 meet the CGB's palette path, not the DMG's (the ≤ C against D
  split above), so this is a new check and not a repeat; the dossier
  says on which CGB revisions it runs.
- **Which GBVideoPlayer.** The README links the first player; the
  folder has one video of it and six of GBVideoPlayer2. Inferred:
  one of each is enough, since the videos share the player's code.
  Their ROMs are not a power of two in size (`video.gbc`) or reach
  8 MiB, the MBC5's largest, which the loader must take.
- **What "no graphical error" means.** As in the earlier phases:
  `tools/sameboy-compare frames` finds no differing frame from
  power-on, over a frame count fixed after measuring, with an input
  script that reaches play for Super Mario Bros. Deluxe. Inferred:
  the three demos need no input. The maintainer also looks at them
  on the SDL3 player; that is a checklist line, not the criterion.
- **Gate or held-out.** The phase 4 dossier kept the demos for the
  closing run (D10), so that no one debugs against them. The same
  choice is open here, and the two can be split: the game in the
  gate, the demos held out.
- **The frames are compared before the colour curve,** on the
  15-bit colours, since the correction is the player's (topic 12).
- **The videos also play sound** through the APU. The request is
  about the picture; whether `sameboy-compare audio` runs on them
  too is the maintainer's to decide.

## Evidence: sources of the note

- SameBoy `ea667ad79aa28409f034b1fd6da7304e1844750d`: `Core/model.h`,
  `gb.c`, `memory.c`, `display.c`, `apu.c`, `sm83_cpu.c`, `timing.c`,
  `joypad.c`, `save_state.c`; `BootROMs/cgb_boot.asm`; `SDL/main.c`.
- Pan Docs `728441a`: "Power Up Sequence", "Memory Map", "Scrolling",
  "Audio Registers".
- c-sp game-boy-test-roms v7.0: the suites' how-to files and the ROM and
  picture names.
- Mooneye Test Suite README: "Test naming", "Hardware testing".
- docboy `63fba7b`: `tests/config/cgb.json`.
- MagenTests `3f9c090f16e5a721db776febb9ba7d773e1c819c` (tag `0.5.0`):
  `README.md` and `images/`. SHA-256: `hardware_screenshot.jpg`
  `77955375…de848b`, `oam_internal_priority_expected_sameboy.png`
  `b3becd39…b0ecaa`, `expected_green_screen.png` `db7696e1…b5ab76`.
- nitro2k01 `whichboot.gb` `137c95da733c68f3aa4f835446f5ef658fe6117c`:
  `README.md` and `screenshots/`; `little-things-gb`
  `ce015ca2949b4db2babd03fe387b8b1999a8f60a`: `README.md`,
  `windesync-validate/` and `double-halt-cancel/` with their `images/`.
- gb-cycle, on the maintainer's machine: `crates/gb-test-runner/data/magen`
  and `data/nitro2k01` (suite lists, sources and fixtures), read for
  their test-source data only.
- SameBoy's `README.md` (`LIJI32/SameBoy`, master, read 2026-12-14):
  "Features", the line on LCD timing effects.
- The maintainer's local ROM folder (topic 18): headers, sizes and
  SHA-256 measured there; nothing copied.

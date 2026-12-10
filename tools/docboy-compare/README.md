# docboy-compare

Runs [docboy](https://github.com/Docheinstein/docboy) and gb-c in one
process and compares them, instruction by instruction or frame by frame.
It is a **consultation tool, run by hand when a case needs a second
opinion**: a test that SameBoy fails too, a mechanism where docboy models
something SameBoy does not (the OAM corruption bug's addresses in phase 5,
`docs/research/phase-5.md`), or the cross-check that a last-resort hack
needs before it is proposed (`AGENTS.md`, anti-hack rule 8).

## What it is not

- **Not a reference.** SameBoy is gb-c's reference, and its default when
  two oracles disagree (`AGENTS.md`, "Oracles and their role"). A
  divergence from docboy is a question to research, not a fault to fix.
- **Not the same DMG.** docboy reproduces the Mealybug "blob" references,
  most likely a DMG-C, where SameBoy and gb-c emulate a DMG-B
  (`docs/research/dmg-revisions.md`, differences 1 to 3). A difference in
  `LCDC` or `SCY` timing during mode 3 is expected.
- **Not part of the gate, CTest or CI.** The CMake option is off by
  default, no test runs the tool, and no CI job builds it.

## Building

docboy is C++17, so a C++ compiler is needed, only for this tool:

```sh
cmake --preset dev -DGB_DOCBOY_COMPARE=ON
cmake --build build/dev --target docboy-compare
```

The configure step fetches docboy at the commit pinned in
[`docboy.cmake`](docboy.cmake) (`git fetch` of the full hash, into the
asset cache; nothing is committed) and builds only docboy's core
(`src/docboy`) and utilities (`src/utils`), not its submodules or
frontends; only `src/` is checked out, with a partial fetch, since
docboy's `tests/` would add about 270 MB to the cache. docboy is built with
the boot ROM, without CGB, without the wall clock or random input polling,
and with `ENABLE_TESTS`, which lets the tool read the CPU's registers and
the MMU's debug read (for the bytes at `PC`), and changes no emulated
behaviour (see the comments in
[`CMakeLists.txt`](CMakeLists.txt) and
[`docboy_side.cpp`](docboy_side.cpp)). docboy is MIT-licensed; none of
its code is copied into this repository.

Tested with GCC 13 and Clang on Linux (also under ASan and UBSan) and with
Apple Clang on macOS.

## Using it

Both cores run the official DMG boot ROM (`dmg-boot-rom` in the build's
asset cache, `build/<preset>/assets/files/dmg-boot-rom/dmg_boot.bin`):

```sh
T=build/dev/tools/docboy-compare/docboy-compare
BOOT=build/dev/assets/files/dmg-boot-rom/dmg_boot.bin

# Registers and CY, from the $0100 handoff (or from power-on with --from 0000)
$T compare --boot-rom $BOOT --rom test.gb [--max-instructions N] [--from 0000]
           [--ignore pcmem]

# docboy's trace alone, one entry per line, to diff by hand
$T trace --boot-rom $BOOT --rom test.gb --max-instructions 1000

# The picture at every frame boundary, from power-on
$T frames --boot-rom $BOOT --rom test.gb --frames 400
          [--input CLOCK:BUTTON:press|release]... [--input-file FILE]
```

The output is `sameboy-compare`'s: the first divergence with the 20
entries before it (registers, the four bytes at `PC`, `CY`), or the first
differing frame's first eight differing lines (docboy's row of shades,
then gb-c's with the equal pixels blanked). Exit codes: 0 no divergence,
1 divergence, 2 error, 77 a ROM file is missing. A synthetic ROM is
written with `sameboy-compare make-rom`.

Things to keep in mind when reading a result:

- **Entries** are taken where `sameboy-compare` takes them: once the
  opcode fetch M-cycle has ended, `CY` being the T-cycles completed then.
- **Frames** are numbered by gb-c's frame boundaries (`gb.h`, the vblank
  callback, itself SameBoy's): VBlank, one frame's clocks with the LCD
  off, and the LCD turned on long after the last boundary. The boot ROM's
  logo takes about 330 frames, so a test's own picture comes after that.
  After the LCD is turned on, gb-c hides one frame and docboy's LCD
  resynchronises in its own way (`Lcd::wait_new_frame`), so in a test that
  switches the LCD off and on the first difference can come from there.
  The LCD-on boundary is checked at the end of the M-cycle, gb-c's at the
  `LCDC` write, up to 4 clocks apart.
- **Inputs** (`frames` only) are `sameboy-compare frames`' clock inputs
  (`tools/common/script.h`), counted from the `$0100` handoff, so a script
  written for `sameboy-compare` plays the same game here. gb-c takes an
  input at the instruction boundary at or after its time; docboy fetches
  an opcode in the last M-cycle of the instruction before, so it takes the
  input when that fetch is issued, one M-cycle later. Only a `JOYP` read
  in that M-cycle sees it: Telling LYs, which shows where in the frame a
  press landed, differs by a pixel at each press. A game reading `JOYP`
  once a frame does not. While docboy is halted or stopped no fetch is
  issued, so inputs land at every M-cycle then, and a button ends `STOP`
  on both sides.
- **The blank LCD.** gb-c hands over a frame the LCD does not show as
  `GB_PIXEL_LCD_OFF` (`gb.h`); docboy's blank LCD is white, so the tool
  compares gb-c's blank pixel as white.
- **Power-on RAM differs.** gb-c fills WRAM, HRAM and OAM with SameBoy's
  seeded pattern (`docs/research/phase-4.md`, D6); docboy with its own. A
  byte the program never wrote can differ in `PCMEM` or on screen without
  either core being wrong. `compare --ignore pcmem` blanks `PCMEM` on both
  sides (shown as `00`) so the run goes on past such a byte.
- **Budget:** a side that produces no entry or frame within 10 s of
  emulated time stops the comparison. A program that ends in a loop keeps
  producing entries, so give `compare` and `trace` a `--max-instructions`.

## Known divergences

Measured when the tool was added (2026-12-04). They are model differences
already known, not faults of the tool, so they need no new investigation:

- **None:** the boot ROM from power-on; the Mooneye `HALT`, `DI`, `EI`,
  `rapid_di_ei`, `if_ie_registers`, `intr_timing` and `ie_push` tests;
  `dmg-acid2` for 400 frames; the synthetic `dispatch-timer`. Blargg
  `cpu_instrs` runs 1.69 million instructions from `$0100` before `PCMEM`
  shows a WRAM byte past the code the test copies there (power-on RAM);
  with `--ignore pcmem` it runs 30 million instructions, the whole test,
  with none. The synthetics `dma-fetch` and `dma-read` stop on such bytes
  too.
- **Interrupt dispatch** (`sameboy-compare` synthetics `dispatch-vector`,
  `dispatch-pcl-if`, `dispatch-same-source`): docboy jumps to another
  vector, or reads another `IF`, when the request changes during the
  dispatch. gb-c follows SameBoy, which takes the request inside the PCL
  push (PR #56; `docs/research/phase-4.md`).
- **OAM DMA during `HALT`** (synthetics `dma-halt`, `dma-halt-ime`): docboy
  does not freeze the DMA while halted; gb-c does, as SameBoy
  (`docs/research/phase-4.md`, Q8).
- **OAM corruption bug** (Blargg `oam_bug/2-causes`): not modelled in gb-c
  yet (phase 5).
- **Mealybug `m3_scy_change`**, from frame 338: `SCY` reaches docboy's
  fetcher 1 clock earlier (`docs/research/dmg-revisions.md`, difference 2).

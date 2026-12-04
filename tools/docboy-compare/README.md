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
frontends. docboy is built with the boot ROM, without CGB, without the
wall clock or random input polling, and with `ENABLE_TESTS`, which lets the
tool read the CPU's registers and nothing more (see the comments in
[`CMakeLists.txt`](CMakeLists.txt) and
[`docboy_side.cpp`](docboy_side.cpp)). docboy is MIT-licensed; none of
its code is copied into this repository.

Tested with GCC and Clang on Linux and Apple Clang on macOS.

## Using it

Both cores run the official DMG boot ROM (`dmg-boot-rom` in the build's
asset cache, `build/<preset>/assets/files/dmg-boot-rom/dmg_boot.bin`):

```sh
T=build/dev/tools/docboy-compare/docboy-compare
BOOT=build/dev/assets/files/dmg-boot-rom/dmg_boot.bin

# Registers and CY, from the $0100 handoff (or from power-on with --from 0000)
$T compare --boot-rom $BOOT --rom test.gb [--max-instructions N] [--from 0000]

# docboy's trace alone, one entry per line, to diff by hand
$T trace --boot-rom $BOOT --rom test.gb --max-instructions 1000

# The picture at every frame boundary, from power-on
$T frames --boot-rom $BOOT --rom test.gb --frames 400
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
- **Power-on RAM differs.** gb-c fills WRAM, HRAM and OAM with SameBoy's
  seeded pattern (`docs/research/phase-4.md`, D6); docboy with its own. A
  byte the program never wrote can differ in `PCMEM` or on screen without
  either core being wrong.
- **Budget:** a side that produces no entry or frame within 10 s of
  emulated time stops the comparison.

Measured when the tool was added (2026-12-04): Blargg `cpu_instrs` runs
1.69 million instructions from `$0100` with no divergence, until `PCMEM`
shows a WRAM byte past the code the test copies there (power-on RAM);
the boot ROM from power-on and the Mooneye `HALT` and `DI` timing tests
show none; `dmg-acid2` the same for 400 frames; Blargg
`oam_bug/2-causes` diverges where gb-c does not model the OAM bug yet
(phase 5); Mealybug `m3_scy_change` differs from frame 338, difference 2
of `dmg-revisions.md`.

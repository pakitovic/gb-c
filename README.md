# gb-c

A Game Boy emulation core written in portable C17 (C11-compatible).

The goal is a core for the whole Game Boy family, from the DMG to the Game
Boy Color and the Super Game Boy, that runs unchanged on PC, libretro, a bsnes
plugin and homebrew consoles. The project
moves slowly on purpose: every phase must pass an objective gate before the
next one starts, every behaviour change starts with a failing test, and every
timing decision cites a hardware source. SameBoy is the reference oracle.

## Status

gb-c plays the Game Boy library on every monochrome model, the Super Game
Boy included, and the Game Boy Color's on every CGB revision SameBoy models,
on the Game Boy Advance in GB/CGB mode too, and links two consoles by cable.
It also puts up to four consoles on a Four Player Adapter and prints on a
Game Boy Printer, the phase in progress. `gb-c`, an SDL3 player, runs it all on PC
with sound, rewind, fast forward and save states.

What the core covers today:

- **Models:** the DMG-B, the revision SameBoy models, and the DMG-0, DMG-C,
  Game Boy Pocket (MGB), Super Game Boy on NTSC and PAL clocks and Super Game
  Boy 2, each with its own boot ROM, power-on state and the differences a
  hardware reference shows. The DMG-A is a name for the DMG-B and the Game
  Boy Light one for the MGB. The model is chosen by the frontend, never
  guessed from the ROM.
- **Game Boy Color:** the CGB-0, A, B, C, D and E, in CGB mode and in
  compatibility mode with the boot ROM's palettes: double speed, the VRAM and
  WRAM banks, palettes and tile attributes, the VRAM DMA, the fast serial
  clock and the differences of its APU.
- **Game Boy Advance:** the AGB-A in GB/CGB mode, with its boot ROM or the
  AGB-0's: the CGB-E but for its digital sound mix, its wave RAM, its colours,
  its missing infrared port and a few timings, from SameBoy or from a GBA's
  dumps.
- **CPU:** the SM83, every M-cycle observable on the bus, interrupts, `HALT`
  with its bug, and `STOP` with the joypad wake-up.
- **Timer and interrupts:** modelled on the edges of the 16-bit internal
  counter, including the `TIMA` reload delay.
- **PPU:** a state machine with fetcher and pixel FIFOs, variable-length
  mode 3, `STAT`/`LY`/`LYC` timing, LCD on/off, OAM DMA and the OAM
  corruption bug of each model that has it.
- **APU:** the four channels, frame sequencer, `NR52` power and the DMG
  glitches SameBoy models; a separate output module filters and resamples.
- **Joypad and link port:** the `JOYP` matrix with its interrupt edge, and
  the serial port bit by bit with its internal and external clocks.
- **Cartridges:** no mapper, ROM+RAM, MBC1 and MBC1M multicarts, MBC2, MBC3
  with its real-time clock and MBC30, MBC5 with rumble, MMM01, M161, HuC1 and
  HuC3 with its clock. Battery RAM and clocks are saved in the standard
  `.sav` layout that SameBoy, BGB and VBA-M use.
- **Save states:** the whole emulated state, written field by field with an
  explicit byte order, so a state holds the same bytes on every target.

Beside the core, four portable libraries with no allocation of their own:

- **Super Game Boy** (`src/sgb/`): the Super NES side in HLE, as SameBoy's:
  command packets, multiplayer, palettes, attributes, transfers, the border,
  the 256×224 picture and the start animation. The core meets it only
  through its ICD interface, the one a bsnes plugin will use.
- **Link** (`src/link/`): the cable and the session of two linked consoles,
  which meet at every instruction, never at every cycle.
- **Four Player Adapter** (`src/dmg07/`): the DMG-07 with one to four
  consoles, timed on captures of a real one.
- **Game Boy Printer** (`src/printer/`): its protocol, its times and its
  paper, checked against recordings of real ones.

The core is checked against SameBoy, instruction by instruction, frame by
frame and audio change by audio change, linked pairs included, and against
hardware test suites: Blargg, Mooneye, gbmicrotest, docboy, Gambatte,
SameSuite, Mealybug Tearoom, AGE, dmg-acid2 and others. The few behaviours
that pass by a last-resort hack rather than an understood mechanism are
listed in [docs/HACKS.md](docs/HACKS.md); every hack sits behind one switch,
`GB_HACKS`, and CI also runs the tests without them.

How much of each published suite gb-c passes is shown row by row in the ROM
reports, published from `main` at https://pakitovic.github.io/gb-c/.

Not emulated yet: the Camera, infrared, and the CGB-only and unlicensed
cartridge boards.

| Phase | Scope | State |
|---|---|---|
| 0 | Build, CI and public API, no emulation | Closed |
| 1 | Test bench: ROM test runner, SingleStepTests runner, SameBoy comparison | Closed |
| 2 | SM83 CPU in isolation | Closed |
| 3 | Bus, memory map, timer and interrupts | Closed |
| 4 | DMG PPU with Pixel FIFO, OAM DMA, official boot ROM | Closed |
| 5 | DMG OAM corruption bug | Closed |
| 6 | Joypad and STOP | Closed |
| 7 | Mappers and `.sav` | Closed |
| 8 | DMG APU | Closed |
| 9 | SDL3 frontend | Closed |
| 10 | Uncommon DMG mappers (MBC1M, MBC30, MMM01, M161, HuC1, HuC3) | Closed |
| 11 | Save states | Closed |
| 12 | Models and revisions (MGB, DMG-0, DMG-C) | Closed |
| 13 | Super Game Boy and SGB2 | Closed |
| 14 | Game Link | Closed |
| 15 | Game Boy Color | Closed |
| 16 | Game Boy Advance in GB/CGB mode | Closed |
| 17 | Four Player Adapter | Closed |
| 18 | Game Boy Printer | In progress |
| 19 | Game Boy Camera | Not started |
| 20 | Infrared | Not started |
| 21 | More cartridge boards (MBC6, MBC7, TAMA5, TPP1, unlicensed) | Not started |
| 22 | libretro and bsnes integrations | Not started |
| 23 | Tools: debugger and an MCP server for agents | Not started |
| 24 | Homebrew ports (3DS, Switch, Wii U) | Not started |

See [docs/ROADMAP.md](docs/ROADMAP.md) for the full plan and each phase's gate.

## Design principles

- **Portable C.** Strict C17 with no GNU extensions, also built as C11. No
  undefined behaviour, no assumptions about endianness or the size of `int`
  and `long`, no global state, no `malloc` inside the core, and no platform
  code inside the core.
- **Tested on the machine models that matter.** CI builds on little- and
  big-endian targets, LP64, ILP32 and LLP64 data models, signed and unsigned
  plain `char`, with GCC, Clang and MSVC, and runs sanitizers where the
  toolchain provides them.
- **Mechanisms, not hacks.** Every behaviour must be explained by a hardware
  mechanism. No tables of observed results and no ROM or test detection.
- **Block-based timing.** The CPU works at M-cycle granularity and the other
  components catch up in blocks; no per-T-cycle lockstep.

The full rules are in [AGENTS.md](AGENTS.md).

## Building and testing

Requirements: CMake 3.21 or newer and a C17 compiler (GCC, Clang or MSVC).

```sh
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Other presets:

| Preset | Purpose |
|---|---|
| `dev` | Debug, C17 |
| `dev-c11` | Debug, C11 fallback |
| `asan-ubsan` | Debug with AddressSanitizer and UndefinedBehaviorSanitizer |
| `ubsan`, `asan` | One sanitizer only |
| `release` | Release, C17 |
| `release-no-hacks` | Release without `GB_HACKS`, to see what passes by mechanism alone |
| `s390x`, `ppc32`, `arm32` (and `-c11`, sanitizer variants) | Cross builds run under QEMU |

Tests are labelled by phase and kind, so `ctest --preset dev -L phase2` or
`ctest --preset dev -L sst` run a subset. Tests whose assets are missing
report `skipped`, not `fail`.

### The player

`gb-c`, the SDL3 player, is built only on request.
The build fetches SDL 3.4.22 by its commit and builds it once into the asset
cache; `GB_SDL3_SYSTEM=ON` uses an installed SDL3 instead (Homebrew's, for
instance). On Linux, building SDL needs the X11, Wayland and audio
development packages its
[README-linux](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies)
lists.

```sh
cmake --preset dev -DGB_SDL3=ON            # or add -DGB_SDL3_SYSTEM=ON
cmake --build --preset dev --target gb_sdl3
build/dev/src/frontends/sdl3/gb-c game.gb
build/dev/src/frontends/sdl3/gb-c game.gb --link other.gb   # two consoles
build/dev/src/frontends/sdl3/gb-c game.gb --players 4       # four of them
build/dev/src/frontends/sdl3/gb-c game.gb --printer         # a printer
```

`cmake --build build/dev --target play` builds it and opens it with no ROM,
to pick one from its menu. On macOS and Linux the root `Makefile` shortens
the whole sequence, configure included: `make dev` or `make release` opens
the player of that preset, `make dev ROM=game.gb` opens it with a ROM, and
`make test` builds the `dev` preset and runs the tests. `make rom-report`
writes the ROM reports, how much of GBEmulatorShootout's tests and of
Blargg's, Mooneye's, Mealybug Tearoom's and other suites gb-c passes, row
by row,
to `reports/<report>/test-report.md` and `index.html` (`make rom-report
REPORT=blargg` for one; the lists are in `tests/roms/reports/`). The
reports of `main` are published at https://pakitovic.github.io/gb-c/.

It pauses, resets, rewinds and fast-forwards from remappable hotkeys,
keeps ten save-state slots per ROM, reads keyboard and gamepad (players
2 to 4 of a Super Game Boy on the second to fourth gamepads), drives
rumble, offers SameBoy's four DMG palettes with frame blending and its
colour corrections for the pictures of a Game Boy Color, a Game Boy
Advance, a Super Game Boy and a borrowed border, and can hide each picture layer and mute each
audio channel for debugging. The model is picked from its menu, each
paired with its boot ROM by SHA-256, or left on "Automatic", which
starts a game with the CGB flag on a CGB-E, one with a Super Game Boy's
functions on an SGB2 and any other on a DMG-B; on a Super Game Boy it shows the border, and it can
borrow an SGB game's border for the other models, as SameBoy does. With
`--link`, a second console runs in a window of its own, joined by a
cable. With `--players`, or the menu's "4 players" page, two to four
consoles run the ROM on one Four Player Adapter, in one window; a click or
a hotkey picks the one the keyboard plays and the speakers sound. A game for
two players only needs the cable: on the adapter it may hang, as it does not
expect the adapter's bytes. With `--printer`, or the menu's "Printer" page,
a Game Boy Printer is on the port: its paper comes out in a window of its
own, at the real speed or a faster one, and each picture is written beside
the `.sav` as one PNG when it ends, however many pages the game sent it in.
The `.sav` is written on its own as the game
changes it. Its options live in `settings.txt` in SDL's per-user folder,
written with their defaults on the first run, and are also reachable from an
in-window menu; `docs/research/phase-9.md` describes them.

`gb-headless` runs the same loop with no window and no audio device, driven
by an input script, and prints frame and audio hashes; the CI uses it to
test the player's loop, its rewind, save states and linked pairs on every
target. With `--adapter` it runs up to four consoles on one Four Player
Adapter, and with `--printer` it writes what a game prints on a Game Boy
Printer to a picture file.

### Test assets

Nothing below is committed to the repository. The build downloads each asset
from a pinned source and checks its SHA-256 (`GB_DOWNLOAD_ASSETS=OFF`
disables downloads; `GB_ASSET_CACHE_DIR` shares the cache between build
trees):

- [SingleStepTests SM83](https://github.com/SingleStepTests/sm83), per-cycle
  CPU tests.
- [c-sp/game-boy-test-roms](https://github.com/c-sp/game-boy-test-roms) v7.0
  (Blargg, Mooneye, gbmicrotest and more).
- docboy's and GBEmulatorShootout's test ROMs, file by file from pinned
  commits.
- [Den of Snakes](https://github.com/bbbbbr/gbdk-gb-4-player), a four-player
  game, as source with four captures of a real adapter, and
  [GBDK-2020](https://github.com/gbdk-2020/gbdk-2020) 4.5.0 to build it
  (Linux on x86-64 and macOS on arm64 only).
- [gbprinter](https://github.com/mmuszkow/gbprinter), a ROM that prints, and
  [recordings of real printers](https://github.com/Raphael-Boichot/Game-Boy-Printer-disassembly).
- The official boot ROMs of every model (DMG, DMG-0, MGB, SGB, SGB2, the
  CGB's and the AGB's), from the gbdev mirror, never stored in the repository.
- [SameBoy](https://github.com/LIJI32/SameBoy) at a pinned commit, for
  `tools/sameboy-compare` (native GCC and Clang builds only).

Commercial ROMs and demos are never downloaded. Point `GB_LOCAL_ROMS` at a
local directory to enable the tests that use them.

## Repository layout

```text
include/gb/      Public API: gb.h (core), gb_audio.h, gb_persist.h,
                 gb_sgb.h, gb_link.h, gb_dmg07.h, gb_printer.h
src/core/        Portable core: cpu, bus, ppu, apu, timer, dma, joypad,
                 serial, oam_bug, state
src/core/cart/   Cartridge loader, board detection and one file per mapper
src/audio/       Audio output module: high-pass filter and resampling
src/persist/     Save-file codecs and atomic file writes
src/sgb/         Super Game Boy library: the Super NES side in HLE
src/link/        Link library: the cable and a session of two consoles
src/dmg07/       Four Player Adapter library: the adapter and its session
src/printer/     Game Boy Printer library
src/frontends/   SDL3 player, its headless loop and the linked pair
tools/           gb-romtest, sameboy-compare, docboy-compare, rom-report
                 and link-bench
tests/           Unit tests, SingleStepTests runner and ROM test lists
docs/            Roadmap, research dossiers and the hacks register
```

## References

- [Pan Docs](https://gbdev.io/pandocs/)
- [GBEDG](https://hacktix.github.io/GBEDG/)
- Game Boy: Complete Technical Reference (Gekkio)
- [SameBoy](https://github.com/LIJI32/SameBoy)
- [docboy](https://github.com/Docheinstein/docboy)
- [GBE+](https://github.com/shonumi/gbe-plus), for link-port peripherals,
  infrared and some cartridge boards

## License

gb-c is released under the [MIT License](LICENSE). Downloaded test
assets, boot ROMs and SameBoy keep their own licenses.

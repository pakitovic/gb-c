# gb-c

A Game Boy emulation core written in portable C17 (C11-compatible).

The goal is a DMG core first, with CGB, SGB and other models later, that runs
unchanged on PC, libretro, a bsnes plugin and homebrew consoles. The project
moves slowly on purpose: every phase must pass an objective gate before the
next one starts, every behaviour change starts with a failing test, and every
timing decision cites a hardware source. SameBoy is the reference oracle.

## Status

gb-c plays the original Game Boy (DMG) library. It emulates a DMG-B, the
revision SameBoy models, and runs the official boot ROM. `gb-c`, an SDL3
player, runs it on PC with sound, rewind and fast forward.

What the core covers today:

- **CPU:** the SM83, every M-cycle observable on the bus, interrupts, `HALT`
  with its bug, and `STOP` with the joypad wake-up.
- **Timer and interrupts:** modelled on the edges of the 16-bit internal
  counter, including the `TIMA` reload delay.
- **PPU:** a state machine with fetcher and pixel FIFOs, variable-length
  mode 3, `STAT`/`LY`/`LYC` timing, LCD on/off, OAM DMA and the DMG OAM
  corruption bug.
- **APU:** the four channels, frame sequencer, `NR52` power and the DMG
  glitches SameBoy models; a separate output module filters and resamples.
- **Joypad and serial:** the `JOYP` matrix with its interrupt edge, and
  serial output.
- **Cartridges:** no mapper, ROM+RAM, MBC1 and MBC1M multicarts, MBC2, MBC3
  with its real-time clock and MBC30, MBC5 with rumble, MMM01, M161, HuC1 and
  HuC3 with its clock. Battery RAM and clocks are saved in the standard
  `.sav` layout that SameBoy, BGB and VBA-M use.

The core is checked against SameBoy, instruction by instruction, frame by
frame and audio change by audio change, and against hardware test suites:
Blargg, Mooneye, gbmicrotest, docboy, Gambatte, SameSuite, Mealybug Tearoom,
dmg-acid2 and others. The few behaviours that pass by a last-resort hack
rather than an understood mechanism are listed in
[docs/HACKS.md](docs/HACKS.md).

Not emulated yet: save states, the Game Boy Pocket and other DMG revisions,
the Super Game Boy, the link port, the Game Boy Color and the Game Boy
Advance in GB mode.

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
| 13 | Super Game Boy and SGB2 | In progress |
| 14 | Game Link | Not started |
| 15–16 | CGB, AGB | Not started |
| 17–19 | Four Player Adapter, Printer, Camera | Not started |
| 20–21 | Infrared, CGB mappers | Not started |
| 22–23 | libretro and bsnes integrations, homebrew ports | Not started |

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
reads keyboard and gamepad, drives rumble, offers SameBoy's four DMG
palettes with frame blending, and can hide each picture layer and mute each
audio channel for debugging. The `.sav` is written on its own as the game
changes it. Its options live in `settings.txt` in SDL's per-user folder,
written with their defaults on the first run, and are also reachable from
an in-window menu; `docs/research/phase-9.md` describes them.

`gb-headless` runs the same loop with no window and no audio device, driven
by an input script, and prints frame and audio hashes; the CI uses it to
test the player's loop and its rewind on every target.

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
- The official DMG boot ROM, from the gbdev mirror.
- [SameBoy](https://github.com/LIJI32/SameBoy) at a pinned commit, for
  `tools/sameboy-compare` (native GCC and Clang builds only).

Commercial ROMs and demos are never downloaded. Point `GB_LOCAL_ROMS` at a
local directory to enable the tests that use them.

## Repository layout

```text
include/gb/      Public API: gb.h (core), gb_audio.h, gb_persist.h
src/core/        Portable core: cpu, bus, ppu, apu, timer, dma, joypad, serial
src/core/cart/   Cartridge loader, board detection and one file per mapper
src/audio/       Audio output module: high-pass filter and resampling
src/persist/     Save-file codecs and atomic file writes
src/frontends/   SDL3 player and its headless loop
tools/           gb-romtest, sameboy-compare and docboy-compare
tests/           Unit tests, SingleStepTests runner and ROM test lists
docs/            Roadmap, research dossiers and the hacks register
```

## References

- [Pan Docs](https://gbdev.io/pandocs/)
- [GBEDG](https://hacktix.github.io/GBEDG/)
- Game Boy: Complete Technical Reference (Gekkio)
- [SameBoy](https://github.com/LIJI32/SameBoy)
- [docboy](https://github.com/Docheinstein/docboy)

## License

gb-c is released under the [MIT License](LICENSE). Downloaded test
assets, boot ROMs and SameBoy keep their own licenses.

# gb-c

A Game Boy emulation core written in portable C17 (C11-compatible).

The goal is a DMG core first, with CGB, SGB and other models later, that runs
unchanged on PC, libretro, a bsnes plugin and homebrew consoles. The project
moves slowly on purpose: every phase must pass an objective gate before the
next one starts, every behaviour change starts with a failing test, and every
timing decision cites a hardware source. SameBoy is the reference oracle.

## Status

**Nothing is playable yet.** gb-c does not run games.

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
| 10 | Uncommon DMG mappers | In progress |
| 11+ | Save states, models, link port and more | Not started |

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

`gb-c`, the SDL3 player (phase 9), is built only on request.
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

Its options live in `settings.txt` in SDL's per-user folder, written with
their defaults on the first run; `docs/research/phase-9.md` describes them.

### Test assets

Nothing below is committed to the repository. The build downloads each asset
from a pinned source and checks its SHA-256 (`GB_DOWNLOAD_ASSETS=OFF`
disables downloads; `GB_ASSET_CACHE_DIR` shares the cache between build
trees):

- [SingleStepTests SM83](https://github.com/SingleStepTests/sm83), per-cycle
  CPU tests.
- [c-sp/game-boy-test-roms](https://github.com/c-sp/game-boy-test-roms) v7.0
  (Blargg, Mooneye, gbmicrotest and more).
- The official DMG boot ROM, from the gbdev mirror.
- [SameBoy](https://github.com/LIJI32/SameBoy) at a pinned commit, for
  `tools/sameboy-compare` (native GCC and Clang builds only).

Commercial ROMs and demos are never downloaded. Point `GB_LOCAL_ROMS` at a
local directory to enable the tests that use them.

## Repository layout

```text
include/gb/   Public API (a single header)
src/core/     Portable core
tools/        gb-romtest and sameboy-compare
tests/        Unit tests, SingleStepTests runner and ROM test lists
docs/         Roadmap and per-phase research dossiers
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

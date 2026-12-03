# gb-c roadmap

Each phase has a scope, deliverables and a **gate**: objective criteria that must be met before the next phase starts. A phase is not closed because it "seems to work", but because it passes its gate.

States: `[ ]` pending · `[~]` in progress · `[x]` closed

> **Active phase: 4.** Work only happens in the active phase. The maintainer changes it when a gate is passed.

Every phase follows the cycle in `AGENTS.md`: research dossier → development → dossier review → held-out run.

---

## Phase 0 — Foundations without emulation `[x]`

**Scope:** repository, build, CI and API contract. Not a single line of emulation.

**Deliverables**
- Build in strict C17 without GNU extensions (`-std=c17 -Wall -Wextra -pedantic -Werror`, or `/std:c17 /W4 /WX` on MSVC; the code must also compile with C11), with development profiles using UBSan and ASan.
- CI covering every machine model the core must survive, not a list of platforms:
  - **Byte order:** little- and big-endian.
  - **C data model:** LP64 (64-bit Linux and macOS), ILP32 (3DS, Wii U) and LLP64 (64-bit Windows, where `long` is 32 bits).
  - **Plain `char`:** signed (x86, Apple ARM64, Windows) and unsigned (ARM, PowerPC and s390x Linux).
  - **Compilers:** GCC, Clang and MSVC (the only one outside the GNU family, so the one that rejects GNU extensions).

  Targets:

  | Target | Byte order | Data model | `char` | Sanitizers |
  |---|---|---|---|---|
  | Linux x86-64, GCC and Clang | LE | LP64 | signed | ASan + UBSan |
  | macOS ARM64, Apple Clang | LE | LP64 | signed | ASan + UBSan |
  | s390x, GCC under QEMU | BE | LP64 | unsigned | UBSan |
  | 32-bit PowerPC, GCC under QEMU | BE | ILP32 | unsigned | UBSan |
  | 32-bit ARM (armhf), GCC under QEMU | LE | ILP32 | unsigned | ASan (no leak checks) + UBSan |
  | Windows x64, MSVC | LE | LLP64 | signed | ASan (MSVC has no UBSan) |
  | Windows x64, MinGW-w64 GCC | LE | LLP64 | signed | none (no runtimes) |

  CI builds with both C17 and C11 on every target (`-std=c17`/`-std=c11`, or `/std:c17`/`/std:c11` on MSVC).
- Canary tests proving each CI job runs the machine model it claims: byte order, data model and plain-`char` signedness are observed at run time, so a cross job that silently built for the host turns red.
- Public header `include/gb/gb.h` defining the contract:
  - `gb_core_t` opaque or of known size; the frontend allocates the memory.
  - Lifecycle: required size, init, reset, ROM and boot ROM loading.
  - Execution: `gb_run_frame` / `gb_step`.
  - Outputs: framebuffer, audio and serial output through callbacks or buffers.
  - ICD interface reserved for the bsnes plugin, even if empty: pixel, hreset, vreset and P1-write callbacks, plus ICD joypad input. SGB command packets travel over P1 writes (Pan Docs, "SGB Command Packet"), so without the P1-write callback the plugin receives no SGB command; SameBoy's bsnes integration uses exactly this set.
  - No "self-sync" mode: the core never paces itself against wall-clock time (`AGENTS.md`, rule 7), so there is nothing to switch off. Hosts such as bsnes drive emulated time with `gb_step`, which reports the clocks it ran.
- `AGENTS.md`, `CLAUDE.md` and `docs/PROJECT_INSTRUCTIONS.md` with the project rules (done at bootstrap).

**Gate**
- [x] Builds warning-free on every CI target listed above, with both C17 and C11.
- [x] The byte-order and data-model canaries pass on every CI target.
- [x] The API has been reviewed and approved by the maintainer.
- [x] A sample empty test passes in CI with UBSan and ASan on every target whose toolchain provides them (see the table).

---

## Phase 1 — The test bench before the emulator `[x]`

**Scope:** tools to measure the emulator before it exists, in three layers: unit tests, system tests against SameBoy and ROM tests. Design decisions D1–D7 are in `docs/research/phase-1.md`.

**Deliverables**
- `gb-romtest`: minimal C binary that runs one ROM with a given model, budget, stop condition and detector, and prints the verdict (`pass`, `fail`, `timeout`, `hang`, `skipped`).
- Four detectors: `serial`, `mooneye-registers`, `framebuffer` (exact, compared once at the stop point) and `memory-byte` (result byte with optional signature, covering Blargg's `$A000` protocol).
- CTest orchestration: test lists as CMake files per suite (`gb_rom_test`, `gb_rom_source`), labels per phase; CMake downloads test ROMs, SingleStepTests and the official boot ROMs from pinned sources with SHA-256 (seeded from gb-cycle's source data; nothing committed); local-asset support for commercial ROMs and demos.
- SingleStepTests SM83 runner (C, embedded non-allocating JSON parser) and the contract between the CPU and a fake memory that logs every bus access.
- `tools/sameboy-compare`: links SameBoy (pinned commit, fetched by `git fetch`, built only on the native GCC and Clang CI jobs) and gb-c in one process, compares them instruction by instruction and stops at the first divergence showing the previous 20 instructions (gameboy-doctor format with `CY`); also dumps SameBoy's post-boot state at `0x0100`.
- Held-out list per phase (gbmicrotest timer families for phase 3).

**Gate**
- [x] `gb-romtest` correctly reports `fail`/`timeout` for an empty core on every detector, `skipped` when a local asset is missing, and every detector is unit-tested with synthetic inputs that must yield `pass` and inputs that must yield `fail` (serial text, Fibonacci registers, a framebuffer equal to and one pixel off its reference, a `memory-byte` result with and without its signature).
- [x] The build downloads every listed source (phase 1: the c-sp v7.0 test ROM archive and the DMG boot ROM), rejects a file or archive with a wrong SHA-256, and stops when a listed ROM is missing from a verified source.
- [x] The SingleStepTests runner reports `fail` for every case with an empty CPU, and `pass` and `fail` on hand-written synthetic cases.
- [x] `tools/sameboy-compare` reports the first divergence when compared against a deliberately altered state: its comparator, on synthetic traces, reports a field altered at entry N exactly at N with the previous 20 entries, and reports nothing for identical traces; and SameBoy compared with a SameBoy whose register is altered at instruction N stops exactly at N.
- [x] SameBoy post-boot state at `0x0100` captured and committed for DMG, for a zero and a non-zero header checksum (synthetic ROMs generated by the tool), and a test regenerates it identically from the pinned SameBoy commit.
- [x] Held-out list documented in `docs/research/phase-1.md`.

---

## Phase 2 — SM83 CPU in isolation `[x]`

**Scope:** the CPU only, on a fake flat memory that records every access.

**Deliverables**
- All 256 base instructions and the 256 `CB`-prefixed ones.
- Interrupts, `HALT` (including the HALT bug), delayed `EI`, `DI`, minimal `STOP`.
- Every memory access is an observable M-cycle.

**Gate**
- [x] 100% of the SM83 SingleStepTests, **including per-cycle bus activity**. Two documented departures: `10.json` (`STOP`) is not run, because SingleStepTests models `STOP` as 1 byte against Pan Docs and SameBoy, and `STOP` is covered by the unit tests instead (`docs/research/phase-2.md`, D7); `fb.json` (`EI`) runs with its `ei-with-ime-set` exception, a field that is not observable (`docs/research/phase-1.md`, D6).
- [x] Unit tests for interrupt dispatch, `EI`/`DI`/`RETI`, `HALT`, the HALT bug, minimal `STOP` and illegal opcodes pass, each citing its hardware source (SingleStepTests does not cover them; `docs/research/phase-2.md`, D2).
- [x] CPU within its line budget.
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: SingleStepTests `27.json` (DAA), `e8.json` (`ADD SP,e`) and `f8.json` (`LD HL,SP+e`) (`docs/research/phase-2.md`, D9).

---

## Phase 3 — Bus, memory map, timer and interrupts `[x]`

**Scope:** the CPU connected to a minimal DMG system, without a real PPU.

**Deliverables**
- DMG memory map, ROM without mapper and MBC1.
- Basic I/O registers, `IF`/`IE`.
- Timer modelled on the edges of the internal counter (16-bit `DIV`), including the `TIMA` reload delay.
- Serial output sufficient for Blargg's tests.

**Gate**
- [x] Blargg: `cpu_instrs`, `instr_timing`, `mem_timing`, `mem_timing-2`.
- [x] Mooneye: `acceptance/timer/*`, the CPU `acceptance/` tests that do not depend on the PPU, and `emulator-only/mbc1/*` except `multicart_rom_8Mb` (MBC1M, phase 6; `docs/research/phase-3.md`, D7).
- [x] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on Blargg `cpu_instrs` until its first read of `LY`, where gb-c reads `$FF` with no PPU, and the core's post-boot state matches the committed dump. The full comparison is a phase 4 criterion (`docs/research/phase-3.md`, D9).
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: gbmicrotest `timer_*`, `int_timer_*` and `div_inc_timing_*` (`ctest -L held-out`; list in `docs/research/phase-1.md`, D7): the 55 ROMs pass on their first run, under ASan and UBSan (`docs/research/phase-3.md`, "Held-out").

---

## Phase 4 — DMG PPU with Pixel FIFO `[~]`

**Scope:** DMG PPU modelled as a state machine with fetcher and FIFOs, advanced in blocks. gb-c runs the official boot ROM itself from this phase on.

**Development ladder** (gate tests, climbed rung by rung):

| Rung | Mechanism | Tests |
|---|---|---|
| 1 | Functional raster | `dmg-acid2`, Mooneye `manual-only/sprite_priority` |
| 2 | OAM access | Mooneye `acceptance/bits/mem_oam` |
| 3 | STAT / LY / LYC with fixed-length mode 3 | Mooneye `intr_1_2_timing-GS`, `intr_2_0_timing`, `intr_2_mode3_timing`, `intr_2_oam_ok_timing`, `vblank_stat_intr-GS`, `stat_irq_blocking`, `stat_lyc_onoff`, `di_timing-GS`, `halt_ime0_ei`, `halt_ime0_nointr_timing`, `halt_ime1_timing2-GS`, `interrupts/ie_push` |
| 4 | LCD off/on and restart | Mooneye `lcdon_timing-GS`, `lcdon_write_timing-GS` |
| 5 | Variable-length mode 3 (FIFO: SCX discard, sprite penalties) | Mooneye `hblank_ly_scx_timing-GS`, `intr_2_mode0_timing`, `intr_2_mode0_timing_sprites`; daid `ppu_scanline_bgp` |
| 6 | OAM DMA | Mooneye `oam_dma/basic`, `oam_dma/reg_read`, `oam_dma_start`, `oam_dma_timing`, `oam_dma_restart`, and the CPU accesses timed with it: `add_sp_e_timing`, `call_timing`, `call_timing2`, `call_cc_timing`, `call_cc_timing2`, `jp_timing`, `jp_cc_timing`, `ld_hl_sp_e_timing`, `push_timing`, `ret_timing`, `ret_cc_timing`, `reti_timing`, `rst_timing` |
| 7 | OAM DMA conflict during mode 3 | Ashiepaws `strikethrough` |
| 8 | Post-boot visible state (official boot ROM on gb-c, power-on RAM) | Ashiepaws `bully` |

The ladder follows the phase 4 dossier (`docs/research/phase-4.md`, D5–D7): daid `ppu_scanline_bgp` moved from rung 1 to rung 5, the Mooneye tests phase 3 left for this phase joined rungs 3 and 6, and `strikethrough` and `bully` follow the OAM DMA rung. Lists: `tests/roms/`, every gate test pending until its rung lands (`ctest -L rung<N>`).

**Held-out** (`docs/research/phase-4.md`, D10): Mealybug Tearoom (DMG), AGE `m3-*`, the candidates phase 1 left open (AGE for DMG, SameSuite `ei_delay_halt`, wilbertpol `timer_if`), local demos (Demotronic, Prehistorik Man…) compared frame by frame against SameBoy. When run, analyse in this order: FIFO core (`m3_scx_*`, `m3_scy_change`) → palettes (`m3_bgp_*`, `m3_obp0_change`) → LCDC toggles → window (`m2_win_en_toggle`, `m3_window_*`, `m3_wx_*`, `m3_lcdc_win_*`).

**Gate**
- [ ] Every ladder rung passes.
- [ ] `tools/sameboy-compare` finds no divergence on the official DMG boot ROM from `0x0000` (registers and `CY`).
- [ ] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the whole of Blargg `cpu_instrs`, moved from phase 3 (`docs/research/phase-3.md`, D9).
- [ ] Dossier review done.
- [ ] **Held-out** tests run at the end: failures are analysed by mechanism, not patched; debugged tests become normal gate tests.
- [ ] PPU within its line budget.

---

## Phase 4b — DMG OAM corruption bug `[ ]`

**Scope:** the DMG OAM corruption bug (16-bit `INC`/`DEC` and related CPU accesses to `$FE00–$FEFF` during mode 2). It is a CPU–PPU interaction, kept apart so phase 4 closes with a clean PPU.

**Gate**
- [ ] Blargg `oam_bug/1-lcd_sync` to `8-instr_effect`, **including `7-timing_effect`**. GBEmulatorShootout comments it out as "broken" with no explanation, but the gbdev wiki reports the whole `oam_bug` suite passing on a real DMG; it stays in unless evidence of a real problem is found and recorded.

---

## Later phases (detailed when reached)

- **Phase 5 — DMG APU.**
- **Phase 6 — Mappers** (MBC2, MBC3 with RTC, MBC5…).
- **Phase 7 — SDL3 frontend** for day-to-day use.
- **Phase 8 — CGB:** double speed, HDMA, palettes, VRAM and WRAM banks.
- **Phase 9 — Integrations:** libretro core and bsnes plugin in `NO_SFC` mode for SGB via LLE.
- **Phase 10 — Homebrew:** 3DS, Switch, Wii U; performance measurement and compile-time configurable precision.

Each will be detailed with scope, deliverables and gate **only once the previous one is closed**.

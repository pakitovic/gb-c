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
| 1 | Functional raster | `dmg-acid2`, daid `ppu_scanline_bgp`, Mooneye `manual-only/sprite_priority` |
| 2 | OAM access | Mooneye `acceptance/bits/mem_oam` |
| 3 | STAT / LY / LYC with fixed-length mode 3 | Mooneye `intr_1_2_timing-GS`, `intr_2_0_timing`, `intr_2_mode3_timing`, `intr_2_oam_ok_timing`, `vblank_stat_intr-GS`, `stat_irq_blocking`, `stat_lyc_onoff` |
| 4 | LCD off/on and restart | Mooneye `lcdon_timing-GS`, `lcdon_write_timing-GS` |
| 5 | Variable-length mode 3 (FIFO: SCX discard, sprite penalties) | Mooneye `hblank_ly_scx_timing-GS`, `intr_2_mode0_timing`, `intr_2_mode0_timing_sprites` |
| 6 | Post-boot visible state (official boot ROM on gb-c) | Ashiepaws `bully` |
| 7 | OAM DMA conflict during mode 3 | Ashiepaws `strikethrough` |

**Held-out:** Mealybug Tearoom (DMG), AGE `m3-*`, local demos (Demotronic, Prehistorik Man…) compared frame by frame against SameBoy. When run, analyse in this order: FIFO core (`m3_scx_*`, `m3_scy_change`) → palettes (`m3_bgp_*`, `m3_obp0_change`) → LCDC toggles → window (`m2_win_en_toggle`, `m3_window_*`, `m3_wx_*`, `m3_lcdc_win_*`).

**Gate**
- [ ] Every ladder rung passes.
- [ ] `tools/sameboy-compare` finds no divergence on the official DMG boot ROM from `0x0000` (registers and `CY`).
- [ ] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the whole of Blargg `cpu_instrs`, moved from phase 3 (`docs/research/phase-3.md`, D9).
- [ ] Dossier review done.
- [ ] **Held-out** tests run at the end: failures are analysed by mechanism, not patched; debugged tests become normal gate tests.
- [ ] PPU within its line budget.

---

## Phase 4b — DMG OAM corruption bug `[ ]`

**Scope:** the DMG OAM corruption bug, a CPU–PPU interaction kept apart so phase 4 closes with a clean PPU. Two triggers (Pan Docs, "OAM Corruption Bug"): a CPU read or write to `$FE00–$FEFF` while the PPU scans OAM in mode 2, and an IDU cycle (`INC rr`/`DEC rr`, `[HL+]`/`[HL-]`, `PUSH`/`POP`, `CALL`/`RET`/`RST`, interrupt dispatch, `PC` inside OAM) whose 16-bit value is in that range. The corruption depends on the OAM row the PPU is reading and on the kind of access (read, write, read with IDU), per Pan Docs not on the address or the value (docboy disagrees on the address; see the notes). DMG only: CGB and AGB are not affected, even in DMG mode.

**Depends on phase 4:** the mode 2 scan exposes the OAM row it is reading as PPU state, and the CPU already reports IDU cycles with their address (`gb_cpu_cycle_idu()`, `docs/research/phase-2.md`, D4).

**Deliverables**
- Research dossier `docs/research/phase-4b.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the notes below.
- The corruption applied by the bus from the cycle kind and the PPU's current row, never from a list of opcodes.
- Pan Docs' three formulas first (write, read, read with IDU). A row- or revision-specific case from SameBoy (`Core/memory.c`, `GB_trigger_oam_bug_read()`) enters only when a gate test fails for it, depends only on state the hardware has (the row, the access kind, the model, gb-c being a DMG-B), cites its SameBoy line and has a test that turns red if it is removed. Instance-specific, non-deterministic cases are not emulated.
- Test lists: Blargg `oam_bug` singles and c-sp's aggregate ROM (gate), docboy's `oam_bug` suite (held-out).

**Gate**
- [ ] Blargg `oam_bug/1-lcd_sync` to `8-instr_effect`, **including `7-timing_effect`**, judged by `memory-byte` on Blargg's `$A000` protocol (`docs/research/phase-1.md`, D1). GBEmulatorShootout comments `7-timing_effect` out as "broken" with no explanation and docboy does not run it, but c-sp verified the aggregate `oam_bug.gb`, which holds all eight, on a DMG-C (DMG-CPU-08); it stays in unless evidence of a real problem is found and recorded.
- [ ] c-sp's aggregate `blargg/oam_bug/oam_bug.gb` matches its hardware-verified `oam_bug-dmg.png` (`framebuffer`).
- [ ] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the eight singles.
- [ ] Unit tests for each trigger (CPU read and write in mode 2, IDU cycle, read with IDU, row 0 untouched, no corruption with the LCD off or outside mode 2), each citing its source.
- [ ] Every SameBoy row- or revision-specific case added is listed in the dossier with the test that needed it.
- [ ] Dossier review done.
- [ ] **Held-out** tests run at the end: docboy's `oam_bug` ROMs except the `*_noisy` ones, which are not deterministic on hardware (result byte `$FFF0`: `$01` pass, `$02` fail, from docboy's `tests/config/dmg.json`). Failures are analysed by mechanism; debugged tests become normal gate tests.
- [ ] PPU and bus within their line budgets.

**Notes for the dossier** (found while refining this phase, 2026-12-03; to be confirmed when it starts)
- SameBoy and docboy model more than Pan Docs: SameBoy changes the read formula by row (`$20`, `$40`, `$60`) and model, and picks "the DMGs that output zeros" for a case that is non-deterministic on its author's unit; docboy distinguishes cases by the low bits of the CPU address and by row `$9C`. The two models disagree with each other and with Pan Docs' "the address has no effect".
- SameBoy also corrupts on reads while OAM is read-blocked but not write-blocked (rows `0` and `$A0`, at the mode 2 edges); Pan Docs and gb-cycle limit the bug to mode 2. To settle with a test.
- Open since phase 2: whether the untimed `[PC]` reads on `HALT` and `STOP` entry trigger the bug (`docs/research/phase-2.md`, D6, D7).
- Open in SameBoy: corruption during OAM DMA ("Todo") and the T-cycle of the trigger inside the M-cycle ("Todo: test T-cycle timing"); docboy needs the value written one T-cycle earlier for row 0.
- Pan Docs: `POP` and `RET` trigger three times, not four; a `PUSH` write and its IDU cycle in the same M-cycle behave as one write.
- gb-cycle kept `oam_bug` green against shootout screenshots with no independent oracle comparison (`docs/TODO.md`, `OAM-CORRUPTION-ORACLE`); lesson only.

---

## Later phases (detailed when reached)

- **Phase 5 — DMG APU.**
- **Phase 6 — Mappers** (MBC2, MBC3 with RTC, MBC5…).
- **Phase 7 — SDL3 frontend** for day-to-day use.
- **Phase 8 — CGB:** double speed, HDMA, palettes, VRAM and WRAM banks.
- **Phase 9 — Integrations:** libretro core and bsnes plugin in `NO_SFC` mode for SGB via LLE.
- **Phase 10 — Homebrew:** 3DS, Switch, Wii U; performance measurement and compile-time configurable precision.

Each will be detailed with scope, deliverables and gate **only once the previous one is closed**.

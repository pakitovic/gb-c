# gb-c roadmap: closed phases

The scope, deliverables and gate of every closed phase, moved out of `docs/ROADMAP.md` without a change of wording so that the roadmap agents read on every task holds only the active phase and the ones after it. A citation such as "`docs/ROADMAP.md`, phase 7" points here through the stub that `docs/ROADMAP.md` keeps for each closed phase.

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
- [x] Mooneye: `acceptance/timer/*`, the CPU `acceptance/` tests that do not depend on the PPU, and `emulator-only/mbc1/*` except `multicart_rom_8Mb` (MBC1M, phase 7; `docs/research/phase-3.md`, D7).
- [x] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on Blargg `cpu_instrs` until its first read of `LY`, where gb-c reads `$FF` with no PPU, and the core's post-boot state matches the committed dump. The full comparison is a phase 4 criterion (`docs/research/phase-3.md`, D9).
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: gbmicrotest `timer_*`, `int_timer_*` and `div_inc_timing_*` (`ctest -L held-out`; list in `docs/research/phase-1.md`, D7): the 55 ROMs pass on their first run, under ASan and UBSan (`docs/research/phase-3.md`, "Held-out").

---

## Phase 4 — DMG PPU with Pixel FIFO `[x]`

**Scope:** DMG PPU modelled as a state machine with fetcher and FIFOs, advanced in blocks. gb-c runs the official boot ROM itself from this phase on.

**Development ladder** (gate tests, climbed rung by rung):

| Rung | Mechanism | Tests |
|---|---|---|
| 1 | Functional raster | `dmg-acid2`, Mooneye `manual-only/sprite_priority`, Blargg `halt_bug` |
| 2 | OAM access | Mooneye `acceptance/bits/mem_oam` |
| 3 | STAT / LY / LYC with fixed-length mode 3 | Mooneye `intr_1_2_timing-GS`, `intr_2_0_timing`, `intr_2_mode3_timing`, `intr_2_oam_ok_timing`, `vblank_stat_intr-GS`, `stat_irq_blocking`, `stat_lyc_onoff`, `di_timing-GS`, `halt_ime0_ei`, `halt_ime0_nointr_timing`, `halt_ime1_timing2-GS`, `interrupts/ie_push` |
| 4 | LCD off/on and restart | Mooneye `lcdon_timing-GS`, `lcdon_write_timing-GS` |
| 5 | Variable-length mode 3 (FIFO: SCX discard, sprite penalties) | Mooneye `hblank_ly_scx_timing-GS`, `intr_2_mode0_timing`, `intr_2_mode0_timing_sprites`; daid `ppu_scanline_bgp`; Mealybug `m3_lcdc_obj_en_change`, `m3_lcdc_obj_en_change_variant` |
| 6 | OAM DMA | Mooneye `oam_dma/basic`, `oam_dma/reg_read`, `oam_dma_start`, `oam_dma_timing`, `oam_dma_restart`, and the CPU accesses timed with it: `add_sp_e_timing`, `call_timing`, `call_timing2`, `call_cc_timing`, `call_cc_timing2`, `jp_timing`, `jp_cc_timing`, `ld_hl_sp_e_timing`, `push_timing`, `ret_timing`, `ret_cc_timing`, `reti_timing`, `rst_timing` |
| 7 | OAM DMA conflict during mode 3 | Ashiepaws `strikethrough` |
| 8 | Post-boot visible state (official boot ROM on gb-c, power-on RAM) | Ashiepaws `bully` |

The ladder follows the phase 4 dossier (`docs/research/phase-4.md`, D5–D7): daid `ppu_scanline_bgp` moved from rung 1 to rung 5, the Mooneye tests phase 3 left for this phase joined rungs 3 and 6, `strikethrough` and `bully` follow the OAM DMA rung, and Mealybug's two `LCDC.1` tests left the held-out for rung 5 (D8, amended 2026-12-04; `docs/HACKS.md`, H1). Lists: `tests/roms/`, every gate test pending until its rung lands (`ctest -L rung<N>`).

**Held-out** (`docs/research/phase-4.md`, D10): Mealybug Tearoom (DMG), AGE `m3-*`, the candidates phase 1 left open (AGE for DMG, SameSuite `ei_delay_halt`, wilbertpol `timer_if`), local demos (Demotronic, Prehistorik Man…) compared frame by frame against SameBoy. When run, analyse in this order: FIFO core (`m3_scx_*`, `m3_scy_change`) → palettes (`m3_bgp_*`, `m3_obp0_change`) → LCDC toggles → window (`m2_win_en_toggle`, `m3_window_*`, `m3_wx_*`, `m3_lcdc_win_*`).

**Gate**
- [x] Every ladder rung passes.
- [x] `tools/sameboy-compare` finds no divergence on the official DMG boot ROM from `0x0000` (registers and `CY`).
- [x] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the whole of Blargg `cpu_instrs`, moved from phase 3 (`docs/research/phase-3.md`, D9).
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: failures are analysed by mechanism, not patched; debugged tests become normal gate tests. 27 of 38 pass; the two `m3_lcdc_obj_en_change` tests moved to rung 5, and the eleven failures are classified in `docs/research/phase-4.md`, "Held-out run".
- [x] PPU within its line budget.

---

## Phase 5 — DMG OAM corruption bug `[x]`

**Scope:** the DMG OAM corruption bug, a CPU–PPU interaction kept apart so phase 4 closes with a clean PPU. Two triggers (Pan Docs, "OAM Corruption Bug"): a CPU read or write to `$FE00–$FEFF` while the PPU scans OAM in mode 2, and an IDU cycle (`INC rr`/`DEC rr`, `[HL+]`/`[HL-]`, `PUSH`/`POP`, `CALL`/`RET`/`RST`, interrupt dispatch, `PC` inside OAM) whose 16-bit value is in that range. The corruption depends on the OAM row the PPU is reading and on the kind of access (read, write), not on the value; per Pan Docs not on the address either, but SameBoy and docboy make the CPU's address matter at the edges of mode 2 (rows `$00` and `$A0`, outside the write lock), and docboy's hardware-verified ROMs follow them there (`docs/research/phase-5.md`, M3, M5, D11). DMG only: CGB and AGB are not affected, even in DMG mode.

**Depends on phase 4:** the mode 2 scan exposes the OAM row it is reading as PPU state, and the CPU already reports IDU cycles with their address (`gb_cpu_cycle_idu()`, `docs/research/phase-2.md`, D4).

**Deliverables**
- Research dossier `docs/research/phase-5.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-5-notes.md`, which the dossier absorbed and replaced (the file is deleted; git history keeps it).
- The corruption applied by the bus from the cycle kind and the PPU's current row, never from a list of opcodes.
- Pan Docs' write formula and SameBoy's DMG-B read, whose pattern is selected by the row for every read, with no read-with-IDU kind (SameBoy and docboy against Pan Docs; maintainer's decision, `docs/research/phase-5.md`, D6). A row-, address- or revision-specific case from SameBoy (`Core/memory.c`, `GB_trigger_oam_bug_read()`, `read_high_memory()`, `write_high_memory()`) enters only when a gate test fails for it, or a held-out test that is debugged and so becomes a gate test (`AGENTS.md`, phase cycle); it depends only on state the hardware has (the row, the access kind, the CPU's address, the model, gb-c being a DMG-B), cites its SameBoy line and has a test that turns red if it is removed. Non-deterministic cases are not emulated; a case SameBoy calls instance-specific but models as a fixed formula of that state may enter (maintainer's decisions, `docs/research/phase-5.md`, D7, D11).
- Test lists: Blargg `oam_bug` singles and c-sp's aggregate ROM (gate), docboy's `oam_bug` suite (held-out).

**Gate**
- [x] Blargg `oam_bug/1-lcd_sync` to `8-instr_effect` **except `7-timing_effect`**, judged by `memory-byte` on Blargg's `$A000` protocol (`docs/research/phase-1.md`, D1). `7-timing_effect` prints the whole OAM at every timing it corrupts, with no bound: its text fills the 8 KiB of cartridge RAM and runs on into the WRAM its own code runs from, so on SameBoy, and on any faithful model, it crashes before writing a result (most likely the shootout's "broken"). It stays covered by the aggregate, which runs it to "07:ok", and by `sameboy-compare` on the single (maintainer's decision, `docs/research/phase-5.md`, D8).
- [x] c-sp's aggregate `blargg/oam_bug/oam_bug.gb` matches its hardware-verified `oam_bug-dmg.png` (`framebuffer`).
- [x] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the eight singles.
- [x] `tools/sameboy-compare` finds no divergence on a synthetic ROM that reads OAM and runs IDU cycles at every M-cycle of mode 2, so each of SameBoy's DMG-B read formulas has a test that turns red without it (`docs/research/phase-5.md`, D7).
- [x] Unit tests for each trigger (CPU read and write in mode 2, IDU cycle, a read taking its row's pattern with or without an IDU step in its M-cycle, row 0 untouched, no corruption with the LCD off or outside mode 2), each citing its source.
- [x] Every SameBoy row- or revision-specific case added is listed in the dossier with the test that needed it.
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: docboy's `oam_bug` ROMs except the `*_noisy` ones, which are not deterministic on hardware (result byte `$FFF0`: `$01` pass, `$02` fail, from docboy's `tests/config/dmg.json`). Failures are analysed by mechanism; debugged tests become normal gate tests. 161 of 262 passed on the first run; SameBoy's mode 2 edge cases (D11) brought 242, ROM by ROM as SameBoy, and the twenty failures shared with SameBoy are classified in `docs/research/phase-5.md`, "Held-out run".
- [x] PPU and bus within their line budgets.

---

## Phase 6 — Joypad and STOP `[x]`

**Scope:** the DMG joypad behind `JOYP` (`$FF00`) and the `STOP` instruction in full. `JOYP` is a 2×4 matrix: bits 5–4 select the rows, bits 3–0 show the selected buttons, active low (Pan Docs, "Joypad Input"; GBCTR, "Port P1"). The joypad interrupt is a high-to-low edge on those four visible lines (Pan Docs, "INT $60"). `STOP` follows Pan Docs' chart ("Using the STOP Instruction"): a held, selected button changes its length and mode; otherwise it enters STOP mode, resets `DIV` and freezes the counter until a selected line goes low. This closes what phases 2 and 3 deferred: the branches with a button held, the wake-up, the `DIV` reset and the frozen counter (`docs/research/phase-2.md`, D7; `docs/research/phase-3.md`, closing review). DMG only: the CGB speed switch through `KEY1` is phase 15.

**Depends on phase 4:** what the PPU and the LCD do during `STOP` with the LCD on. SameBoy, docboy, daid and Pan Docs disagree and no hardware capture was found, so it stays out of this gate as an open question (`docs/research/phase-6.md`, M8).

**Deliverables**
- Research dossier `docs/research/phase-6.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-6-notes.md`, which the dossier absorbed and replaced (the file is deleted; git history keeps it).
- `JOYP` built from the matrix: the frontend sets the buttons with `gb_set_joypad()` and the core derives the visible lines from them and the row selection on every read; post-boot value `$CF`.
- The joypad interrupt raised by the visible edge, whether a button or a selection write causes it (SameBoy `GB_update_joyp()`, `Core/joypad.c`), never by a "button changed" event.
- SameBoy's DMG selection switch delay (`Core/memory.c`, `JOYP` write), with a unit test citing its line.
- `STOP`'s four DMG branches, the `DIV` reset on entry, the counter frozen while stopped (timer, serial clock) and the wake-up by a selected line.
- Switch bounce stays out of the core: it belongs to the mechanical switch, not the chip, and SameBoy is compared with its bouncing turned off (`GB_set_emulate_joypad_bouncing()`).
- Bench: `gb-romtest` gains an input script (button presses and releases at T-cycle times, or right after the next `LD B,B`/`LD C,C`, docboy's trigger; maintainer's decision, `docs/research/phase-6.md`, D12), and `tools/sameboy-compare` feeds the same script to both cores.
- Test lists: docboy's joypad and `STOP` ROMs fetched file by file from a pinned docboy commit with SHA-256, gbmicrotest `poweron_joy_000`, little-things-gb `tellinglys`. Alleyway (local ROM, `skipped` when missing) compared frame by frame against SameBoy from power-on, the commercial case of the OAM corruption bug that needs `JOYP` to run the same code on both cores (`docs/research/phase-5.md`, D10).

**Gate**
- [x] Post-boot `JOYP`: gbmicrotest `poweron_joy_000` and docboy `boot/boot_regs_joypad`.
- [x] docboy `joypad/interactive/*` except the two `*_release` tests (an interrupt on release needs switch bounce), and `joypad/interactive_visual/*`.
- [x] docboy `STOP` branches: `cpu/interactive/stop_joypad{0,1}_interrupt{0,1}` and `cpu/interactive_visual/stop_immediate_exit`. `stop_immediate_exit_joypad_interrupt` needs an interrupt while its button stays held, which only switch bounce gives: it is registered `EXPECT timeout` (maintainer's decision, `docs/research/phase-6.md`, D10).
- [x] docboy `DIV` and timer in `STOP`: `timers/interactive/stop_read_tima_round1`, `stop_read_tima_round2`, `stop_tima_falling_edge`.
- [x] little-things-gb `tellinglys` matches `tellinglys-dmg.png` with the eight presses spread over the frame.
- [x] Unit tests for the matrix (each row, both, none), the edge on a selection write, no interrupt from an unselected row, the selection switch delay, the four `STOP` branches, the `DIV` reset, the frozen counter and the wake-up, each citing its source.
- [x] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the docboy `STOP` and timer tests above, with the same input script on both cores, and on Blargg `oam_bug/7-timing_effect` for 6,657,800 instructions, past the `JOYP` read that made phase 5 stop at 6,600,000 and before its first read of an APU register, `NR10` at entry 6,657,828; the 10,000,000 move to phase 8 (`docs/research/phase-6.md`, D8, amended).
- [x] `tools/sameboy-compare frames` finds no differing frame on Alleyway in 4,000 frames from power-on, past its OAM corruption at frame 3,245; a local ROM, `skipped` in CI and checked on the maintainer's machine (maintainer's decision, `docs/research/phase-6.md`, D13).
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: docboy `interrupts/joypad_interrupt_timing_manual_round1`, `_round2`, `_ei_round1`, `_ei_round2` and `dma/interactive/dma_stop_during_transfer_timing_round1`, `_round2`. Failures are analysed by mechanism; debugged tests become normal gate tests. Five of six passed on the first run; `dma_stop_during_transfer_timing_round1` failed as SameBoy does, and D15 (the OAM DMA frozen through the 8 wake clocks, maintainer's decision) brought all six (`docs/research/phase-6.md`, "Held-out run").
- [x] Joypad (`src/core/joypad.c`) within its budget of 250 lines (`AGENTS.md`; maintainer's decision, `docs/research/phase-6.md`, D14).

---

## Phase 7 — Mappers and `.sav` `[x]`

**Scope:** the cartridge mappers of the DMG library: MBC2, MBC3 with its real-time clock, MBC5 with rumble, and ROM+RAM (header types `$08`, `$09`), beside the no-mapper and MBC1 cartridges phase 3 built (Pan Docs, "MBC2", "MBC3", "MBC5"; GBCTR, "MBC2 mapper chip", "MBC5 mapper chip"). Battery-backed RAM and the RTC reach the frontend as a buffer in the standard `.sav` layout, defined in this phase: the raw cartridge RAM followed, for MBC3 with RTC, by the 48-byte RTC footer of BGB and VBA-M, as SameBoy writes it (`GB_save_battery_to_buffer()`, `Core/gb.c`); no other save format is read or converted (maintainer's decision, 2026-12-03). MBC1M multicarts, which cannot be told from the header (GBCTR, "MBC1 multicarts"), and MBC30 move to phase 10 (maintainer's decision, 2026-12-06). Research dossier: `docs/research/phase-7.md`.

**Depends on phase 6:** the RTC keeps counting while the CPU is in `STOP`, since it runs on the cartridge's own crystal (docboy `mbc3_rtc_gb_stopped_recover`), and `rtc3test` picks its subtests with buttons, through phase 6's input script.

**Deliverables**
- Research dossier `docs/research/phase-7.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-7-notes.md`, which the dossier absorbed and replaced (the file is deleted; git history keeps it).
- Mappers outside the bus: the bus only calls `gb_cart_read()` and `gb_cart_write()`; `src/core/cart.c` keeps the header, ROM, RAM, the `.sav` buffer and the dispatch to one file per mapper (`mbc1.c`, `mbc2.c`, `mbc3.c` with the RTC, `mbc5.c`) (maintainer's decision, 2026-12-05).
- Cartridge RAM stays inside `gb_core_t`, its cap raised from 32 to 128 KiB for MBC5 (`GB_CART_RAM_MAX`; maintainer's decision, 2026-12-06).
- MBC2: register chosen by address bit 8, 4-bit ROM bank, built-in 512 × 4-bit RAM echoed over `$A000–$BFFF`.
- MBC3: 7-bit ROM bank, four RAM banks, the RTC registers S, M, H, DL, DH with halt and day carry, the latch, and the sub-second counter cleared by a write to S. The latch is SameBoy's (any write to `$6000–$7FFF`, `write_mbc()`, `Core/memory.c`); docboy (a rising edge of bit 0) and Pan Docs (`$00` then `$01`) disagree, and the gate's tests contradict each other, so docboy's three edge-only latch ROMs are registered `EXPECT fail` (maintainer's decision, `docs/research/phase-7.md`, D20). A write keeps only each RTC register's bits, as docboy's (D21).
- RTC time source: the RTC counts emulated clocks, as SameBoy's `GB_RTC_MODE_ACCURATE` does (`rtc_run()`, `Core/timing.c`), never a host clock (`AGENTS.md`, rule 7). The frontend passes the Unix time when it saves and loads the `.sav`: the core writes it in the footer and, on load, advances the RTC by the time elapsed since the footer's time (maintainer's decision, 2026-12-06).
- MBC5: 9-bit ROM bank with bank 0 valid in `$4000–$7FFF`, 16 RAM banks; with rumble, bit 3 of the RAM bank register drives the motor. The core reports each change of the motor line through a callback with the clock of the change; averaging it into a strength is the frontend's (maintainer's decision, 2026-12-06).
- ROM+RAM: its RAM always on, with no gate, as Pan Docs' discrete decoder and docboy; SameBoy never enables it (maintainer's decision, `docs/research/phase-7.md`, D23).
- The loader refuses a header type it does not support (`GB_ERR_UNSUPPORTED`), with no fallback to a nearby mapper and no detection of the ROM's content (`AGENTS.md`, rule 3).
- Test lists: Mooneye's MBC2 and MBC5 ROMs and `oam_dma/sources-GS` (c-sp v7.0, already fetched), gbmicrotest `mbc1_*`, docboy's MBC ROMs fetched file by file from its pinned commit with SHA-256, CasualPokePlayer's three MBC3 ROMs fetched file by file from GBEmulatorShootout's pinned commit, and three local commercial ROMs (`skipped` when missing).
- A cartridge budget row in `AGENTS.md` (below).

**Open question carried from phase 4** (closing review): reads of disabled or absent cartridge RAM, and an OAM DMA from `$A0`–`$BF` with no RAM, return in SameBoy the external data bus's last value for 12 clocks (open bus, `read_mbc_ram()`, `GB_read_memory()`, `Core/memory.c`), which SameBoy itself calls naïve; gb-c reads `$FF` (`docs/research/phase-3.md`, D5). Settled: gb-c keeps `$FF`, since no gate test sees anything else, and SameBoy's decaying bus is deferred until a commercial ROM needs it (maintainer's decision, `docs/research/phase-7.md`, D24). Reopened in phase 8: `7-timing_effect`'s comparison sees the bus, so CPU accesses and OAM DMA reads now follow SameBoy's, whose value decays after 12 of its 8 MiHz ticks, 6 clocks (maintainer's decision, `docs/research/phase-8.md`, D30).

**Gate**
- [x] Mooneye `emulator-only/mbc2/*` (7) and `emulator-only/mbc5/*` (8), verified on genuine MBC2A and MBC5 chips, and `acceptance/oam_dma/sources-GS` (`docs/research/phase-4.md`, D7).
- [x] gbmicrotest `mbc1_rom_banks` and `mbc1_ram_banks`.
- [x] docboy `mbc/mbc1/*` (12), `mbc/mbc3/*` (20) with `mbc/mbc3/interactive/mbc3_rtc_gb_stopped_recover`, and `mbc/mbc5/mbc5_8mb_banks` (result byte `$FFF0`). `mbc3_rtc_latch_0_to_2`, `latch_1_to_0` and `latch_1_to_1` need docboy's edge latch and are registered `EXPECT fail` (`docs/research/phase-7.md`, D20).
- [x] CasualPokePlayer `latch-rtc-test`, `ramg-mbc3-test` and `rtc-invalid-banks-test` match their reference pictures (`framebuffer`; GBEmulatorShootout `testroms/cpp/` pictures, whose origin is not stated; docboy replaced its copy of `latch-rtc-test`'s with its own model's output, `docs/research/phase-7.md`, M4).
- [x] Unit tests for each mapper's registers and banking, the RTC (counting, halt, day carry, latch, the sub-second reset, counting in `STOP`), the time elapsed between saving and loading, the motor callback and the loader's refusal of unsupported types, each citing its source.
- [x] The `.sav` buffer is identical byte for byte to SameBoy's `GB_save_battery_to_buffer()` after the same ROM tests, but for the footer's 8-byte time, which SameBoy takes from the host clock and is checked apart, and loading it back restores the same state (maintainer's decision, `docs/research/phase-7.md`, D22).
- [x] `tools/sameboy-compare frames` finds no differing frame from power-on on three local commercial ROMs, one per mapper: F-1 Race (MBC2), Pokémon Gold (MBC3 with RTC) and Pokémon Pinball (MBC5 with rumble); `skipped` in CI and checked on the maintainer's machine (maintainer's decision, 2026-12-06), each with an input script that reaches play; each ROM's frame count, at least 4,000, is fixed in the dossier after measuring (D25). F-1 Race (5,000 frames), Pokémon Gold (10,000) and Pokémon Pinball (6,000) match; F-1 Race needed SameBoy's DMG `STAT` write case at the HBlank to OAM edge, hack H2 (`docs/HACKS.md`; maintainer's decision, `docs/research/phase-7.md`, D26).
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: c-sp `rtc3test` (its three subtests, picked through the input script) and Mealybug `mbc/mbc3_rtc`. Failures are analysed by mechanism; debugged tests become normal gate tests. All four passed on the first run (`docs/research/phase-7.md`, "Held-out run").
- [x] Cartridge and mappers (`src/core/cart.c` and the mapper files) within their budget of 1,000 lines, a row of its own in `AGENTS.md`; the bus row no longer counts `cart.c` (maintainer's decision, 2026-12-06): 833 of 1,000 at closing.

---

## Phase 8 — DMG APU `[x]`

**Scope:** the DMG audio processing unit behind `$FF10`–`$FF3F`: the frame sequencer driven by the system counter's `DIV` bit 4 (DIV-APU), `NR52` power, the two pulse channels with length, envelope and CH1's sweep, the wave channel and its RAM, the noise channel and its LFSR, the DACs and the `NR51`/`NR50` mix (Pan Docs, "Audio", "Audio Registers", "Audio Details"; GBCTR has no APU chapter). SameBoy is the model (`Core/apu.c`), DMG-B only; `PCM12`/`PCM34` and the CGB differences are phase 15. The APU runs in SameBoy's clock domain, 2 MiHz APU cycles with its `lf_div` and CH4 `alignment` as state, advanced in blocks from the same counter as the timer: gb-cycle's channel 4 never matched SameBoy on Zelda after translating that bookkeeping to T-cycles by hand (`docs/research/phase-8.md`). Research dossier: `docs/research/phase-8.md`.

**Depends on phase 6:** the DMG APU stops while the CPU is in `STOP` (SameBoy `timers_run()`, `Core/timing.c`), and a `DIV` write steps the frame sequencer through the counter phase 3 built.

**Deliverables**
- Research dossier `docs/research/phase-8.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-8-notes.md`, which the dossier absorbed and replaced (the file is deleted; git history keeps it).
- `src/core/apu.c` within the APU budget; the bus only decodes `$FF10`–`$FF3F` and calls it.
- Every DMG mechanism in the notes' table as SameBoy models it, each citing its SameBoy line: read masks, `NR52` power-off (wave RAM kept, DMG length writes accepted while off), the extra DIV-APU step from a `DIV` write, extra length clocking, the first duty step after power-on, the sweep's delayed calculation and negate lock, the envelope's trigger reload, CH3's sample buffer and DMG wave RAM access window and retrigger corruption, CH4's 14-bit counter, shift 14/15, DMG feedback latch and delayed start.
- SameBoy's DMG `NR43` live-write and `NRx2` "zombie" glitches: SameBoy calls them partly non-deterministic and models a fixed variant of its own units; that variant enters as in phase 5 (D7, D11), depending only on hardware state, with its SameBoy line cited and a test that turns red without it (maintainer's decision, 2026-12-07).
- Wave RAM's power-on contents drawn after OAM from the same seed, as SameBoy's `reset_ram()` for DMG-B (`src/core/gb.c`, `power_on_ram()`).
- Output contract: the core hands over each channel's level (0–15) and the integer mix through `NR51` and `NR50`, with the clock of each change; each channel stays a separate value up to the mix, where phase 9's mute switch will mask it (`GB_set_channel_muted()`, `update_sample()`; `docs/research/debug-layers.md`). The high-pass filter (Pan Docs' charge factor), the DAC fade as SameBoy models it and the resampling to the host rate live in a separate output module, portable and in integer arithmetic, outside the emulated state; SameBoy's "interference" noise, tuned by ear, stays out (maintainer's decisions, 2026-12-07). `gb_callbacks.audio_sample` is replaced by one callback reporting each change (clock, channel level, `NR50`, `NR51` or the DAC mask), and the output module is a library of its own, `src/audio/` with `include/gb/gb_audio.h`, whose DAC delay is its own resampler's latency (maintainer's decisions, `docs/research/phase-8.md`, D13, D27, D28).
- Bench: `tools/sameboy-compare audio` records every change of each channel's level (clock, channel, value) and of `NR50`, `NR51` and the DAC enables on both cores from power-on, and stops at the first difference with the APU writes before it; `gb-romtest` gains Gambatte's `outaudio` detector (output constant or not over the last frame, on the core's mix, no filter). The final PCM of both is written for listening and measured, with no threshold (maintainer's decision, 2026-12-07).
- Test lists: Blargg `dmg_sound` (c-sp v7.0, already fetched), docboy's APU ROMs fetched file by file from its pinned commit with SHA-256, c-sp's Gambatte `sound/` ROMs with a DMG result, SameSuite and Mooneye from c-sp v7.0, four local commercial ROMs (`skipped` when missing).

**Gate**
- [x] Blargg `dmg_sound`: the twelve singles (`$A000`) and the combined ROM against SameBoy's image (c-sp v7.0: on hardware it repeats forever).
- [x] docboy `apu/*` (320) and `boot/boot_regs_audio`, `boot_regs_audio_off` (result byte `$FFF0`). SameBoy fails eleven `ch1_period_sweep_*`, one-step edges of its delayed sweep calculation, read in the dossier against docboy's model and registered `EXPECT fail` (maintainer's decision, `docs/research/phase-8.md`, D25).
- [x] Gambatte `sound/` with a DMG `outaudio` result (89; DMG-CPU-08, revision unknown, so failures are compared with SameBoy first, `AGENTS.md`). SameBoy misses three, one-cycle edges registered `EXPECT fail` (`docs/research/phase-8.md`, D19).
- [x] SameSuite `apu/div_write_trigger` and `div_write_trigger_10` (verified on a DMG-B), Mooneye `bits/unused_hwio-GS` and `boot_hwio-dmgABCmgb` (`docs/research/phase-4.md`, D7).
- [x] `tools/sameboy-compare` finds no divergence (registers and `CY`) on Blargg `oam_bug/7-timing_effect` for 10,000,000 instructions past the `0x0100` handoff, cut at 6,657,800 in phase 6 by its read of `NR10` (`docs/research/phase-6.md`, D8). It runs from power-on with the boot ROM on both cores (12,205,200 entries), since its runaway code reads the boot ROM's logo from VRAM, which the post-boot path does not draw (`docs/research/phase-4.md`, D9), and it needs SameBoy's external data bus (maintainer's decision, `docs/research/phase-8.md`, D30).
- [x] `tools/sameboy-compare audio` finds no difference on the `dmg_sound` singles and on a synthetic ROM that writes `NR43` and `NR42` at every APU cycle phase of a running CH4, so each glitch case has a test that turns red without it.
- [x] `tools/sameboy-compare audio` finds no difference from power-on on four local commercial ROMs: Zelda: Link's Awakening (6,500 frames, its intro, which writes `NR43` with CH4 playing and takes the DMG delayed start, and its title tune), Donkey Kong (4,000 frames; phase 4's frame comparison stopped on its `NR51` read at frame 355), Metroid II (8,000 frames, its title tune and intro demo), all with no input, and Super Mario Land (4,000 frames), which plays nothing without input and gets one Start press at frame 700 through the input script; `skipped` in CI and checked on the maintainer's machine (maintainer's decisions, 2026-12-07; `docs/research/phase-8.md`, D21, D26). All four match, change by change (`docs/research/phase-8.md`, "Commercial ROMs").
- [x] Unit tests for each mechanism of the deliverables, each citing its source, and for the output module (high-pass filter against Pan Docs' formula, resampling independent of the emulated state).
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: Gambatte's 50 `sound/` ROMs with a DMG screen result (`_out<hex>`, judged against Gambatte's digit patterns). Failures are analysed by mechanism; debugged tests become normal gate tests (maintainer's decision, 2026-12-07). 49 of 50 passed on the first run; `ch2_late_reset_nr52_2b` fails as SameBoy fails it and is kept `EXPECT fail` (maintainer's decision, `docs/research/phase-8.md`, D32).
- [x] APU (`src/core/apu.c`) within its budget of 2,500 lines and the output module (`src/audio/`) within its 600 (`AGENTS.md`): 1,499 and 347 at closing.

---

## Phase 9 — SDL3 frontend `[x]`

**Scope:** a frontend for day-to-day use on PC, built on SDL3, with rewind and fast forward; the debug switches with their UI (layers in the core, channel mutes in the output module); and the persistence layer's first library. The frontend drives emulated time itself, since the core never paces itself (`AGENTS.md`, rule 7), and it reaches the core only through `include/gb/gb.h` and phase 8's output module (`include/gb/gb_audio.h`). Research dossier: `docs/research/phase-9.md`.

**Depends on phase 8:** sound reaches the host through `src/audio/` (`docs/research/phase-8.md`, D13, D27, D28), and the mute switches mask each channel in the output module, before the mix (D28). On phase 7: the `.sav` and the time elapsed off-session enter only through `gb_save_battery()` and `gb_load_battery()` with the Unix time passed in; the frontend never feeds host time into the running core, as gb-cycle's did (`docs/research/phase-9.md`).

**Deliverables**
- Research dossier `docs/research/phase-9.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-9-notes.md`, which the dossier absorbs and replaces (the file is deleted; git history keeps it).
- The frontend in two parts (maintainer's decision, 2026-12-07): a loop with no SDL (pacing against an abstract audio queue, rewind, the input script, a headless mode), and a thin SDL3 layer (window, audio device, keyboard and gamepad, file dialog, rumble), both under `src/frontends/sdl3/`.
- Pacing by the audio device: the loop runs the core until the audio queue holds its target latency and presents the last complete frame; fast forward runs unthrottled and thins the audio, as SameBoy does (maintainer's decision, 2026-12-07).
- Rewind on an in-process snapshot: the frontend copies `gb_core_t` into memory it owns, with each frame stored as a difference from its key frame as SameBoy's `Core/rewind.c` does (`docs/research/phase-9.md`, D31); valid only in the same running binary and never written to disk. Portable save states stay in phase 11 (maintainer's decision, 2026-12-07).
- User interface: a simple menu drawn over the picture inside the window, driven by keyboard or gamepad, as gb-cycle's and SameBoy's SDL frontends have; SDL3's native file dialog to open a ROM, hotkeys with brief on-screen text, and a plain settings file; no Dear ImGui (maintainer's decision, 2026-12-07, amended the same day).
- Basic options (`docs/research/phase-9.md`, D13): remappable hotkeys (pause, reset, rewind, fast forward, fullscreen, a PNG screenshot, the debug switches; no hotkey saves the `.sav`, which the save policy writes on its own, D22) and gamepad bindings, D-pad or stick directions, rumble strength, window scale, master volume and mute, a fast-forward speed cap, rewind length and memory cap, the boot ROM's folder with a SHA-256 check and the choice to skip it, the saves folder and recent ROMs (maintainer's decision, 2026-12-07).
- Picture: integer scaling, SameBoy's four DMG palettes (`GB_PALETTE_GREY`, `_DMG`, `_MGB`, `_GBL`) and its simple frame blending; no LCD shaders (maintainer's decision, 2026-12-07).
- The debug switches (`docs/research/debug-layers.md`): BG, window and object layers, masked as a pixel leaves the FIFO, with the debug-only window flag per FIFO load; and a mute switch for each of the four audio channels at the mix, in the output module `src/audio/`, where SameBoy keeps its `GB_set_channel_muted()` (its output stage, `Core/apu.c`; `docs/research/phase-9.md`, D28), so the core gets no mute state. Neither changes emulated state or timing. Always compiled in and applied as masks with no branch in the hot loop, so every build has them; the API, one mask of hidden layers and one of muted channels, is settled in the dossier (maintainer's decisions, 2026-12-03, 2026-12-06 and 2026-12-07).
- The persistence layer (`docs/research/persistence-layer.md`): a library of its own, outside the core and the frontends, in two levels, buffer-to-buffer codecs with no I/O and no clock, and files with atomic writes. It never changes the core. Save files in other layouts, such as mGBA's MBC2 RAM packed two cells to a byte in 256 bytes against the 512 of BGB, VBA-M, Gambatte and SameBoy, are converted there, never by the core, which reads only phase 7's `.sav`; further cases are placed when they appear. When to save is the frontend's policy, which compares copies of the `.sav` about once a second (maintainer's decisions, 2026-12-07).
- CI: the loop with no SDL, the codecs and the headless mode build and run on all seven targets, big-endian and ILP32 included; the SDL3 layer builds on the native Linux, macOS and Windows jobs against an SDL3 release pinned by its full commit hash, which git checks every fetched object against, as SameBoy is pinned, and cached outside the repository (maintainer's decisions, 2026-12-07; amended 2026-12-09, `docs/research/phase-9.md`, D14, "The CI, as built").
- A budget row for the SDL3 frontend in `AGENTS.md`: 3,000 lines without tests, about 1,000 of them for the menu (maintainer's decision, 2026-12-07). The row is indicative only, unlike the core's strict budgets, and was set to 5,000 at closing (maintainer's decision, 2026-12-09), on a count of 4,674 taken at PR #128; the frontend had 5,045 lines when phase 9 closed, and the figure became 6,500 when phase 11 started (maintainer's decision, 2026-12-10).

Later phases add their own frontend parts (link sessions, printer output, camera input).

**Gate** (judged by the headless mode in CI, plus a written checklist on the maintainer's machine; maintainer's decision, 2026-12-07)
- [x] The headless mode runs the frontend's own loop with no window and no audio device, fed by `gb-romtest`'s input script, and its frame and audio hashes match `gb-romtest` on the ROMs the dossier lists: the five `headless-*` gate tests (`tests/roms/frontend.cmake`).
- [x] Rewind: running, rewinding and replaying the same input gives the same frame and audio hashes as the run without rewind, in the headless mode: the third run of each `headless-*` test, which also fails unless the rewind lands on the frame asked for.
- [x] Unit tests for the debug switches: a hidden layer and a muted channel change no timing and no emulated state (`STAT`, `LY`, interrupts, `NR52`, the channel's own counters), each mask hides what `docs/research/debug-layers.md` says, and the BG and window switches together match SameBoy's background switch: `test_ppu` (`test_layers_*`), `test_audio` (`test_mute_*`) and `sameboy_frames_dmg-acid2_hide-*`.
- [x] Unit tests for the persistence codecs (mGBA's packed MBC2 RAM both ways) and for atomic file writes: `test_persist_codec`, `test_persist_file`.
- [x] The SDL3 frontend builds warning-free on the native Linux, macOS and Windows jobs against the pinned SDL3 (PR #127; main at `9bf8f10`).
- [x] Day-to-day use checked on the maintainer's machine against the dossier's checklist: opening a ROM, input from keyboard and gamepad, sound with no breaks, rewind, fast forward, palettes and frame blending, the menu and every basic option, the layer and channel switches, rumble, and the `.sav` with the RTC across sessions. Every line passed on 2026-12-10; the polish it asked for came in PRs #129–#131, #137, #142 and #143 (`docs/research/phase-9.md`, "The maintainer's checklist").
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: docboy `joypad/interactive_visual/joypad_buttons_dpad` and Blargg `oam_bug/oam_bug.gb` through the headless mode's hash and rewind comparisons (`docs/research/phase-9.md`, D32). Failures are analysed, not patched. Both passed on their first run (`docs/research/phase-9.md`, "Held-out run").
- [x] SDL3 frontend within its indicative budget, set to 5,000 lines at closing (planned at 3,000; maintainer's decision, 2026-12-09), and the persistence codecs and files within their 300 each (`AGENTS.md`): 53 and 246 at closing; the frontend had 5,045 lines at closing (PR #144), not the 4,674 first reported, which were its size at PR #128, and its figure became 6,500 when phase 11 started (maintainer's decision, 2026-12-10).

---

## Phase 10 — Uncommon DMG mappers `[x]`

**Scope:** the cartridge boards of the DMG library phase 7 left out: MBC1M multicarts, MBC30, MMM01, M161, HuC1 and HuC3 (Pan Docs, "MBC1", "MBC3", "MMM01", "M161", "HuC1", "HuC3"; GBCTR, "MBC1 multicarts"). Moved ahead of the link-port phases from the old uncommon-mappers phase, now phase 21, which keeps the CGB-only boards MBC6 and MBC7 (maintainer's decision, 2026-12-10). HuC1 and HuC3 are DMG cartridges with an infrared LED and receiver on the cartridge, not the CGB's `RP` port; this phase models the receiver as dark and ignores the LED, as docboy does; SameBoy's receiver also sees the cartridge's own LED (`ir_run()`, `Core/timing.c`), an echo that moves to phase 20 with the link between two consoles (`docs/research/phase-10.md`, M8, D22). Research dossier: `docs/research/phase-10.md`.

**Depends on phase 7:** the loader, the dispatch to one file per mapper, the `.sav` layout and the RTC's time source (emulated clocks, the Unix time passed when the `.sav` is saved and loaded) are phase 7's; HuC3's clock uses the same source. The new mappers keep their state in `gb_cart`, as phase 7's do, so phase 11's save states can serialise it.

**Deliverables**
- Research dossier `docs/research/phase-10.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-10-notes.md`, which the dossier absorbed and replaced (the file is deleted; git history keeps it).
- The cartridge in a folder of its own, `src/core/cart/`, moved without behaviour change in a `refactor:` commit at the start of the phase, with the budget counted per file (`AGENTS.md`; maintainer's decision, 2026-12-10).
- Board detection in the loader (`cart.c`) only, once, when the ROM is loaded, under the scoped exception to rule 3 (`AGENTS.md`; maintainer's decision, 2026-12-10). SameBoy's rules first (`GB_configure_cart()`, `Core/mbc.c`): the trailing 32 KiB holding a header whose logo matches the first one and whose type is `$0B`–`$0D`, or `$11` (Mani's 4 in 1 multicarts), is an MMM01; then an MBC1 of at least `$44000` bytes whose logo repeats at `$40104` is an MBC1M; an MBC3 with more than 2 MiB of ROM or 32 KiB of RAM is an MBC30, which supersedes phase 7's D10 for MBC30. M161, which SameBoy does not emulate, follows docboy (`is_m161()`, `cartridge/factory.cpp`): a menu titled `TETRIS SET`. Each rule cites its source and has a unit test.
- MBC1M (in `mbc1.c`) and MBC30 (in `mbc3.c`) as variants of their chips, as SameBoy and docboy model them.
- MMM01, M161, HuC1 and HuC3, one file each. M161 follows docboy (`cartridge/m161/m161.tpp`); HuC3's microcontroller (its mailbox, semaphore and 256-nibble memory) follows Pan Docs and docboy (`docs/research/phase-10.md`, D18); the others follow SameBoy, with docboy read beside it and every disagreement documented.
- HuC3's clock on emulated time, adding a minute every 60 emulated seconds and kept across a reset, since SameBoy's accurate-mode HuC3 clock never advances (`docs/research/phase-10.md`, M6, D19); its alarm and `.sav` footer as SameBoy writes them (`GB_huc3_rtc_time_t`, `GB_save_battery_to_buffer()`, `Core/gb.c`).
- Test lists: Mooneye `emulator-only/mbc1/multicart_rom_8Mb` (c-sp v7.0, already fetched), c-sp `mbc3-tester`, docboy `zoomten/mbc30` and `mbc/huc3/*` (9) fetched file by file from its pinned commit with SHA-256, and local commercial ROMs (`skipped` when missing).

**Gate**
- [x] Mooneye `emulator-only/mbc1/multicart_rom_8Mb`, c-sp `mbc3-tester`, docboy `zoomten/mbc30` and `mbc/huc3/*` (9).
- [x] Unit tests for each detection rule (a board that matches and one that misses by a byte), each mapper's registers and banking, HuC1's infrared mode reading dark, HuC3's commands, clock and alarm, each citing its source.
- [x] The `.sav` buffer is identical byte for byte to SameBoy's for every new battery board, but for the footer's time, as in phase 7 (D22), and loading it back restores the same state. HuC3 saves differ where D18 departs from SameBoy, whose microcontroller memory is its live clock: docboy's six `command`/`scratchpad` ROMs are registered with their measured first difference, and Pocket Family GB, whose days differ, is compared with the HuC3 footer's minutes and days masked (maintainer's decision, `docs/research/phase-10.md`, "Commercial ROMs").
- [x] `tools/sameboy-compare frames` finds no differing frame from power-on on one local commercial ROM per board, each with an input script that reaches play and a frame count fixed in the dossier: Momotarou Collection (MBC1M), Momotarou Collection 2 and a Mani 4 in 1 with `$11` in its trailing header (MMM01), Pokémon Card GB (HuC1) and Pocket Family GB (HuC3); M161's Mani 4 in 1 (Tetris, Alleyway, Yakuman, Tennis) against docboy with `tools/docboy-compare`. MBC30 has no DMG game (Pokémon Crystal is CGB-only) and is judged by its tests. `skipped` in CI and checked on the maintainer's machine (maintainer's decision, 2026-12-10). All six match, each in play, with one script (`docs/research/phase-10.md`, "Commercial ROMs").
- [x] Dossier review done.
- [x] **Held-out** tests run at the end: Pocket Bomberman and Daikaijuu Monogatari II (HuC1), and the Mani 4 in 1 Bubble Bobble, Gambaruger and R-Type II (MMM01), compared frame by frame with SameBoy from power-on; local, `skipped` in CI (`docs/research/phase-10.md`, D20). Failures are analysed by mechanism; debugged tests become normal gate tests. Five of five match SameBoy on the first run; Daikaijuu Monogatari II stops at its name entry on both cores (`docs/research/phase-10.md`, "Held-out run").
- [x] `cart.c` within 500 lines and each mapper file within 350 (`AGENTS.md`): `cart.c` 397, `board.c` 240 of its 250, the largest mapper `huc3.c` 350, at closing.

---

## Phase 11 — Save states `[x]`

**Scope:** the whole emulated state of a `gb_core_t` written to a buffer and read back, field by field with explicit byte order, so a state holds the same bytes on every CI target whatever its byte order and data model. Moved ahead of the link-port phases so that each later phase serialises the state it adds as part of its own gate (maintainer's decision, 2026-12-10). The format is gb-c's own with a strict version: a state of another version is refused, as SameBoy's native format does (`Core/save_state.c`); unlike SameBoy's, which dumps its struct and so ties a state to one byte order (`GB_SECTION`, `Core/gb.h`), it is portable. SameBoy's BESS footer, which lets other versions and other emulators load a state, waits for phase 22 (maintainer's decision, 2026-12-10). A state leaves out what is lent or is not emulated state: the ROM, the framebuffer, the callbacks, the debug masks and the boot ROM's bytes, which SameBoy does not save either. On load the MBC3's clock comes back exactly as it was saved, as in SameBoy's accurate mode, with no time elapsed applied; the `.sav` keeps phase 7's elapsed time (maintainer's decision, 2026-12-10). Research dossier: `docs/research/phase-11.md`.

**Depends on phase 9:** the rewind settled the frontend's side of a restore (lending the ROM, framebuffer and callbacks again, the output module's own timeline and the mixer shadow; `docs/research/phase-9.md`, D18), and the persistence library holds the envelope and writes files atomically (`docs/research/persistence-layer.md`). On phase 10: the new mappers keep their state in `gb_cart`.

**Deliverables**
- Research dossier `docs/research/phase-11.md`, written when the phase starts (`AGENTS.md`, phase cycle), seeded with the pre-research notes `docs/research/phase-11-notes.md`, which the dossier absorbed and replaced (the file is deleted; git history keeps it).
- The state's size, save and load calls in `include/gb/gb.h`; a load that fails leaves the core untouched. Names and contract settled in the dossier.
- The serialiser in `src/core/state.c`, a strict row of 600 lines in `AGENTS.md` (maintainer's decision, 2026-12-10). Cartridge RAM saved at its header's size.
- The envelope (magic, format version, ROM fingerprint) in the persistence codecs; a state of another ROM or another version is refused.
- SDL3 frontend: ten slots per ROM next to its `.sav`, saved and loaded with remappable hotkeys and from the menu, restored with the rewind's protocol. `gb-headless` can start from a state file, so a test case is replayed without playing up to it (maintainer's decision, 2026-12-10).
- From phase 12 on, every phase serialises the state it adds and its gate includes the round-trip test for it (maintainer's decision, 2026-12-10).

**Gate**
- [x] Round trip: on the ROMs the dossier lists, running on after a state is saved and loaded gives the same frame and audio hashes as the run that was never cut. In `gb-romtest` the state is saved after every 7,919th instruction and loaded into the same core filled with a garbage pattern ($A5, $00, $5A and $FF at successive cuts, in one run); in the headless mode it is saved to a file at a frame and loaded by a second process (maintainer's decisions, 2026-12-10: this test, not structs generated from a field list, catches a forgotten field; `docs/research/phase-11.md`, D22).
- [x] The same state, byte for byte, on all seven CI targets: the SHA-256 of a state taken at a fixed frame of each listed ROM matches a committed value.
- [x] Unit tests for every refusal (another version, another ROM, a truncated buffer), each leaving the core untouched; the boot ROM's bytes absent from a state; the MBC3's clock restored as saved.
- [x] Save and load from the slots checked on the maintainer's machine, with the `.sav` and the RTC across a load: every line of the checklist passed on 2026-12-11 (`docs/research/phase-11.md`, "Closing review").
- [x] Dossier review done.
- [x] **Held-out** tests run at the end, named in the dossier. Failures are analysed, not patched. Ten of ten passed on the first run (`docs/research/phase-11.md`, "Held-out run").
- [x] `src/core/state.c` within 600 lines, the persistence codecs within their 300, and the SDL3 frontend's size reported against its indicative 6,500 (`AGENTS.md`; maintainer's decision, 2026-12-10): 571, 220 and 5,446 at closing, the persistence files 266 of 300.

---

## Phase 12 — Models and revisions `[x]`

**Scope:** the model as state the core holds (`gb_model`), chosen by the frontend and the test runner and never guessed from the ROM, with each test list naming the models its reference was verified on, as Mooneye's suffixes do. Three models join the DMG-B. The Game Boy Pocket (MGB), with its boot ROM and every case SameBoy's `GB_MODEL_MGB` has: power-on WRAM and wave RAM, the OAM corruption reads (rows with `(row & $18) == 0`, row `$40`, the row `$A0` edge), the `JOYP` selection delay, no pixel 0 case of `LCDC.1` (`docs/HACKS.md`, H1), the CH3 retrigger, and no column lost when the window starts at `WX` = pixel + 6 (`docs/research/phase-12.md`, M3). The DMG-0, the DMG-B with its own boot ROM and post-boot state (Mooneye `boot_*-dmg0`, Pan Docs "Power Up Sequence"). The DMG-C, with the two differences its references show: `LCDC`'s first step carries bits 2, 3, 4 and 6 instead of bit 0, and `SCY` lands with `SCX` (M5). The DMG-A is a name for the DMG-B: no test tells them apart; and the Game Boy Light (MGL) is a name for the MGB, as SameBoy emulates it (D15, amended). Beside the models, the first pixel of a line enters the DMG-0, the DMG-B and the DMG-C as one mechanism, the first place where the DMG-B leaves SameBoy, on a DMG-B photograph (M7, D19). Oracles per model: SameBoy for the DMG-B and the MGB, Pan Docs and mooneye-gb for the DMG-0, and for the DMG-C its hardware references, with docboy read beside them for information only (maintainer's decisions, 2026-12-10 and 2026-12-11; `docs/research/dmg-revisions.md`). Research dossier: `docs/research/phase-12.md`.

**Depends on phase 11:** the state's model field and its refusal of another model (`docs/research/phase-11.md`, D9); every model's state round trip is part of this gate. On phases 4, 5, 6 and 8: each MGB case changes a mechanism one of them built, and is tested with that phase's bench.

**Deliverables**
- Research dossier `docs/research/phase-12.md`, seeded with `docs/research/dmg-revisions.md`, which stays as the record of what is known about each revision.
- `gb_model` with `GB_MODEL_DMG_0`, `GB_MODEL_DMG_C` and `GB_MODEL_MGB`, `GB_MODEL_DMG_A` an enumerator equal to `GB_MODEL_DMG_B` and `GB_MODEL_MGL` one equal to `GB_MODEL_MGB`; the model held in `gb_core_t` and read where each mechanism lives, as SameBoy does, with no table of per-model parameters (D7, D8).
- Bench: `gb_rom_test()` takes `MODELS`, the models a reference was verified on, and registers the test once per model; `--model` in `gb-romtest`, `gb-headless` and `tools/sameboy-compare`; `dmg0_boot.bin` and `mgb_boot.bin` fetched from the pinned source with SHA-256, never stored (D21).
- Synthetic `sameboy_frames` ROMs that write `LCDC.2`, `.3`, `.4` and `.6` in the middle of mode 3, passing on the DMG-B before any model code: they pin SameBoy's landing, which no comparison did (D6).
- The OAM corruption bug in a file of its own, `src/core/oam_bug.c`, moved out of `bus.c` with no behaviour change (D22).
- The DMG-0's post-boot state from gb-c's own run of `dmg0_boot.bin`, committed and regenerated by a test (D20); the MGB's from SameBoy.
- The MGB's cases, each behind a comparison with SameBoy's MGB or a unit test citing its line (D12).
- The DMG-C's landing as one model-dependent step in `land_write()`, with no new state (D13).
- The first pixel: column 0 leaves with the AND of its colour on its own dot and on the next one; H1 stays whole; `sameboy_frames_objects-tall` registered as a known difference from SameBoy (D19).
- The window in Mealybug `m3_lcdc_win_en_change_multiple_wx`: clearing `LCDC.5` travels in `LCDC`'s first step on the DMG-0, the DMG-B and the DMG-C, the second place where the DMG-B leaves SameBoy on a DMG-B photograph, and the DMG-C's late window start keeps its column; the six `sameboy_frames` comparisons that clear `LCDC.5` in mode 3 registered as known differences (D25).
- Save states: the model in the state, a state of another model refused, the format's version unchanged (D14).
- SDL3 frontend: a "Model" entry in the settings menu and file, one boot ROM per model paired by SHA-256, `gb-headless --model` (D23).
- A budget row for the OAM corruption bug in `AGENTS.md`: 400 lines, strict.

**Gate**
- [x] DMG-B: the synthetic `LCDC.2`, `.3`, `.4`, `.6` ROMs show no difference from SameBoy; every test registered before this phase keeps its verdict, but for the two first-pixel tests, which pass, and `sameboy_frames_objects-tall` (D19), and for `m3_lcdc_win_en_change_multiple_wx`, which passes, and the six `sameboy_frames` ROMs that clear `LCDC.5` in mode 3, known differences from SameBoy (D25); the committed state digests do not change.
- [x] DMG-A: a unit test shows it is the DMG-B (same enumerator, same state), and another that the Game Boy Light (`GB_MODEL_MGL`) is the MGB (maintainer's decision, 2026-12-11; D15, amended).
- [x] DMG-0: Mooneye `boot_regs-dmg0`, `boot_div-dmg0` and `boot_hwio-dmg0`, with the boot ROM and from the post-boot state, and the Mooneye tests with no suffix or `-GS`; the post-boot state regenerates identically.
- [x] MGB: Mooneye `boot_regs-mgb`, the `-dmgABCmgb` tests and those with no suffix or `-GS`; `tools/sameboy-compare` finds no divergence on the MGB boot ROM from `0x0000` and on Blargg `cpu_instrs` from the `0x0100` handoff; each case of M3 has a test that turns red without it (D12). `cpu_instrs` reads the MGB's A, `$FF`, as a CGB and stops in `STOP` after its first test: SameBoy and gb-c agree on the 1,392,797 instructions up to it and both stand still, which meets the criterion (maintainer's decision, 2026-12-11; `docs/research/phase-12.md`, "Closing review").
- [x] DMG-C: 22 of Mealybug's 24 tests match their `*_dmg_blob.png`, the 7 of difference 2 among them (four of the 22 and AGE `m3-bg-scx` are held-out); AGE's `m3-*` and `-dmgC` tests, c-sp's Blargg picture ROMs but `oam_bug` and the Mooneye tests with no suffix, `-GS`, `-dmgABC` or `-dmgABCmgb` pass. `m3_lcdc_win_en_change_multiple_wx`, AGE `oam-read-dmgC-cgbBC` and `oam-write-dmgC` are researched and either explained as a mechanism or kept `EXPECT fail` with their analysis in the dossier (D18). At closing all 24 of Mealybug's match, `m3_lcdc_win_en_change_multiple_wx` explained (D25) and the two first-pixel tests passing (D19); AGE's two OAM tests are kept `EXPECT fail`, since they read their author's power-on OAM (maintainer's decision; "Step 5, the research of D18").
- [x] First pixel: Mealybug `m3_lcdc_bg_en_change` and AGE `m3-bg-bgp` pass on the models their references were taken on, and `tools/sameboy-compare` finds no difference on the local commercial ROMs of phases 6 to 10 on the maintainer's machine, the M161 one against docboy included (D19).
- [x] Every model: `dmg-acid2` (held-out on the DMG-0), and the state round trip of phase 11 on one ROM per new model, its SHA-256 the same on all seven CI targets (D14).
- [x] Unit tests for the refusal of a state of another model, each MGB case and the DMG-C's landing, each citing its source.
- [x] The model picked from the SDL3 player's menu, checked on the maintainer's machine with each boot ROM: every line of the checklist passed on 2026-12-12, after the reset was made to read the boot ROM anew (PR #187; `docs/research/phase-12.md`, "Closing review").
- [x] Dossier review done.
- [x] **Held-out** tests run at the end (`docs/research/phase-12.md`, D24): for the MGB, Mooneye `madness/mgb_oam_dma_halt_sprites`, Blargg's `oam_bug` aggregate and `halt_bug` against SameBoy's MGB picture, and `sameboy-compare audio` on the `dmg_sound` singles but 10; for the DMG-C, Mealybug `m3_window_timing`, `m3_wx_5_change`, `m3_bgp_change_sprites` and `m3_scx_high_5_bits`, AGE `m3-bg-scx` and c-sp's `oam_bug-dmg.png`; for the DMG-0, `dmg-acid2` and Mooneye `ppu/intr_2_mode0_timing_sprites` from its boot ROM; one local commercial ROM compared with SameBoy on the MGB, and the state round trip on a ROM outside the gate's list. Failures are analysed by mechanism; debugged tests become normal gate tests. 25 of 26 passed on the first run; `mgb_oam_dma_halt_sprites` fails as SameBoy's MGB fails it and is kept `EXPECT fail` (maintainer's decision, 2026-12-11; `docs/research/phase-12.md`, "Held-out run").
- [x] `oam_bug.c` within its 400 lines, the bus, PPU, APU and joypad within theirs, `state.c` within 600, and the SDL3 frontend's size reported against its indicative 6,500 (`AGENTS.md`): 254 of 400, the bus 788 of 1,000, the PPU 1,848 of 4,000, the APU 1,659 of 2,500, the joypad 208 of 250, `state.c` 573 of 600 and the frontend 5,961 at closing.

---

## Phase 13 — SGB and SGB2 `[x]`

**Scope:** the Super Game Boy as two parts. The Game Boy part is three models of the core: the SGB on its NTSC and PAL clocks (21,477,272 / 5 and 21,281,370 / 5 Hz) and the SGB2 on 4,194,304 Hz, with their boot ROMs, power-on RAM, post-boot states and every case SameBoy's SGB CPU has apart from its DMG-B (palette and `LCDC` writes in mode 3, no `JOYP` selection delay, the `JOYP` lines driven by the host, the first frame after the LCD turns on, the SGB2's OAM corruption reads; `docs/research/phase-13.md`, M3). The core's SGB is always what SameBoy calls a `NO_SFC` model: it meets its host only through the ICD interface phase 0 reserved (pixel, hreset, vreset, `P1` writes, the joypad lines). The Super NES part is a library outside the core, `src/sgb/`, which does in HLE what SameBoy's `Core/sgb.c` does: the packet wire, the header packets, `MLT_REQ`, palettes, attributes, the transfers, `MASK_EN`, the border and the 256×224 picture (maintainer's decision, 2026-12-12; D18). SameBoy is the oracle of both models, its unverified cases included (D19). The SGB's tests run on the SGB NTSC, not on the SGB2 or PAL (maintainer's decision, 2026-12-11; D3). Left out: `SOUND`, `SOU_TRN`, `DATA_TRN`, `JUMP` and the other commands that need a Super NES, as SameBoy leaves them, and SameBoy's default border (D10); until a game sends a border the library shows one of its own, the maintainer's (D37). SameBoy's start animation and jingle were left out too (D20) and came in after the phase closed, rewritten in `src/sgb/start.c` with gb-c's logo (maintainer's decision, 2026-12-14; `docs/research/sgb-start.md`). The SGB2's link connector gets a peer in phase 14; the SGB has none. Research dossier: `docs/research/phase-13.md`.

**Depends on phase 12:** the model as state of the core, `MODELS` in the test lists and one boot ROM per model. On phase 11: the state round trip of each new model, and the library's state as a block of its own in the envelope. On phase 7: a cartridge clock's second is counted in the model's clocks, so the rate is the model's (D4).

**Deliverables**
- Research dossier `docs/research/phase-13.md`, reviewed by the maintainer (Q1–Q7 decided, D18–D24); D4–D17 are confirmed one at a time when the code starts.
- `gb_model` with `GB_MODEL_SGB_NTSC` (`GB_MODEL_SGB` an enumerator equal to it), `GB_MODEL_SGB_PAL` and `GB_MODEL_SGB2`, and the clock rate read from the model by the core, the cartridge clocks, the output module and the frontends (D4).
- `sgb_boot.bin` and `sgb2_boot.bin` fetched from the pinned source with SHA-256, never stored; power-on RAM and the post-boot states from SameBoy (D5).
- The core's SGB cases, each behind a comparison with SameBoy's SGB or SGB2 or a unit test citing its line (D6, D19, D22).
- The ICD interface live on the SGB models and tested with a fake host: `gb_set_joypad()` has no effect on them, the lines come from `gb_icd_set_joyp()` (D7).
- The library `src/sgb/` with `include/gb/gb_sgb.h`, in portable integer C with no allocation, its state held by the frontend, rewritten from SameBoy function by function in standard C (D8); the header by the wire or, for a start with no boot ROM, by a call (D9); the transfers read the last complete picture three frames later, as SameBoy (D11); the built-in palettes by title (D21); the start with SameBoy's timing, the CPU held 106 frames and the picture and sound hidden until its counter reaches 200, the 210th frame from power-on since SameBoy counts from -10, on a black screen inside the border (D20, D38), which the start's animation and jingle replaced after the phase closed (`docs/research/sgb-start.md`).
- Bench: `sgb`, `sgb-pal` and `sgb2` in `MODELS` and `--model`, Mooneye's `-S`, `-sgb` and `-sgb2` suffixes, `tools/sameboy-compare` on the SGB models and its frame comparison on the composed 256×224 picture (D12); synthetic `sameboy_frames` ROMs for each group of commands (D13).
- Save states: the ICD lines in the core's state, the library's state as its own block in the envelope, a state of another model refused, the format's version unchanged (D15).
- SDL3 frontend: "Super Game Boy (NTSC)", "Super Game Boy (PAL)" and "Super Game Boy 2" under "Model", each paired with its boot ROM by SHA-256; a "Border" entry, with the border (256×224) or without it (160×144 with the SGB's colours); players 2 to 4 on the second to fourth gamepads; pacing and resampling at the model's rate (D23).
- The borrowed border (D25): with "Border" set to "Always" (the entry has SameBoy's three modes, "SGB only", "Always" and "Never"; maintainer's decision, 2026-12-13, D34) and a model that is not an SGB (the DMG-0, DMG-B, DMG-C and MGB), the player shows the SGB border of an SGB-enhanced game around the model's own 160×144 picture, a picture no hardware gives. It follows SameBoy's `GB_borrow_sgb_border()` (`Core/gb.c`): the player, never the core, runs a second, throwaway SGB core with the library on the same ROM for at most 600 frames of the game with no input (609 of the console's, which SameBoy starts 9 frames into its start), keeps the first border the game sends and frees that core; the running core is untouched. A ROM whose header byte `$146` is not `$03`, or that sends no border in that time, gets the plain 160×144 picture. The library gives the border apart from the composed picture and composes it around a picture in colours that are not the SGB's.
- A budget row for `src/sgb/` in `AGENTS.md`: 900 lines, strict (D16).

**Gate**
- [x] SGB: Mooneye `boot_regs-sgb`, `boot_div-S`, `boot_div2-S` and `boot_hwio-S`, with the boot ROM and from the post-boot state, and the Mooneye tests with no suffix or `-GS`; `dmg-acid2`.
- [x] SGB: `tools/sameboy-compare` finds no divergence on the SGB boot ROM from `$0000` and on Blargg `cpu_instrs` from the `$0100` handoff, and each case of M3 has a test that turns red without it.
- [x] SGB2: Mooneye `boot_regs-sgb2` and the three `-S` tests, with the boot ROM and from the post-boot state; no divergence from SameBoy's SGB2 on its boot ROM; its power-on WRAM and its two OAM corruption reads each behind a comparison that turns red without them (D22).
- [x] SGB PAL: a unit test shows it is the SGB but for its rate, and another that a cartridge clock's second is the model's rate on each of the three models.
- [x] The ICD interface: the fake host's unit tests (each callback's count and order in a frame, the joypad lines, no effect of `gb_set_joypad()`), each citing its source.
- [x] The library: SameSuite `sgb/command_mlt_req` and `sgb/command_mlt_req_1_incrementing`, and CasualPokePlayer `sgb-ext-test` against GBEmulatorShootout's picture; unit tests for the packet machine, the header packets, each command, the built-in palettes and the composition, each citing its source.
- [x] `tools/sameboy-compare frames` finds no differing frame of the composed picture on D13's synthetic ROMs, from the 210th frame from power-on, where SameBoy's counter, which starts at -10, reaches 200 (maintainer's decision, 2026-12-13; `docs/research/phase-13.md`, "Step 6 as built, first part").
- [x] `tools/sameboy-compare frames` finds no differing frame of the composed picture against SameBoy's SGB on five local commercial ROMs, each with an input script that reaches play and a frame count fixed in the dossier: Donkey Kong, Kirby's Dream Land 2, Pokémon Azul, Wario Blast and Tetris; `skipped` in CI and checked on the maintainer's machine (D24). All five match, each in play: 6,000 frames each and 8,000 for Pokémon Azul (`docs/research/phase-13.md`, "Commercial ROMs").
- [x] Every SGB model: the state round trip of phase 11, core and library, its SHA-256 the same on all seven CI targets; unit tests for the refusal of a state of another model.
- [x] Every test registered before this phase keeps its verdict, and the committed state digests do not change, but for the nine of the DMG-B whose count of clocks since the last frame moved when the PPU was caught up before every IDU cycle, as SameBoy's (maintainer's decision, 2026-12-12; `docs/research/phase-13.md`, D31).
- [x] The borrowed border (D25): unit tests for the library's border read apart and its composition around a foreign picture; on D13's border ROM, the border borrowed on the DMG-B is the one SameBoy borrows for its DMG-B (the one the SGB shows, but for the map entries the SGB's picture does not draw, which SameBoy's borrowed drawing takes by their low byte), the picture inside is the DMG-B's own, and the running core's frame and audio hashes are those of the run with "Border" off.
- [x] The three models, the border, the borrowed border on a DMG model and players 2 to 4 checked on the maintainer's machine against the dossier's checklist: every line passed on 2026-12-13; it found the black frame around a game that sends no border, which the library's default border replaced (PR #218; `docs/research/phase-13.md`, D37, "Closing review").
- [x] Dossier review done, with every difference from SameBoy noted in it decided one at a time by the maintainer (2026-12-13; `docs/research/phase-13.md`, "The differences from SameBoy, one at a time", "Closing review").
- [x] **Held-out** tests run at the end (D24): Mario's Picross, Street Fighter II, Killer Instinct, Mega Man V, Mole Mania and Space Invaders compared with SameBoy's SGB on the composed picture (local, `skipped` in CI); the state round trip on a ROM outside the gate's list; SameSuite's two `sgb/` ROMs on the SGB2 and on the SGB PAL. Failures are analysed by mechanism; debugged tests become normal gate tests. Thirteen of thirteen passed on the first run; Street Fighter II over three changes of border (`docs/research/phase-13.md`, "Held-out run").
- [x] `src/sgb/` within its 900 lines and its `state.c` within 150, the joypad, bus, PPU and `state.c` within theirs, and the SDL3 frontend's size reported against its indicative 6,500 (`AGENTS.md`): 880 of 900 and 136 of 150, the default border's file 219 of its 300 (D37), the joypad 248 of 250, the bus 826 of 1,000, the PPU 1,955 of 4,000 and `state.c` 579 of 600 at closing; the frontend 6,680, its figure set to 7,000 (maintainer's decision, 2026-12-13; D36).

---

## Phase 14 — Game Link `[x]`

**Scope:** the link port in full and two consoles joined by a DMG-04 cable. The port gains its external clock: with `SC` bit 0 clear, each pulse from the other side shifts one bit, and a pulse that arrives with `SC` bit 7 clear is dropped, as SameBoy's (`GB_serial_set_data_bit()`, `Core/gb.c`; maintainer's decision, `docs/research/phase-14.md`, M3). The frontend meets the port bit by bit, with SameBoy's two moments for the console on its internal clock (the bit put on the line, and the clock's edge) and two calls for the far side; phase 3's byte callback is removed (D4, D5). The cable and the session of two cores live in a library outside the core, `src/link/` (D6). The two cores are kept in step as SameBoy's frontends keep theirs: the one that is behind runs one instruction, so they meet at every instruction, never at every cycle (maintainer's decision, 2026-12-14; D7). One core's speed was measured before the phase started: 18× to 19× real time on commercial ROMs on the maintainer's machine, and 6.9× to 8.3× for each of two cores under that rule, which costs about a fifth over cores that never meet (`docs/research/phase-14.md`, "Measurements"). Only the models that have the port are linked: the DMG-0, DMG-B, DMG-C, MGB and SGB2; an SGB on the NTSC or PAL clock is refused (D8). The serial clock stays a divider of the system clock, never a fixed 8,192 Hz, so that phase 15 only adds the CGB's fast internal clock (`SC` bit 1) and double speed to it, with no redesign of the transfer, `SB` or the endpoint (Pan Docs, "Serial Data Transfer (Link Cable)"; maintainer's decision, 2026-12-12). The phase has two parts and one gate: the link itself, judged by the benches and the headless mode, and then the SDL3 player, whose details are an addendum to the dossier written once the first part is merged (D12). Research dossier: `docs/research/phase-14.md`.

**Depends on phase 3:** the serial port's internal clock and its place on the system counter (`docs/research/phase-3.md`, M6, D3). On phase 11: the envelope, which carries the cable's state as a block of its own. On phase 13: the SGB2, and the players' controls, which the player's second part shares.

**Deliverables**
- Research dossier `docs/research/phase-14.md`, reviewed by the maintainer (Q1–Q8 decided); its proposals are confirmed one at a time when the code starts.
- The core: the external clock, `serial_bit_start` and `serial_bit_end` in `gb_callbacks`, the two calls for the far side, and `serial_byte` removed, with `gb-romtest`'s `serial` detector gathering its bytes in the benches' shared code (D4, D5).
- The library `src/link/` with `include/gb/gb_link.h`, in portable C with no allocation: the cable, which holds the bit each side latched, and the session, which runs the core that is behind (D6, D7).
- Bench: `gb-romtest` with a second ROM, model, detector and input script; `tools/sameboy-compare link`, two gb-c cores against two SameBoys under the same rule, on both traces or both pictures; synthetic ROM pairs for each case of the dossier's M3, M4, M6 and M8; a small speed bench in `tools/`, read on the maintainer's machine and not run as a CI test (D10).
- Test lists: docboy's 75 `serial/` ROMs of one console and its 8 `interrupts/serial_*`, fetched file by file from its pinned commit with SHA-256, and its two-player pairs (D11).
- Save states: the cable's state as a block of its own in the envelope, which only a linked session's state has; a single console's state keeps its bytes, its version and its committed digests (D9).
- The headless mode runs two linked consoles, each with its ROM, model and input script.
- Second part, SDL3 player: a window for each linked console, each with its own ROM; the window that has the focus takes the usual controls; a setting assigns a control (the keyboard, a gamepad) to each player, shared with the SGB's players 2 to 4 (maintainer's decision, 2026-12-14; D12). The addendum settles the rest: the sound of two consoles, pause, rewind and the slots of a session.
- A budget row for the link library in `AGENTS.md`: 400 lines, strict (D13).

**Gate**
- [x] docboy `serial/` (75) and `interrupts/serial_*` (8) (result byte `$FFF0`). `serial_abort_to_81_sc_round1` fails on SameBoy too and is registered `EXPECT fail` (`docs/research/phase-14.md`, M7). All pass but `serial_abort_to_81_sc_round1` (`tests/roms/docboy.cmake`).
- [x] docboy's pair `serial_two_players_basic_transfer_master` with `..._slave`: both screens match `ok.png`. Its pair with `..._slave_sc_00` needs a pulse taken with `SC` bit 7 clear and is registered `EXPECT fail` (M3). `docboy-serial-two-players-basic-transfer` passes.
- [x] `tools/sameboy-compare link` finds no divergence on either trace (registers and `CY`) on the synthetic pairs, and each case of M3, M4, M6 and M8 has a pair that turns red without it. Twelve pairs, `sameboy_link_<pair>`, each with a `sameboy_link_cable_<pair>` that diverges with no cable (`tests/sameboy-compare/link.cmake`).
- [x] An SGB2 linked to a DMG shows no divergence from SameBoy's on a synthetic pair, and the library refuses an SGB on the NTSC or PAL clock (unit test). `sameboy_link_halt@sgb2+dmg-b`, and with the SGB2 under its host, `@sgb2-host+dmg-b`; `test_link`.
- [x] Unit tests for the external clock (a pulse that shifts, a pulse dropped with `SC` bit 7 clear, the eighth pulse's `IF` bit 3, a transfer that never ends with nothing connected), the two moments of the internal clock, the cable's latch, two masters, two slaves, either side in `STOP`, and the session's rule, each citing its source. `test_serial`, `test_link`.
- [x] `tools/sameboy-compare link` finds no differing frame on either picture against two linked SameBoys, on local commercial ROMs, each side with its own input script and a frame count fixed in the dossier: Tetris and Dr. Mario in their two-player modes, and a trade between Pokémon Roja and Pokémon Azul from two `.sav` files; `skipped` in CI and checked on the maintainer's machine (D11). Tetris (4,000 frames), Dr. Mario (4,000) and the trade (7,500), which completes, show no differing frame (`docs/research/phase-14.md`, "Commercial ROMs").
- [x] The state round trip of phase 11 on a linked session, both cores and the cable's block, cut while a byte is in flight; its SHA-256 the same on all seven CI targets. The committed digests of single consoles do not change. The `link-session-*` tests (`tests/roms/link.cmake`).
- [x] Every test registered before this phase keeps its verdict. 3,666 of 3,666 pass on the maintainer's machine with the local ROMs, none skipped.
- [x] Speed, read on the maintainer's machine with the bench: two linked DMGs run above 5× real time each on the gate's commercial ROMs. 10.0× to 13.8× each on an Apple M4 (`docs/research/phase-14.md`, "Speed").
- [x] The headless mode's frame and audio hashes of two linked consoles match `gb-romtest`'s on the ROM pairs the dossier lists. The headless runs of the `link-session-*` tests.
- [x] Second part: the two windows, the focus, the controls setting and a Pokémon trade checked on the maintainer's machine against the addendum's checklist. Every line passed on 2026-12-15.
- [x] Dossier review done, with every difference from SameBoy noted in it, each with its kind, decided one at a time by the maintainer. Thirteen differences decided on 2026-12-15, all of kind (a), all left and documented (`docs/research/phase-14.md`, "Closing review", "The differences from SameBoy, one at a time").
- [x] **Held-out** tests run at the end: Tennis, F-1 Race (two players by cable), Street Fighter II, Wario Blast and Faceball 2000 compared with two linked SameBoys on both pictures (local, `skipped` in CI). Failures are analysed by mechanism; debugged tests become normal gate tests. Five of five match on the first run; Wario Blast turned out to have no game by cable on a Game Boy (`docs/research/phase-14.md`, "Held-out run").
- [x] `serial.c` within its 500 lines, the link library within its 400, `state.c` within 600, and the SDL3 frontend's size reported against its indicative 7,000 (`AGENTS.md`). 197 of 500, 327 of 400 and 579 of 600 at closing; the player 6,714, the headless mode 921 of 1,200 and the linked pair 283 of 500.

## Phase 15 — CGB `[x]`

**Scope:** the Game Boy Color. A CGB is two machines in one: in CGB mode it adds double speed and `KEY1`, the two VRAM banks and the seven switchable WRAM banks, the colour palettes and tile attributes, HDMA and the general transfer, the serial port's fast clock (`SC` bit 1) and the CGB's APU differences (wave RAM access, length counters at power-off, `PCM12`/`PCM34`, the frame sequencer in double speed); in compatibility mode it runs a DMG cartridge with the palettes its boot ROM chose (Pan Docs, "CGB Registers", "Palettes", "VRAM DMA Transfers", "Speed switch"; SameBoy, `Core/`). The models are SameBoy's six (maintainer's decisions, 2026-12-14 and 2026-12-23; `docs/research/phase-15.md`, D3): the CGB-E is the reference, built whole and first; the CGB-D is the E with its differences; the CGB-C is the early family; the CGB-B is the C with its extra length clock; the CGB-A is the B with the CGB-0's OAM DMA collision; the CGB-0 is the A with `cgb0_boot.bin`. A boot ROM never makes a model: it is paired by SHA-256. SameBoy is the oracle. Its cases with no known mechanism (the `NR10` corruption table, the `NR43` glitch maps, the HDMA collision) stay out until a registered test needs one, and then enter behind `GB_HACKS` (maintainer's decision, 2026-12-15; D18). The core holds no table of palettes by title: a DMG cartridge started on a CGB with no boot ROM gets palette set `$00`, and each game's colours come from running the real boot ROM (D19). Left out: the infrared port's link (`RP` is a register only; phase 20), the AGB (phase 16) and the CGB-only mappers (phase 21). The CGB is the largest phase left and, after the SGB, the most critical one for the emulator, so the dossier splits it into 21 small steps, each with its mechanisms, its tests and an objective definition of done (maintainer's decision, 2026-12-12; D4, D17, D29). Research dossier: `docs/research/phase-15.md`.

**Depends on phase 12:** the model as state of the core and `MODELS` in the test lists. On phase 11: each new model's state round trip. On phase 14: the serial clock as a divider of the system counter, which the fast clock and double speed only extend, and the link session, whose lead the dossier expects to need no weighting in double speed and step 15 measures (`docs/research/phase-14.md`, "The differences from SameBoy, one at a time", 9). On phase 13: the borrowed border and the colour curve of an SGB's colours.

**Deliverables**
- Research dossier `docs/research/phase-15.md`, reviewed by the maintainer (Q1–Q11 decided, D18–D29); D5–D17 are confirmed one at a time when the code starts. It absorbed and replaced the pre-research notes `docs/research/phase-15-notes.md` (the file is deleted; git history keeps it).
- The half clock, before any CGB code: the core counts half clocks inside and the API keeps clocks, since SameBoy times the PPU in 8 MiHz ticks; a refactor with no behaviour change (D6).
- `gb_model` with `GB_MODEL_CGB_E`, `_D`, `_C`, `_B`, `_A` and `_0`; the model asked by family where each mechanism lives, with three predicates (is a CGB, is in CGB mode, is in double speed) and never one "is colour" flag (D5, D7).
- A new unit `src/core/cgb.c` for the CGB's system registers (the banks, `KEY0`, `KEY1`, the small registers, the speed switch), with a strict row of 400 lines; the palettes in the PPU and HDMA in `dma.c`, in their rows (D8, D24).
- `cgb_boot.bin`, `cgbE_boot.bin` and `cgb0_boot.bin` fetched from the pinned source with SHA-256, never stored; power-on RAM and the post-boot states from SameBoy (D9).
- The CGB-E in single speed: palettes and the picture in CGB mode, the boot ROM and compatibility mode, the CGB's line (locks, `STAT`, `LY`), writes in mode 3, `HALT` and `STOP`, OAM DMA, HDMA and the APU (D17, steps 3 to 11).
- Double speed: the switch and its pause, measured against Pan Docs' figure, which differs from SameBoy's; the timer and the DMA; the PPU's side; HDMA and the APU (steps 12 to 14).
- The serial port's fast clock, and two linked CGBs compared with two linked SameBoys at each of the four rates (D14; step 15).
- The CGB-D, the CGB-C and the CGB-B, A and 0, each difference a mechanism that depends on the model with a test that turns red without it (steps 16 to 18).
- Bench: `--model` for each CGB model in `gb-romtest`, `gb-headless` and `tools/sameboy-compare`; pictures compared as 15-bit colours (D10); the test lists naming the models each reference was verified on (D11).
- Test lists: Blargg `cgb_sound` and `interrupt_time`, Mooneye's `-C` and `-cgb*` tests, AGE, SameSuite, Mealybug's `_cgb_c` and `_cgb_d` pictures, `cgb-acid2`, MagenTests and daid's speed switch and `STOP` ROMs; docboy's 7,934 CGB ROMs, fetched from its repository at the pinned commit, registered by family with the step of their mechanism and run on the native CI jobs only (D20); Gambatte's 3,154 `cgb04c` results on the CGB-C, at step 17 (D21).
- Save states: the CGB's blocks in a file of their own, `src/core/state_cgb.c`, with a strict row of its own; a DMG family model's state keeps its bytes, its version and its committed digests, and a state of another model is refused (D13, D23).
- SDL3 player: the CGB models under "Model", each paired with its boot ROM by SHA-256, and an "Automatic" entry that reads the header's CGB flag when a ROM is loaded, the frontend's choice and never the core's (D28); a "Colour correction" setting with SameBoy's seven modes, starting on its default, modern balanced, for the CGB's screen and for the curve SameBoy's frontends apply to an SGB's colours, which phase 13 left as plain levels (D27; `docs/research/phase-13.md`, D35); the CGB models in phase 13's borrowed border, so "Border" shows the Super Game Boy border of an SGB-enhanced game while it runs on a CGB (The Legend of Zelda: Link's Awakening DX is the maintainer's example), with the CGB core untouched and no hybrid model, unlike mGBA's `GB_MODEL_SCGB` (maintainer's request, 2026-12-12; `docs/research/phase-13.md`, D25). Its details are an addendum to the dossier written before step 19 (D16).
- Speed measured with phase 14's bench from step 12 on, the base for phases 17 and 20 (D15, D26; `docs/research/link-performance-notes.md`).

**Gate**
- [x] The half clock: every test, comparison and committed state digest registered before the phase is unchanged on all seven CI targets (step 2).
- [x] CGB-E: `tools/sameboy-compare` finds no divergence (registers and `CY`) on `cgbE_boot.bin` from `$0000`, with a CGB and with a DMG cartridge, and on Blargg `cpu_instrs` from the `$0100` handoff; Mooneye `boot_regs-cgb`, `boot_hwio-C` and `boot_div-cgbABCDE`, with the boot ROM and from the post-boot state; MagenTests `key0_lock_after_boot`.
- [x] CGB-E: `cgb-acid2` matches its picture, and `dmg-acid2` on the CGB its CGB picture.
- [x] CGB-E, the line and mode 3: Mooneye's `-C` and unsuffixed `ppu/` tests; AGE's `cgbE` tests and its `m3-*` pictures; SameSuite `ppu/blocking_bgpi_increase`; the Mealybug `_cgb_d` pictures the E gives; synthetic `sameboy_frames` sweeps of each register show no differing frame.
- [x] CGB-E: AGE `halt/*`, daid `stop_instr` and `stop_instr_gbc_mode3`, and Mooneye's timing and `oam_dma/*` tests on the CGB.
- [x] CGB-E, HDMA: SameSuite `dma/`, MagenTests `hblank_vram_dma`, and no divergence on a synthetic ROM that starts each kind of transfer at every dot of a line.
- [x] CGB-E, APU: Blargg `cgb_sound`, the twelve singles and the combined ROM; SameSuite `apu/` on the E; `tools/sameboy-compare audio` finds no difference on the singles and on phase 8's synthetic `NR43`/`NR42` ROM.
- [x] Double speed: AGE `spsw-*` and `-ds` ROMs, daid `speed_switch_timing_div`, `_ly` and `_stat`, Blargg `interrupt_time`; no divergence on a synthetic ROM that switches speed at every dot, and no differing frame or audio difference on the synthetic sweeps in double speed; the switch's pause measured and recorded in the dossier. AGE's `spsw-tima-cgbE` and `spsw-ch2-lc-delay-cgbBCE` fail as on SameBoy and are `EXPECT fail`.
- [x] docboy's CGB families, each registered at the step of its mechanism (result byte `$FFF0`); a failure SameBoy's CGB-E shares is read in the dossier and registered `EXPECT fail` (D20). 6,122 tests, 375 of them `EXPECT fail`, every one SameBoy's too.
- [x] The fast serial clock: unit tests of the four rates, and `tools/sameboy-compare link` finds no divergence on either trace on synthetic pairs of CGBs, one at each rate and one with the two consoles at different speeds.
- [x] CGB-D: Mealybug's `_cgb_d` pictures and SameSuite `channel_1_sweep_restart_2` (two pictures and the SameSuite ROM fail on SameBoy's D and are `EXPECT fail` on gb-c's, the ROM by the maintainer's decision of 2026-12-21; `docs/research/phase-15.md`, "Step 16 as built"), each difference from the E with a test that turns red without it, and the E's verdicts unchanged.
- [x] CGB-C: AGE's `cgbBC` tests, Mealybug's `_cgb_c` pictures and Gambatte's `cgb04c` results, family by family; each family passes or is analysed in the dossier, failures compared with SameBoy first (D21).
- [x] CGB-B, A and 0: SameSuite's `extra_length_clocking` ROMs of the four channels, Mooneye `boot_div-cgb0`, a unit test of the OAM DMA collision that tells the CGB-A from the B, and the five points of the dossier's "Before step 18" settled by the maintainer (2026-12-23; `docs/research/phase-15.md`, "Step 18 as built").
- [x] Unit tests for each register and predicate, each citing its source; a DMG cartridge on a CGB with no boot ROM shows palette set `$00` (D19).
- [x] Every CGB model: the state round trip of phase 11, its SHA-256 the same on all seven CI targets; a state of another model refused. The committed digests of the models before this phase do not change. `cgb-acid2` on the six and four more ROMs on the CGB-E, registered at the closing.
- [x] Every test registered before this phase keeps its verdict.
- [x] `tools/sameboy-compare frames` and `audio` find no difference against SameBoy's CGB-E on Super Mario Bros. Deluxe, with an input script that reaches play and a frame count fixed in the dossier; local, `skipped` in CI and checked on the maintainer's machine (D22). 6,000 frames, no difference.
- [x] Speed, read on the maintainer's machine with the bench: one CGB core in double speed runs above 10x real time, and two linked CGBs in double speed above 5x each (D26). 14.8x one core, 5.5x each of two linked.
- [x] The player: the headless mode's frame and audio hashes match `gb-romtest`'s on CGB ROMs; unit tests of the colour curves against SameBoy's; the CGB models, "Automatic", the colour correction and the borrowed border on a CGB checked on the maintainer's machine against the addendum's checklist. Every line of the checklist passed on 2026-12-23.
- [x] Dossier review done, with every difference from SameBoy noted in it, each with its kind, decided one at a time by the maintainer; difference 9 of phase 14 among them. Nine differences decided while the phase was built and fourteen at the closing.
- [x] **Held-out** tests run at the end (D25): `cgb-acid-hell`; wilbertpol's `-C` tests; three docboy families, `apu/ch4`, `double_speed/hdma` and `double_speed/timers`, chosen by the maintainer after the first run on SameBoy; Prehistorik Man in compatibility mode, Demotronic and one video of each GBVideoPlayer compared with SameBoy's CGB-E on the picture (local, `skipped` in CI); the state round trip on a ROM outside the gate's list. Failures are analysed by mechanism; debugged tests become normal gate tests. Every one passes or matches SameBoy's CGB-E but ten of docboy's, which SameBoy fails too (`docs/research/phase-15.md`, "Step 21: the held-out run").
- [x] `cgb.c` within its 400 lines, `write_land.c` within its 400 and `state_cgb.c` within its row, the CPU, PPU, APU, timer, DMA, bus, serial port and `state.c` within theirs, and the SDL3 player's size reported against its indicative 7,000 (`AGENTS.md`). All within; the player at 7,165 lines, its figure set to 7,500 (2026-12-23).

## Phase 16 — AGB `[x]`

**Scope:** the Game Boy Advance in GB/CGB mode and its boot ROM, and the Game Boy Player, the AGB inside the GameCube's Game Boy Player, which SameBoy models as a bit of the model, `GB_MODEL_GBP_A` (`Core/model.h`), and Gambatte-Speedrun times as a platform of its own; the dossier settles what it changes and whether it enters (maintainer's decision, 2026-12-15). Read for the dossier (2026-12-21; `docs/research/phase-15.md`, "Before step 18", and the comparison of emulators it points to): SameBoy has one AGB, the AGB-A, about 20 places from the CGB-E (the APU's digital mix and wave RAM access, infrared, frame parity, the colour curve, the HDMA collision, less switch bounce), and names `AGB_0`, `AGB_B`, `AGB_E` and `GBP_E` only in comments; the AGB-0 differs from the AGB-A only by its boot ROM, `cgb_agb0_boot.bin`, 2 bytes from `cgb_agb_boot.bin` (vibeEmu, `Agb0`; the same logo fix as the CGB-E's), so it fits as a name or a boot-ROM pairing, not a model; the GBP-A differs from the AGB-A only by having no switch bounce (`Core/joypad.c:8`), which gb-c does not emulate, so in the core it is the AGB-A; vibeEmu and nubo model far less of the AGB than SameBoy (the APU and the boot state), so SameBoy stays the oracle; the AGS's AGB-B and E stay out.

The dossier is written and its five questions are decided (maintainer's decisions, 2026-12-24; `docs/research/phase-16.md`, "The questions, as decided"): one model, the AGB-A; the AGB-0 is its boot ROM and the Game Boy Player does not enter; where a dump of a real GBA contradicts SameBoy, gb-c follows the hardware if there is a mechanism and a registered test that needs it; the `NR43` glitch of the AGB stays out, but for writes with bit 7 clear, which Shantae's sound needs (maintainer's decision, 2026-12-26).

**Depends on phase 15:** the CGB-E, which the AGB is but for the differences below, and the model asked by family where each mechanism lives.

**Deliverables**
- Research dossier `docs/research/phase-16.md`, reviewed by the maintainer.
- The model predicates in a unit of their own, `src/core/model.c`, with a strict row of 120 lines, "D or later" told apart from "exactly D or E"; a refactor with no behaviour change (step 1).
- `GB_MODEL_AGB_A`, with `cgb_agb_boot.bin` and `cgb_agb0_boot.bin` fetched from the pinned source with SHA-256, never stored; the handoff with no boot ROM; `RP` and `$FEA0`–`$FEFF` (step 2).
- A battery RAM detector in `gb-romtest` and the lists on `agb-a`: AntonioND's `gbc-hw-tests` at a pinned commit, with its dumps from a GBA and a GBA SP, Mooneye, AGE, SameSuite and Gambatte's `_gba.png` pictures (step 3).
- The AGB's APU: the wave RAM lock and `NRx4` (step 4), and the digital mix in the audio module (step 5).
- The OAM DMA collision and the repeated frame (step 6; OAM DMA and HDMA from `$E000` up stay as SameBoy has them, maintainer's decision, 2026-12-24), the `TAC` write glitch (step 7) and the LCD's turning off one cycle later, if its mechanism is found (step 8).
- The SDL3 player's "AGB-A" under "Model" (maintainer's decision, 2026-12-24) and the AGB's colour curve; the ROM reports' AGB rows (step 9).

**Gate** (the evidence, criterion by criterion: `docs/research/phase-16.md`, "Closing review")
- [x] The predicates' refactor leaves every registered test, comparison and state digest unchanged.
- [x] Mooneye `boot_regs-A`, `boot_div-A` and `boot_hwio-C`, and whichboot, with the boot ROM and from the post-boot state; no trace divergence from SameBoy's AGB on the boot ROM, with a CGB and a DMG cartridge, and on Blargg `cpu_instrs`.
- [x] Every Mooneye, AGE and SameSuite ROM verified on an AGB, or that SameBoy's AGB passes, passes; the rest are analysed in the dossier.
- [x] Gambatte's 17 `_gba.png` pictures.
- [x] SameSuite `channel_1_freq_change_timing-A`, and a unit test that turns red for each APU difference of the dossier's M3.
- [x] `tools/sameboy-compare audio` finds no difference from SameBoy's AGB on Blargg's `cgb_sound` singles.
- [x] `gbc-hw-tests` with GBA dumps: each ROM passes or is analysed; `tac_set_enabled` and `tac_set_everything` match to the byte.
- [x] Shantae: `tools/sameboy-compare frames` and `audio` find no difference from SameBoy's AGB; local, `skipped` in CI and checked on the maintainer's machine.
- [x] The state round trip on the AGB, its SHA-256 the same on every CI target; no earlier model's committed digest changes.
- [x] Every test registered before this phase keeps its verdict.
- [x] The player's AGB, checked on the maintainer's machine.
- [x] Dossier review done, with every difference from SameBoy noted in it, each with its kind, decided one at a time by the maintainer.
- [x] **Held-out** tests run at the end: `gbc-hw-tests`' SP dumps of `interrupts/`, `lcd/mode2/`, `lcd/mode3/` and `lcd/lcd_frame_timings/ly_equals_lyc/`; wilbertpol's `boot_regs-A`; the state round trip on a ROM outside the gate's list; one of the two Zelda Oracle games against SameBoy's AGB (local, `skipped` in CI). Run on 2026-12-26: 50 of 64 passed, 13 more once given the frames they need, and one fails as SameBoy does ("Step 10: the held-out run").
- [x] Every row of `tools/checks/line_budgets.toml` within its figure.

## Phase 17 — Four Player Adapter `[x]`

**Scope:** the DMG-07 on the link port, for two to four players, with four cores and the hub in one process (`docs/research/link-performance-notes.md`). Four DMG cores under phase 14's rule run at 4.3× to 5.7× real time each on the maintainer's machine, and a session needs 1×: the comfortable 10× is a target for one core running alone, which it passes (`docs/research/phase-17.md`, M1). One core did get slower in phase 15, so step 1 recovers that, with no change of behaviour (maintainer's decision, 2026-12-26).

The timing is measured on captures of a real adapter, which win where Pan Docs differs. Each console runs to the adapter's next pulse, since only the adapter drives the clock (maintainer's decisions, 2026-12-26; `docs/research/phase-17.md`, D3, D4). SameBoy does not emulate the adapter, so the captures take its place for the protocol, with GBE+, Shonumi's Dan Docs and gb-cycle read beside them (`AGENTS.md`, "Oracles and their role").

**Depends on phase 14:** the external clock and the far side's two calls in the core, the envelope's extra block, and the players' controls setting.

**Deliverables**
- Research dossier `docs/research/phase-17.md`, reviewed by the maintainer.
- Step 1: one core's speed, lost in phase 15, recovered with no change of behaviour.
- The library `src/dmg07/` with `include/gb/gb_dmg07.h`, in portable C with no allocation, and a strict row of 520 lines, with 200 more for its save state in a row of its own (D2, Q4, Q8).
- Bench: the replay of the captures, a synthetic ROM on one to four consoles, and Den of Snakes (D7).
- The state of a four-console session as a block of its own in the envelope, and the headless mode with four consoles (D8).
- The SDL3 player, after an addendum to the dossier that settles one window or several.

**Gate** (the evidence, criterion by criterion: `docs/research/phase-17.md`, "Closing review")
- [x] The four captures replayed: every byte equal but port 4's block, and each byte's time within one byte step.
- [x] A unit test for each rule of M5, M6 and D5 that turns red without it.
- [x] The synthetic ROM on one, two, three and four consoles, and with a console that leaves and one that comes back.
- [x] Den of Snakes plays a four-console game in which the four agree.
- [x] F-1 Race, Wave Race, Top Rank Tennis and F1 Pole Position play a four-console game (local, `skipped` in CI, checked on the maintainer's machine). F1 Pole Position reaches its race only with hack H2 (`docs/HACKS.md`), for a reason not known.
- [x] The state round trip of a four-console session, cut while a byte is in flight, with the same SHA-256 on every CI target. No earlier digest changes.
- [x] Speed on the maintainer's machine: four DMGs in a game above 3× real time each, three times what play needs.
- [x] Every test registered before this phase keeps its verdict, but a few of the joypad's, whose expectations the interrupt's filter moved (PR #361, a change of its own; maintainer's decision, 2026-12-27; `docs/research/phase-6.md`, D16).
- [x] The player's checklist passes on the maintainer's machine.
- [x] The dossier review is done, with O1 to O4 resolved or deferred: O2 resolved; O1, O3 and O4 deferred until a capture settles them.
- [x] **Held-out** tests run at the end: Faceball 2000, Yoshi's Cookie and Super R.C. Pro-Am play a four-console game (local, `skipped` in CI). Run on 2026-12-28: the last two passed, and Faceball 2000 showed that the adapter refused its request; it plays since the rule was corrected (PR #369), and is a gate test.
- [x] Every row of `tools/checks/line_budgets.toml` within its figure, but the SDL3 player, indicative: 8,433 lines of 7,500, its figure set to 9,000 (2026-12-28).

---

## How the line budgets were set

The history of the figures in `AGENTS.md`, anti-hack rule 7, moved here so that the rule keeps only what applies now.

The two rows replace a single row of 1,000 lines, which phase 7 closed at 833. At the start of phase 10, with their headers, `cart.c` has 404 lines and the largest mapper file, `mbc3_rtc.c`, 224: the MBC3's clock left `mbc3.c` when its header took it to 352 (D16; maintainer's decision, 2026-12-10). The core's rows (CPU to save states) are strict: exceeding one stops the work for a design review. The SDL3 frontend's row is indicative only: a player for day-to-day use grows with its options and menu, so exceeding it is reported when its phase closes and the maintainer sets the figure again. It was planned at 3,000 lines and set to 5,000 when phase 9 closed (maintainer's decision, 2026-12-09; `docs/research/phase-9.md`, "Closing review"), on a count of 4,674 taken at PR #128; the frontend had 5,045 lines when phase 9 closed (PR #144), and the figure was set to 6,500 when phase 11 started, for the save-state slots it adds (maintainer's decision, 2026-12-10; `docs/research/phase-11.md`); it had 6,680 at the closing of phase 13, which added the Super Game Boy's host, picture, border and controllers, and the figure was set to 7,000 (maintainer's decision, 2026-12-13; `docs/research/phase-13.md`, D36). Phase 14 took it to 7,210, and the maintainer chose to split the row by what the code is for before raising the figure: the headless mode, 921 lines of bench, and the linked pair, 179, each have a row of their own, indicative as the frontend's, and the player they leave has 6,138 lines against its 7,000 (maintainer's decisions, 2026-12-15; `docs/research/phase-14.md`, the addendum of D12). It was set to 7,500 when phase 15 closed, at 7,165 lines (maintainer's decision, 2026-12-23), and to 9,000 when phase 17 closed: the player had 7,225 lines when the phase began and 8,433 at its end, nearly all of them the Four Player Adapter's window, controls and slots (maintainer's decision, 2026-12-28; `docs/research/phase-17.md`).

The joypad's row was 250 from phase 6 (D14) and is 320 since 2026-12-27, when the interrupt's filter took the unit to 314 (maintainer's decision; `docs/research/phase-6.md`, D16).

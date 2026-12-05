# gb-c roadmap

Each phase has a scope, deliverables and a **gate**: objective criteria that must be met before the next phase starts. A phase is not closed because it "seems to work", but because it passes its gate.

States: `[ ]` pending · `[~]` in progress · `[x]` closed

> **Active phase: 6.** Work only happens in the active phase. The maintainer changes it when a gate is passed.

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

## Phase 6 — Joypad and STOP `[~]`

**Scope:** the DMG joypad behind `JOYP` (`$FF00`) and the `STOP` instruction in full. `JOYP` is a 2×4 matrix: bits 5–4 select the rows, bits 3–0 show the selected buttons, active low (Pan Docs, "Joypad Input"; GBCTR, "Port P1"). The joypad interrupt is a high-to-low edge on those four visible lines (Pan Docs, "INT $60"). `STOP` follows Pan Docs' chart ("Using the STOP Instruction"): a held, selected button changes its length and mode; otherwise it enters STOP mode, resets `DIV` and freezes the counter until a selected line goes low. This closes what phases 2 and 3 deferred: the branches with a button held, the wake-up, the `DIV` reset and the frozen counter (`docs/research/phase-2.md`, D7; `docs/research/phase-3.md`, closing review). DMG only: the CGB speed switch through `KEY1` is phase 17.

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
- [ ] Post-boot `JOYP`: gbmicrotest `poweron_joy_000` and docboy `boot/boot_regs_joypad`.
- [ ] docboy `joypad/interactive/*` except the two `*_release` tests (an interrupt on release needs switch bounce), and `joypad/interactive_visual/*`.
- [ ] docboy `STOP` branches: `cpu/interactive/stop_joypad{0,1}_interrupt{0,1}` and `cpu/interactive_visual/stop_immediate_exit`. `stop_immediate_exit_joypad_interrupt` needs an interrupt while its button stays held, which only switch bounce gives: it is registered `EXPECT timeout` (maintainer's decision, `docs/research/phase-6.md`, D10).
- [ ] docboy `DIV` and timer in `STOP`: `timers/interactive/stop_read_tima_round1`, `stop_read_tima_round2`, `stop_tima_falling_edge`.
- [ ] little-things-gb `tellinglys` matches `tellinglys-dmg.png` with the eight presses spread over the frame.
- [ ] Unit tests for the matrix (each row, both, none), the edge on a selection write, no interrupt from an unselected row, the selection switch delay, the four `STOP` branches, the `DIV` reset, the frozen counter and the wake-up, each citing its source.
- [ ] `tools/sameboy-compare` finds no divergence from the `0x0100` handoff (registers and `CY`) on the docboy `STOP` and timer tests above, with the same input script on both cores, and on Blargg `oam_bug/7-timing_effect` for 6,657,800 instructions, past the `JOYP` read that made phase 5 stop at 6,600,000 and before its first read of an APU register, `NR10` at entry 6,657,828; the 10,000,000 move to phase 8 (`docs/research/phase-6.md`, D8, amended).
- [ ] `tools/sameboy-compare frames` finds no differing frame on Alleyway in 4,000 frames from power-on, past its OAM corruption at frame 3,245; a local ROM, `skipped` in CI and checked on the maintainer's machine (maintainer's decision, `docs/research/phase-6.md`, D13).
- [ ] Dossier review done.
- [ ] **Held-out** tests run at the end: docboy `interrupts/joypad_interrupt_timing_manual_round1`, `_round2`, `_ei_round1`, `_ei_round2` and `dma/interactive/dma_stop_during_transfer_timing_round1`, `_round2`. Failures are analysed by mechanism; debugged tests become normal gate tests.
- [ ] Joypad (`src/core/joypad.c`) within its budget of 250 lines (`AGENTS.md`; maintainer's decision, `docs/research/phase-6.md`, D14).

---

## Later phases (detailed when reached)

One feature per phase, however small. Phases 5–22 were numbered on 2026-12-03 to keep whole numbers in order (old 4b → 5, 5 → 8, 6 → 7, 7 → 9, 8 → 17, 9 → 21, 10 → 22); the documents were updated to match.

- **Phase 7 — Mappers:** MBC2, MBC3 with RTC, MBC5 with rumble, MBC1M (`docs/research/phase-3.md`, D7); battery-backed RAM and RTC exposed to the frontend as a buffer in the standard `.sav` layout, defined in this phase: the raw cartridge RAM followed, for MBC3 with RTC, by the 48-byte RTC footer of BGB and VBA-M, as SameBoy writes it (`GB_save_battery_to_buffer()`, `Core/gb.c`); no other save format is read or converted; Mooneye `oam_dma/sources-GS` (`docs/research/phase-4.md`, D7). Open question carried from phase 4 (closing review): an OAM DMA from `$A0`-`$BF` with no cartridge RAM reads what SameBoy models as the external data bus's last value for a few clocks (open bus, `read_mbc_ram`, `Core/memory.c:430-433`, `806-818`), which gb-c does not model (`docs/research/phase-3.md`, D5); settled with a test when cartridge RAM is modelled per mapper.
- **Phase 8 — DMG APU**, with Blargg `oam_bug/7-timing_effect`'s `sameboy-compare` run back to 10,000,000 instructions, cut at 6,657,800 by its runaway read of `NR10` (`docs/research/phase-6.md`, D8), Mooneye `bits/unused_hwio-GS` and `boot_hwio-dmgABCmgb` (`docs/research/phase-4.md`, D7), Blargg `dmg_sound` (the twelve singles and the combined ROM; c-sp v7.0 verified it on a DMG-C, but on hardware it repeats forever, so the combined ROM's reference image is SameBoy's). The per-channel mute switch is not built here but in phase 9: this phase only keeps each channel's output a separate value up to the mix, the point where SameBoy masks a muted channel (`GB_set_channel_muted()`, `update_sample()`, `Core/apu.c`), so the switch can later mask it there without touching emulated state or timing (maintainer's decision, 2026-12-06; `docs/research/debug-layers.md`).
- **Phase 9 — SDL3 frontend** for day-to-day use, with rewind and fast forward, and the debug switches, core and UI together (maintainer's decision, 2026-12-06; `docs/research/debug-layers.md`): the BG, window and object layer switches (the debug-only window flag per FIFO load, the mask as a pixel leaves the FIFO and their public API) and a mute switch for each of the four audio channels, masking the channel at the output point phase 8 leaves, as SameBoy does (`GB_set_channel_muted()`, `Core/apu.c`). Neither changes emulated state or timing. Later phases add their own frontend parts (link sessions, printer output, camera input).
- **Phase 10 — Game Link:** the serial port with an external clock, and two `gb_core_t` instances linked through the public API with a bit-level endpoint (`docs/research/phase-3.md`, D3).
- **Phase 11 — Four Player Adapter (DMG-07)** on the link port, for two to four players.
- **Phase 12 — Game Boy Printer** on the link port.
- **Phase 13 — Game Boy Camera:** the Pocket Camera cartridge and its sensor, with the image supplied by the frontend.
- **Phase 14 — Save states:** the whole core state serialised byte by byte, independent of endianness and data model.
- **Phase 15 — Game Boy Pocket (MGB):** the MGB model and its boot ROM.
- **Phase 16 — SGB and SGB2:** the SGB CPU models, their clocks and boot ROMs, command packets over `P1`, the ICD interface tested with a fake host, and the SNES side in HLE (borders, palettes, `ATTR_*`, `MLT_REQ` multiplayer) as SameBoy does (`Core/sgb.c`).
- **Phase 17 — CGB:** double speed, HDMA, palettes, VRAM and WRAM banks, high-speed serial (`SC` bit 1), and the CGB APU differences (wave RAM access, length counters at power-off, `PCM12`/`PCM34`, the frame sequencer in double speed), with Blargg `cgb_sound` (the twelve singles and the combined ROM) and `interrupt_time`, both CGB-only: `interrupt_time` fails on a DMG-C by design (c-sp v7.0, `blargg/game-boy-test-roms-howto.md`).
- **Phase 18 — AGB:** the Game Boy Advance in GB/CGB mode and its boot ROM.
- **Phase 19 — CGB infrared port** (`RP`), with CGB-to-CGB sessions and IR peripherals such as Pokémon Pikachu 2 GS and the Mystery Gift sender.
- **Phase 20 — Uncommon mappers:** MBC30, MBC6 (flash), MBC7 (EEPROM and accelerometer), MMM01, M161, HuC1 and HuC3 (infrared and RTC); after CGB and infrared because MBC7 cartridges are CGB-only and HuC1/HuC3 carry an IR port.
- **Phase 21 — Integrations:** libretro core and bsnes plugin in `NO_SFC` mode for SGB and SGB2 via LLE.
- **Phase 22 — Homebrew:** 3DS, Switch, Wii U; performance measurement and compile-time configurable precision.

Each will be detailed with scope, deliverables and gate **only once the previous one is closed**.

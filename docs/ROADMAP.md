# gb-c roadmap

Each phase has a scope, deliverables and a **gate**: objective criteria that must be met before the next phase starts. A phase is not closed because it "seems to work", but because it passes its gate.

States: `[ ]` pending · `[~]` in progress · `[x]` closed

> **Active phase: 0.** Work only happens in the active phase. The maintainer changes it when a gate is passed.

Every phase follows the cycle in `AGENTS.md`: research dossier → development → dossier review → held-out run.

---

## Phase 0 — Foundations without emulation `[~]`

**Scope:** repository, build, CI and API contract. Not a single line of emulation.

**Deliverables**
- Build in strict C17 without GNU extensions (`-std=c17 -Wall -Wextra -pedantic -Werror`; the code must also compile with `-std=c11`), with development profiles using UBSan and ASan.
- CI on at least three targets: Linux x86-64, macOS ARM64 and a **big-endian** architecture (PowerPC or s390x under QEMU). CI builds with both `-std=c17` and `-std=c11`.
- Public header `include/gb/gb.h` defining the contract:
  - `gb_core_t` opaque or of known size; the frontend allocates the memory.
  - Lifecycle: required size, init, reset, ROM and boot ROM loading.
  - Execution: `gb_run_frame` / `gb_step`.
  - Outputs: framebuffer, audio and serial output through callbacks or buffers.
  - ICD callbacks reserved (pixel, hreset, vreset) even if empty, plus a "no self-sync" mode for the bsnes plugin.
- `AGENTS.md`, `CLAUDE.md` and `docs/PROJECT_INSTRUCTIONS.md` with the project rules (done at bootstrap).

**Gate**
- [ ] Builds warning-free on the three CI targets, including the big-endian one, with both C17 and C11.
- [ ] The API has been reviewed and approved by the maintainer.
- [ ] A sample empty test passes in CI with UBSan and ASan.

---

## Phase 1 — The test bench before the emulator `[ ]`

**Scope:** tools to measure the emulator before it exists. Design decisions D1–D6 are closed in `docs/phase1-test-bench.md`.

**Deliverables**
- `gbc-run`: minimal C binary that runs one ROM with a given model, budget, stop condition and detector, and prints the verdict (`pass`, `fail`, `timeout`, `hang`, `skipped`).
- Four detectors: `serial`, `mooneye-registers`, `framebuffer` (exact, compared once at the stop point) and `memory-byte`.
- Python orchestrator (stdlib only): reads TOML test lists, runs `gbc-run`, stores results and reports regressions against the previous run.
- ROM manifest with pinned sources and SHA-256 per file (seeded from gb-cycle's source data) plus a fetch script; local-asset support for boot ROMs, commercial ROMs and demos.
- `tools/sameboy-trace` against a pinned SameBoy commit, emitting gameboy-doctor traces with `CY`; capture of SameBoy's post-boot state at `0x0100` with the official boot ROM.
- Trace diff tool: stops at the first divergence and shows the previous 20 lines.
- Inventory of held-out tests per phase (exact SameSuite folders for phase 3).

**Gate**
- [ ] `gbc-run` correctly reports `fail`/`timeout` for an empty core on every detector, and `skipped` when a local asset is missing.
- [ ] The fetch script reproduces the manifest and rejects a file with a wrong SHA-256.
- [ ] The trace diff tool reports the first divergence between two traces.
- [ ] SameBoy post-boot state at `0x0100` captured and committed for DMG.
- [ ] Held-out inventory documented in `docs/phase1-test-bench.md`.

---

## Phase 2 — SM83 CPU in isolation `[ ]`

**Scope:** the CPU only, on a fake flat memory that records every access.

**Deliverables**
- All 256 base instructions and the 256 `CB`-prefixed ones.
- Interrupts, `HALT` (including the HALT bug), delayed `EI`, `DI`, minimal `STOP`.
- Every memory access is an observable M-cycle.

**Gate**
- [ ] 100% of the SM83 SingleStepTests, **including per-cycle bus activity**.
- [ ] CPU within its line budget.

---

## Phase 3 — Bus, memory map, timer and interrupts `[ ]`

**Scope:** the CPU connected to a minimal DMG system, without a real PPU.

**Deliverables**
- DMG memory map, ROM without mapper and MBC1.
- Basic I/O registers, `IF`/`IE`.
- Timer modelled on the edges of the internal counter (16-bit `DIV`), including the `TIMA` reload delay.
- Serial output sufficient for Blargg's tests.

**Gate**
- [ ] Blargg: `cpu_instrs`, `instr_timing`, `mem_timing`, `mem_timing-2`.
- [ ] Mooneye: `acceptance/timer/*` and the CPU `acceptance/` tests that do not depend on the PPU.
- [ ] Traces match SameBoy from the `0x0100` handoff (registers and `CY`) on Blargg `cpu_instrs`, using the captured post-boot state.
- [ ] Dossier review done.
- [ ] **Held-out set** run at the end: SameSuite folders for DMG interrupts and timer (inventory in `docs/phase1-test-bench.md`).

---

## Phase 4 — DMG PPU with Pixel FIFO `[ ]`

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
- [ ] Trace of the official DMG boot ROM from `0x0000` matches SameBoy (registers and `CY`).
- [ ] Dossier review done.
- [ ] **Held-out set** run at the end: failures are analysed by mechanism, not patched; debugged tests are burned.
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

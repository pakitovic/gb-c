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

**Scope:** tools to measure the emulator before it exists.

**Deliverables**
- Headless runner: loads a ROM, runs N cycles or frames and compares serial output, framebuffer hash or final registers.
- Test-list format with expected state and a **held-out** flag.
- Differential traces against SameBoy: registers and cycle for each instruction, in a line-by-line comparable format.
- Definition of the **held-out set** (initial proposal: Mealybug Tearoom and SameSuite).

**Gate**
- [ ] The runner correctly detects an empty core that fails everything.
- [ ] The trace tool compares two traces and reports the first divergence.
- [ ] Held-out set defined and documented.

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

---

## Phase 4 — DMG PPU with Pixel FIFO `[ ]`

**Scope:** DMG PPU modelled as a state machine with fetcher and FIFOs, advanced in blocks.

**Deliverables**
- Modes 0, 1, 2 and 3; variable-length mode 3 (SCX, window, sprites).
- OAM and VRAM locking, STAT interrupts.
- OAM DMA.

**Gate**
- [ ] dmg-acid2.
- [ ] Mooneye `acceptance/ppu/*`.
- [ ] Reference demos with no visible differences against SameBoy.
- [ ] **Held-out set** run at the end: failures are analysed by mechanism, not patched.
- [ ] PPU within its line budget.

---

## Later phases (detailed when reached)

- **Phase 5 — DMG APU.**
- **Phase 6 — Mappers** (MBC2, MBC3 with RTC, MBC5…).
- **Phase 7 — SDL3 frontend** for day-to-day use.
- **Phase 8 — CGB:** double speed, HDMA, palettes, VRAM and WRAM banks.
- **Phase 9 — Integrations:** libretro core and bsnes plugin in `NO_SFC` mode for SGB via LLE.
- **Phase 10 — Homebrew:** 3DS, Switch, Wii U; performance measurement and compile-time configurable precision.

Each will be detailed with scope, deliverables and gate **only once the previous one is closed**.

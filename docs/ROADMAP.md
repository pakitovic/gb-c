# gb-c roadmap

Each phase has a scope, deliverables and a **gate**: objective criteria that must be met before the next phase starts. A phase is not closed because it "seems to work", but because it passes its gate.

States: `[ ]` pending · `[~]` in progress · `[x]` closed

> **Active phase: 0.** Work only happens in the active phase. The maintainer changes it when a gate is passed.

---

## Phase 0 — Foundations without emulation `[~]`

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
  - ICD callbacks reserved (pixel, hreset, vreset) even if empty, plus a "no self-sync" mode for the bsnes plugin.
- `AGENTS.md`, `CLAUDE.md` and `docs/PROJECT_INSTRUCTIONS.md` with the project rules (done at bootstrap).

**Gate**
- [ ] Builds warning-free on every CI target listed above, with both C17 and C11.
- [ ] The byte-order and data-model canaries pass on every CI target.
- [ ] The API has been reviewed and approved by the maintainer.
- [ ] A sample empty test passes in CI with UBSan and ASan on every target whose toolchain provides them (see the table).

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

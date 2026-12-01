# Phase 1 — Test bench design

Decisions taken before writing any test-bench code. Each one is closed; changing it requires a new entry in this document explaining why.

## D1. Verdict detectors

Each test declares exactly one detector. The runner never guesses a test's type.

| Detector | Used by | Pass condition |
|---|---|---|
| `serial` | Blargg | Serial output ends with `Passed` (`Failed` is a fail) |
| `mooneye-registers` | Mooneye, SameSuite, AGE ROM-only | On `LD B,B` (`0x40`): B=3, C=5, D=8, E=13, H=21, L=34 |
| `framebuffer` | dmg-acid2, Mealybug, AGE `m3-*`, demos | Framebuffer equals the reference image, pixel by pixel |
| `memory-byte` | docboy test suite | Byte at a declared address equals the pass value (docboy: `0xFFF0` = 1 pass, 2 fail) |

- Reference **images** are stored, not hashes, so a failure can produce a visual diff showing which pixels differ.
- Reference images come only from the **upstream suite** or from a **SameBoy capture with its origin recorded**. Never from gb-c itself.
- No tolerance-based comparisons. A framebuffer either matches exactly or it does not.

## D2. Stop conditions and verdicts

Stopping and judging are separate concerns.

**Stop conditions** (first one wins):
1. **Mandatory cycle budget** per test, in emulated time (frames or cycles), never wall-clock time.
2. **`LD B,B`** (`0x40`) as the "done" signal (Mooneye, SameSuite, AGE, dmg-acid2, Mealybug).
3. **Final serial text** (`Passed` / `Failed`) for Blargg.
4. **A fixed, documented frame** for demos and commercial ROMs.

The framebuffer is compared **once**, at the stop point. Polling until the image matches (`until-match`) is forbidden: a transient match would produce a false pass.

**Verdicts:**

| Verdict | Meaning |
|---|---|
| `pass` | The detector confirms the expected result |
| `fail` | The detector sees a wrong result (including `LD B,B` with wrong registers) |
| `timeout` | The budget ran out without a stop signal |
| `hang` | The CPU locked up (e.g. illegal opcodes `0xD3`, `0xDB`…) |
| `skipped` | A required local asset (ROM or boot ROM) is missing. Never counts as a pass |

CI adds a wall-clock watchdog (e.g. 60 s per test) only as a safety net against emulator infinite loops, never as a verdict source.

## D3. Test ROM sources

ROMs are never committed. They are fetched reproducibly from a versioned manifest.

| Origin | Examples | Handling |
|---|---|---|
| Free test suites | Blargg, Mooneye, dmg-acid2, Mealybug, SameSuite, AGE… | Fetch script, pinned version, SHA-256 per file |
| CPU JSON tests (phase 2) | SingleStepTests SM83 | Fetch script, pinned commit |
| Commercial ROMs, demos, boot ROMs | Prehistorik Man, Pinball Fantasies, official boot ROMs | **Never downloaded.** Provided locally via an environment variable (e.g. `GBC_LOCAL_ROMS`), verified by SHA-256 |

- The initial manifest reuses the **data** (URLs, paths, SHA-256) from gb-cycle's `crates/gb-test-runner/data/*/sources.report.toml`: c-sp `game-boy-test-roms` v7.0 plus a few upstream sources. Only data is reused, never runner logic.
- Official boot ROM hashes are reused from gb-cycle's `sources.boot-rom.toml`, **for verification only**. Its download path (Internet Archive) is not reused.

## D4. Runner architecture and test-list format

Two pieces:
- **`gbc-run`**: a minimal C binary. Takes ROM, model, budget, stop condition and detector as arguments; prints the verdict. No dependencies.
- **Orchestrator in Python** (stdlib `tomllib`, Python ≥ 3.11): reads manifests, fetches and verifies ROMs, runs `gbc-run`, writes reports. Development tooling only, never part of the core.

Test-list format (TOML):

```toml
[[case]]
id            = "mooneye-acceptance-di-timing-gs"
rom           = "mooneye/acceptance/di_timing-GS.gb"
model         = "dmg"
detector      = "mooneye-registers"   # serial | mooneye-registers | framebuffer | memory-byte
stop          = "ld-b-b"              # ld-b-b | serial-final | frame
budget_frames = 600
held_out      = false
```

- **No expected failures in the manifest.** Every case is expected to pass.
- Each run stores its results; the report compares against the previous run and flags **regressions** explicitly.

## D5. Traces

- **Format:** gameboy-doctor line plus a cycle field, one line per instruction, sampled right before it executes:

  ```
  A:01 F:B0 B:00 C:13 D:00 E:D8 H:01 L:4D SP:FFFE PC:0100 PCMEM:00,C3,13,02 CY:0
  ```

  `CY` counts T-cycles since the trace start. The format is versioned; later phases may append fields (e.g. `LY`, `STAT` in phase 4).
- **Reference generator:** `tools/sameboy-trace`, a small program linked against SameBoy at a **pinned commit**, using `GB_set_execution_callback()` and `GB_get_registers()`. It lives outside the core, so it may build with `gnu11` (documented exception in `AGENTS.md`). Traces are generated on demand and cached, never committed.
- **Boot ROMs:** both SameBoy and gb-c use the **official Nintendo boot ROMs**, local only, verified by SHA-256.
  - **Phases 2–3** (no PPU, so the boot ROM cannot run on gb-c: it waits on `LY`): SameBoy runs the official boot ROM, its exact state at the `0x0100` handoff is captured (registers, I/O and the internal `DIV` counter), and gb-c starts from that state.
  - **From phase 4:** gb-c runs the boot ROM itself and traces start at `0x0000`.
  - **CI:** uses the captured post-boot state (a few register and I/O values, not firmware, so it can be committed). Cases that need a boot ROM report `skipped`.
- **Divergence report:** streaming comparison, stop at the **first divergence**, show the previous 20 lines and highlight the differing field.

## D6. Held-out tests and the phase cycle

**Held-out tests per phase**, chosen before writing code:

| Phase | Gate (run during development) | Held-out (run only when closing) |
|---|---|---|
| 2 — CPU | SingleStepTests SM83 | None: SingleStepTests is exhaustive per instruction |
| 3 — Bus, timer, interrupts | Blargg + Mooneye timer and CPU | SameSuite folders for DMG interrupts and timer (exact inventory done in phase 1) |
| 4 — DMG PPU | Development ladder (see `docs/ROADMAP.md`) | Mealybug Tearoom (DMG), AGE `m3-*`, local demos compared against SameBoy |

**Burned tests:** if a held-out test fails when closing a phase and is debugged by looking at it, it stops being held-out. It moves to the normal list and the change is recorded here. If an unseen equivalent exists, it takes its place.

**Phase cycle** (applies to every phase, see `AGENTS.md`):
1. Research dossier before starting.
2. Development against the gate.
3. Dossier review against the implementation.
4. Held-out run.

## Decision log

| Date | Change |
|---|---|
| 2026-12-01 | D1–D6 closed. |

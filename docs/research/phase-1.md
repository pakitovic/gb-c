# Phase 1 research dossier — test bench

This is the phase 1 dossier required by the phase cycle in `AGENTS.md`. It
was first written as `docs/phase1-test-bench.md` and moved here so every
phase keeps its dossier under `docs/research/`. Its design was refined with
the maintainer on 2026-12-02 (see the decision log).

Phase 1 emulates nothing, but it depends on hardware facts: the post-boot
state, the result protocols of the test suites, the SM83 bus activity
recorded by SingleStepTests and the SM83 instruction boundary used by traces.
Each one is cited where it is used.

## Three layers of evidence

A phase is "ok" when its gate passes. A gate is built from three layers:

| Layer | What it checks | Tool |
|---|---|---|
| Unit tests | One component in isolation, no ROMs (a detector, the timer counter, the CPU on a fake memory) | C tests under `tests/`, run by CTest |
| System tests | The whole core against an oracle: SameBoy, instruction by instruction, and the post-boot state | `tools/sameboy-compare` (D5) |
| ROM tests | A closed list of public test ROMs per phase that must report `pass` | `gbc-run` (D1–D4), run by CTest |

SingleStepTests SM83 sits between the first two layers: per-instruction CPU
cases from JSON files, run by their own runner (D6).

Everything is orchestrated by CTest. There is no separate orchestrator and no
regression report: the gate is "everything green", so a regression is simply
a red test.

## D1. Verdict detectors

Each ROM test declares exactly one detector. `gbc-run` never guesses a test's type.

| Detector | Used by | Pass condition |
|---|---|---|
| `serial` | Blargg `cpu_instrs`, `instr_timing`, `mem_timing` | Serial output ends with `Passed` (`Failed` is a fail) |
| `mooneye-registers` | Mooneye, SameSuite, AGE ROM-only | On `LD B,B` (`0x40`): B=3, C=5, D=8, E=13, H=21, L=34 |
| `framebuffer` | dmg-acid2, Mealybug, AGE `m3-*`, demos | Framebuffer equals the reference image, shade by shade |
| `memory-byte` | Blargg `mem_timing-2`, `oam_bug`; docboy test suite | The result byte at a declared address equals the pass value, and the optional signature is present |

- **`memory-byte` parameters.** One mechanism covers every suite that reports through a result byte in memory:
  - `address`: the result byte.
  - `pass`: the value meaning pass.
  - `running` (optional): the value meaning the test has not finished.
  - `fail` (optional): the values meaning fail. When omitted, any value other than `pass` and `running` is a fail.
  - `signature` (optional): an address and a byte sequence that must be present before the result byte is trusted, so uninitialised RAM can never produce a pass.

  Blargg's newer tests (`mem_timing-2`, `oam_bug`) report only this way: `$A001-$A003` hold the signature `$DE,$B0,$61`, `$A000` holds `$80` while running and the result code when done, `$00` being pass (Blargg, `mem_timing-2/readme.txt` and `oam_bug/readme.txt`, "Output to memory"). They need cartridge RAM at `$A000`. The docboy test suite (`0xFFF0`: 1 pass, 2 fail) and gbmicrotest (`0xFF82`: 1 pass, `0xFF` fail) values come from gb-cycle's data and must be confirmed against their upstream sources before use.
- **Framebuffer references.** Reference images come only from the **upstream suite** or from a **SameBoy capture with its origin recorded**, never from gb-c itself. Images are stored, not hashes, so a failure can produce a visual diff.
- **Pixel content is compared exactly.** The core outputs shade indices 0–3 (`gb_pixel`, DMG), and a framebuffer either equals the reference shade by shade or it does not.
- **Colour tolerance lives in the reference conversion, not in the comparison.** Upstream references are RGB PNGs, each suite with its own palette. Each suite declares the four colours of its references (shade 0 to 3). `gbc-run` decodes the PNG with a small decoder embedded under `tools/` (e.g. `stb_image`, never in the core), converts each pixel to grayscale and maps it to the declared shade whose grayscale value is nearest, provided the distance is at most 50 out of 255; a pixel with no shade that close is a configuration error, never a `fail`.
  - The threshold is GBEmulatorShootout's: `util.py`, `compareImage`, converts both images to grayscale and accepts a pixel difference of up to 50. On DMG the four shades are about 85 grayscale levels apart, so that threshold absorbs palette differences between screenshots but can never accept a pixel of the wrong shade. Mapping references with it is equivalent to the shootout's criterion, and its PNGs can be used as they are.
  - gb-cycle needed a pixel tolerance in only 2 of its 1,186 framebuffer oracles (`oam_bug`, whose reference is a shootout screenshot, and `cgb-acid2`, a CGB colour-correction case): tolerance is a colour problem, not a content problem.
  - SameBoy captures set a known palette with `GB_set_palette`, so their conversion is exact.
  - The visual diff is drawn with the declared palette.
- **Shootout score, informative only.** `gbc-run` may also report each framebuffer case under the shootout's literal criterion (grayscale, difference ≤ 50) so the maintainer can track the shootout score. It never decides a gate.

## D2. Stop conditions and verdicts

Stopping and judging are separate concerns.

**Stop conditions** (first one wins):
1. **Mandatory cycle budget** per test, in emulated time (frames or cycles), never wall-clock time.
2. **`LD B,B`** (`0x40`) as the "done" signal (Mooneye, SameSuite, AGE, dmg-acid2, Mealybug).
3. **Final serial text** (`Passed` / `Failed`) for Blargg's serial tests.
4. **Memory result** (`memory-result`): the `memory-byte` signature is present and the result byte holds a value other than `running`. The test declares that it has finished, whatever its outcome.
5. **A fixed, documented frame** for demos and commercial ROMs.

The framebuffer is compared **once**, at the stop point. Polling until the image matches (`until-match`) is forbidden: a transient match would produce a false pass. GBEmulatorShootout polls because it drives emulators as black boxes and cannot know when a test ends; `gbc-run` always knows, so a shootout test's `runtime` becomes a frame budget. `memory-result` is not polling for a match: it stops when the test announces completion, with a pass or a fail value, so it carries no bias towards pass. (gb-cycle judged `mem_timing-2` and `oam_bug` with `until-match` and a grayscale tolerance; that is exactly what D1 and D2 rule out.)

**Verdicts:**

| Verdict | Meaning |
|---|---|
| `pass` | The detector confirms the expected result |
| `fail` | The detector sees a wrong result (including `LD B,B` with wrong registers) |
| `timeout` | The budget ran out without a stop signal |
| `hang` | The CPU locked up on an illegal opcode (`$D3 $DB $DD $E3 $E4 $EB $EC $ED $F4 $FC $FD`, Pan Docs, "CPU Instruction Set"), observed through the `instruction` callback |
| `skipped` | A required asset (ROM or boot ROM) is missing or its source is unreachable. Never counts as a pass |

CTest's per-test timeout is only a safety net against emulator infinite loops, never a verdict source.

## D3. Test sources

ROMs are never committed. CMake downloads and verifies them with `file(DOWNLOAD ... EXPECTED_HASH SHA256=...)`, locally and in CI, into the build tree.

| Origin | Examples | Handling |
|---|---|---|
| Free test suites | Blargg, Mooneye, dmg-acid2, Mealybug, SameSuite, AGE… | Downloaded, pinned version, SHA-256 per file |
| CPU JSON tests | SingleStepTests SM83 | Downloaded, pinned commit, SHA-256 per file |
| Official boot ROMs | `dmg_boot.bin` (later `mgb`, `sgb`, `cgb`…) | Downloaded from the pinned gbdev source, SHA-256 per file. **Never committed.** If the source is unreachable, cases that need them report `skipped` |
| Commercial ROMs, demos | Prehistorik Man, Pinball Fantasies | **Never downloaded.** Provided locally via a CMake cache variable or environment variable (e.g. `GBC_LOCAL_ROMS`), verified by SHA-256 |

- The source list reuses the **data** (URLs, paths, SHA-256) from gb-cycle's `crates/gb-test-runner/data/*/sources.report.toml`: c-sp `game-boy-test-roms` v7.0 plus a few upstream sources. It is converted once into CMake; only data is reused, never runner logic.
- Official boot ROMs come from `https://gbdev.gg8.se/files/roms/bootroms/`, the same source GBEmulatorShootout downloads them from (`emulators/sameboy.py`). The pinned Internet Archive snapshot of that directory used by gb-cycle's `sources.boot-rom.toml` is the fallback mirror, and its SHA-256 values are the verification hashes (e.g. `dmg_boot.bin`: `cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7`).

## D4. `gbc-run` and test lists

- **`gbc-run`**: a minimal C binary under `tools/`. Takes ROM, model, budget, stop condition and detector as arguments, prints the verdict and exits with a code CTest understands (`skipped` uses CTest's `SKIP_RETURN_CODE`).
- **Test lists** are CMake files, one per suite (`tests/roms/<suite>.cmake`), with one call per test:

  ```cmake
  gbc_rom_source(mooneye
      URL https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip
      SHA256 <sha256>)

  gbc_rom_test(mooneye-acceptance-di-timing-gs
      ROM mooneye/acceptance/di_timing-GS.gb
      DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
      LABELS phase3 gate)

  gbc_rom_test(blargg-mem-timing-2
      ROM blargg/mem_timing-2/mem_timing.gb
      DETECTOR memory-byte STOP memory-result BUDGET_FRAMES 1200
      MEMORY ADDRESS 0xA000 PASS 0x00 RUNNING 0x80 SIGNATURE 0xA001 0xDE 0xB0 0x61
      LABELS phase3 gate)
  ```

- Labels select what runs: `ctest -L phase3`, `ctest -L gate`. Held-out tests carry a `held-out` label (D7).
- **No expected failures.** Every listed test is expected to pass once its phase is done; tests of later phases are simply not selected yet.

## D5. Comparison with SameBoy

- **`tools/sameboy-compare`** links SameBoy (pinned commit) and gb-c in one process. It runs one instruction on each, compares their state in memory and stops at the **first divergence**, printing the previous 20 instructions of both sides and highlighting the differing field. No trace files are written or cached: a full `cpu_instrs` trace is several gigabytes of text. It lives under `tools/`, so it may build with `gnu11` (exception in `AGENTS.md`). This is not lockstep in the sense `AGENTS.md` forbids, which is about how the core advances its own components.
- **Display format:** gameboy-doctor line plus a cycle field:

  ```
  A:01 F:B0 B:00 C:13 D:00 E:D8 H:01 L:4D SP:FFFE PC:0100 PCMEM:00,C3,13,02 CY:0
  ```

  The format is versioned; later phases may append fields (e.g. `LY`, `STAT` in phase 4).
- **When a state is sampled.** `CY` counts the T-cycles completed since the start **at the end of the opcode fetch M-cycle**, and `PC` is the address of the fetched opcode. This is the point where SameBoy calls its execution callback (`Core/sm83_cpu.c`: `opcode = cycle_read(gb, gb->pc++)`, then `execution_callback(gb, gb->pc - 1, opcode)`), and the point where gb-c's `instruction` callback fires (`include/gb/gb.h`). It is also a clean hardware boundary: on the SM83 the opcode fetch overlaps the last M-cycle of the previous instruction (GBCTR), so once it ends the opcode is latched and every effect of the previous instruction is committed.
- **What is compared** (aligned with SameBoy, which calls the callback only in the "run mode" branch of `GB_cpu_run`): one state per opcode actually fetched and executed. Cycles that execute no opcode appear only as a jump in `CY` at the next one:
  - **Interrupt dispatch** has no entry of its own, although it is a real boundary: the CPU reads the byte at `PC`, discards it and undoes the `PC` increment, spends an internal cycle, pushes `PC` and jumps to the vector, 5 M-cycles in all (GBCTR, interrupt dispatch). The next entry shows `PC` at the vector and `CY` 20 T-cycles later, so a dispatch one M-cycle early or late still stops the comparison.
  - **While halted** the CPU fetches nothing, so there are no entries, only a gap in `CY` until it wakes.
  - **HALT bug:** `PC` fails to increment after the fetch, so the same byte is fetched twice and appears in two consecutive entries with the same `PC` (Pan Docs, "halt bug").
- **Boot ROMs.** Both sides use the official boot ROM (D3), locally and in CI.
  - **Phases 2–3** (no PPU on gb-c, so its boot ROM cannot run: it waits on `LY`): SameBoy runs the boot ROM up to the `0x0100` handoff and the comparison starts there.
  - **From phase 4:** gb-c runs the boot ROM itself and the comparison starts at `0x0000`.
- **Post-boot state.** `sameboy-compare` also dumps SameBoy's state at `0x0100` (registers, I/O and the internal `DIV` counter). It is committed as a text file and is an **oracle, not an input**: `gb.h` has no call to inject state, so `gb_reset()` without a boot ROM starts at `0x0100` in a post-boot state the core produces itself, and that state is checked against the dump. The state depends on the cartridge: on DMG the boot ROM leaves H and C clear when the header checksum (`$014D`) is `$00` and set otherwise (Pan Docs, "Power Up Sequence", DMG register table and its footnote). The core derives F from the loaded ROM's header the way the boot ROM does, and the dump covers a ROM of each kind.

## D6. SingleStepTests runner

The phase 2 gate is "100% of SingleStepTests SM83, including per-cycle bus activity". Its runner is built in phase 1 so phase 2 starts with its measuring stick ready.

- **Input:** JSON files, one per opcode, each case holding an initial state, a final state and the bus activity of every cycle (SingleStepTests `sm83` README). Downloaded as in D3.
- **Runner:** C, under `tests/sst/`, with a small JSON parser embedded under `tests/` that does not allocate (e.g. `jsmn`, never in the core). For each case it loads the initial state into the CPU over a fake flat memory, runs one instruction and compares registers, memory and the cycle-by-cycle bus log.
- **Contract fixed in phase 1:** how the CPU is driven over a fake memory that records every access (address, data, read/write per M-cycle). It is an interface, not emulation; the CPU itself is phase 2.
- **CTest:** one test per opcode file, label `phase2`.

## D7. Held-out tests

Held-out tests are a **discipline, not a mechanism**. Each phase names, in this dossier, a few tests that are not debugged while the phase is developed and are run when closing it. If a phase was built by fixing its gate tests one by one, the held-out run is the check that the fixes were mechanisms and not patches for those tests: a pass is a good sign, a failure is a warning raised before the phase closes.

- No tooling enforces it: they are ordinary CTest tests with a `held-out` label, runnable at any time, and reading their source code is not forbidden. The rule is only not to tune the emulator against them before closing.
- A held-out test that fails at closing and is then debugged becomes a normal gate test, recorded in the decision log. If an untouched equivalent exists, it takes its place.

| Phase | Held-out |
|---|---|
| 2 — CPU | None: SingleStepTests is exhaustive per instruction |
| 3 — Bus, timer, interrupts | SameSuite folders for DMG interrupts and timer (exact inventory to be written here during phase 1) |
| 4 — DMG PPU | Mealybug Tearoom (DMG), AGE `m3-*`, local demos compared against SameBoy |

## Open questions

- **CGB colour (phase 8).** CGB pixels are raw 15-bit colours, and references come from colour-corrected screenshots; a real colour tolerance may be needed there. Decided in the phase 8 dossier.
- **SameBoy cycle counter.** How `tools/sameboy-compare` reads SameBoy's cycle count (no public API) for `CY` (D5). Settled when the tool is built.
- **docboy and gbmicrotest result bytes** (D1): confirm against their upstream sources.

## Decision log

| Date | Change |
|---|---|
| 2026-12-01 | D1–D6 closed (first sketch, written as `docs/phase1-test-bench.md`). |
| 2026-12-02 | Moved to `docs/research/phase-1.md`. |
| 2026-12-02 | D1, D2: `memory-byte` gains `running`, `fail` and `signature`, plus the `memory-result` stop condition, to judge Blargg's `$A000` protocol (`mem_timing-2`, `oam_bug`). |
| 2026-12-02 | D5: the post-boot state is an oracle for the state the core produces, not an input, and it depends on the header checksum (F flags). |
| 2026-12-02 | D5: `CY` is sampled at the end of the opcode fetch M-cycle; one entry per fetched opcode; interrupt dispatch and HALT appear only through `CY`. Aligned with SameBoy. |
| 2026-12-02 | D3: official boot ROMs are downloaded from the pinned gbdev source locally and in CI (never committed), as GBEmulatorShootout does; `AGENTS.md` rule 10 changed accordingly. Commercial ROMs and demos stay local. |
| 2026-12-02 | Phase 1 gate: every detector must also be shown to yield `pass` on synthetic inputs. |
| 2026-12-02 | D1: exact comparison on shade indices; references mapped from RGB to shades with GBEmulatorShootout's grayscale threshold (≤ 50); shootout score as information only. |
| 2026-12-02 | Design refined from the base with the maintainer: three layers of evidence; CTest orchestrates and CMake downloads (no Python orchestrator, no regression report, test lists in CMake instead of TOML); `tools/sameboy-compare` replaces trace files and the trace diff tool; SingleStepTests runner added to phase 1 (D6); held-out tests become a discipline without tooling (D7). |

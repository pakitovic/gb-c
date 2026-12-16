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
| ROM tests | A closed list of public test ROMs per phase that must report `pass` | `gb-romtest` (D1–D4), run by CTest |

SingleStepTests SM83 sits between the first two layers: per-instruction CPU
cases from JSON files, run by their own runner (D6).

Everything is orchestrated by CTest. There is no separate orchestrator and no
regression report: the gate is "everything green", so a regression is simply
a red test.

## D1. Verdict detectors

Each ROM test declares exactly one detector. `gb-romtest` never guesses a test's type.

| Detector | Used by | Pass condition |
|---|---|---|
| `serial` | Blargg `cpu_instrs`, `instr_timing`, `mem_timing` | Serial output contains `Passed` and not `Failed` |
| `mooneye-registers` | Mooneye, SameSuite, AGE ROM-only | On `LD B,B` (`0x40`): B=3, C=5, D=8, E=13, H=21, L=34 |
| `framebuffer` | dmg-acid2, Mealybug, AGE `m3-*`, demos | Framebuffer equals the reference image, shade by shade |
| `memory-byte` | Blargg `mem_timing-2`, `oam_bug`; docboy test suite | The result byte at a declared address equals the pass value, and the optional signature is present |

- **`memory-byte` parameters.** One mechanism covers every suite that reports through a result byte in memory:
  - `address`: the result byte.
  - `pass`: the value meaning pass.
  - `running` (optional): the value meaning the test has not finished.
  - `fail` (optional): the values meaning fail. When omitted, any value other than `pass` and `running` is a fail.
  - `signature` (optional): an address and a byte sequence that must be present before the result byte is trusted, so uninitialised RAM can never produce a pass.

  Blargg's newer tests (`mem_timing-2`, `oam_bug`) report only this way: `$A001-$A003` hold the signature `$DE,$B0,$61`, `$A000` holds `$80` while running and the result code when done, `$00` being pass (Blargg, `mem_timing-2/readme.txt` and `oam_bug/readme.txt`, "Output to memory"). They need cartridge RAM at `$A000`. gbmicrotest writes `$01` (pass) or `$FF` (fail) to `$FF82` (confirmed upstream: `aappleby/GBMicrotest`, `tests/macros.inc`, `test_end2`, commit `463eb6b`). The docboy test suite value (`0xFFF0`: 1 pass, 2 fail) comes from gb-cycle's data and must be confirmed against its upstream source before use.
- **Framebuffer references.** Reference images come only from the **upstream suite** or from a **SameBoy capture with its origin recorded**, never from gb-c itself. Images are stored, not hashes, so a failure can produce a visual diff.
- **Pixel content is compared exactly.** The core outputs shade indices 0–3 (`gb_pixel`, DMG), and a framebuffer either equals the reference shade by shade or it does not.
- **Colour tolerance lives in the reference conversion, not in the comparison.** Upstream references are RGB PNGs, each suite with its own palette. Each suite declares the four colours of its references (shade 0 to 3). `gb-romtest` decodes the PNG with a small decoder of its own under `tools/` (never in the core; see D4 as built), converts each pixel to grayscale and maps it to the declared shade whose grayscale value is nearest, provided the distance is at most 50 out of 255; a pixel with no shade that close is a configuration error, never a `fail`.
  - The threshold is GBEmulatorShootout's: `util.py`, `compareImage`, converts both images to grayscale and accepts a pixel difference of up to 50. On DMG the four shades are about 85 grayscale levels apart, so that threshold absorbs palette differences between screenshots but can never accept a pixel of the wrong shade. Mapping references with it is equivalent to the shootout's criterion, and its PNGs can be used as they are.
  - gb-cycle needed a pixel tolerance in only 2 of its 1,186 framebuffer oracles (`oam_bug`, whose reference is a shootout screenshot, and `cgb-acid2`, a CGB colour-correction case): tolerance is a colour problem, not a content problem.
  - SameBoy captures set a known palette with `GB_set_palette`, so their conversion is exact.
  - The visual diff is drawn with the declared palette.
- **Shootout score, informative only.** `gb-romtest` may also report each framebuffer case under the shootout's literal criterion (grayscale, difference ≤ 50) so the maintainer can track the shootout score. It never decides a gate.

## D2. Stop conditions and verdicts

Stopping and judging are separate concerns.

**Stop conditions** (first one wins):
1. **Mandatory cycle budget** per test, in emulated time (frames or cycles), never wall-clock time.
2. **`LD B,B`** (`0x40`) as the "done" signal (Mooneye, SameSuite, AGE, dmg-acid2, Mealybug).
3. **Final serial text** (`Passed` / `Failed`) for Blargg's serial tests.
4. **Memory result** (`memory-result`): the `memory-byte` signature is present and the result byte holds a value other than `running`. The test declares that it has finished, whatever its outcome.
5. **A fixed, documented frame** for demos and commercial ROMs.

The framebuffer is compared **once**, at the stop point. Polling until the image matches (`until-match`) is forbidden: a transient match would produce a false pass. GBEmulatorShootout polls because it drives emulators as black boxes and cannot know when a test ends; `gb-romtest` always knows, so a shootout test's `runtime` becomes a frame budget. `memory-result` is not polling for a match: it stops when the test announces completion, with a pass or a fail value, so it carries no bias towards pass. (gb-cycle judged `mem_timing-2` and `oam_bug` with `until-match` and a grayscale tolerance; that is exactly what D1 and D2 rule out.)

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
| Commercial ROMs, demos | Prehistorik Man, Pinball Fantasies | **Never downloaded.** Provided locally via a CMake cache variable or environment variable (e.g. `GB_LOCAL_ROMS`), verified by SHA-256 |

- The source list reuses the **data** (URLs, paths, SHA-256) from gb-cycle's `crates/gb-test-runner/data/*/sources.report.toml`: c-sp `game-boy-test-roms` v7.0 plus a few upstream sources. It is converted once into CMake; only data is reused, never runner logic.
- Official boot ROMs come from `https://gbdev.gg8.se/files/roms/bootroms/`, the same source GBEmulatorShootout downloads them from (`emulators/sameboy.py`). The pinned Internet Archive snapshot of that directory used by gb-cycle's `sources.boot-rom.toml` is the fallback mirror, and its SHA-256 values are the verification hashes (e.g. `dmg_boot.bin`: `cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7`).

### D3 refined for gate criterion 2

Refined with the maintainer on 2026-12-02, before any code. "Every listed source" in the gate means the sources that some written gate test uses, and nothing more. Each new source (docboy's repository, GBEmulatorShootout, nitro2k01, MagenTests…) is added by the phase that needs it, with its own rejection test.

- **Sources in phase 1: two.**
  - c-sp `game-boy-test-roms` v7.0 (`https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip`, 3.7 MB, SHA-256 `b9a9d7a1075aa35a3d07c07c34974048672d8520dca9e07a50178f5860c3832c`). It holds every suite named by the phase 3, 4 and 5 gates: Blargg, Mooneye, SameSuite, dmg-acid2, Mealybug, AGE, `bully`, `strikethrough`.
  - `dmg_boot.bin` (SHA-256 above).
- **One SHA-256 per archive.** The zip is an immutable release asset: if its hash matches, every file inside is fixed, so per-file hashes would add nothing. `gb_rom_source()` downloads it with `gb_fetch` and unpacks it with `file(ARCHIVE_EXTRACT)` (CMake 3.18+, the project needs 3.21) into `GB_ROM_DIR/<source name>/`. A marker file holding the archive's SHA-256 is written last, so an interrupted extraction is redone and a verified one is not repeated. Tarballs that GitHub generates for a commit are not used for future sources: GitHub does not promise their bytes are stable (its 2023 compression change broke their checksums). Per-file downloads at a pinned commit, as for SingleStepTests, are used instead.
- **Boot ROMs: one file, two URLs, one SHA-256.** `gb_fetch` accepts a list of URLs and tries them in order: `https://gbdev.gg8.se/files/roms/bootroms/dmg_boot.bin` first, then the Internet Archive snapshot used by gb-cycle (`https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/dmg_boot.bin`). A wrong hash from any URL is fatal and never falls through to the next one; only an unreachable URL does. Phase 1 lists only `dmg_boot.bin`; `mgb`, `sgb` and `cgb` come with their phases.
- **A listed path missing from a verified source stops the configure.** `gb-romtest` reports a missing ROM as `skipped` (exit 77), with or without `--expect`, and CTest does not count a skip as a failure. On its own, a typo in a list would therefore stay green for ever. So `gb_rom_test()` checks at configure time that its ROM exists whenever its source was verified. A missing path is then a typo and a fatal error, and `skipped` is left for what is really absent: no network, or a local ROM not provided.
- **Each test declares its phase, and only open phases run.** `gb_rom_test(... PHASE <n>)` is compared with `GB_ACTIVE_PHASE`, a single CMake variable that mirrors the active phase in `docs/ROADMAP.md` and changes in the same commit (since 2026-12-16 it lives in `cmake/GbActivePhase.cmake` and the configure no longer reads the roadmap; see the decision log).
  - `PHASE` ≤ active: the test is registered and must report `pass`.
  - `PHASE` > active: the test is registered with CTest's `DISABLED` property. It is listed as "Not Run (Disabled)" and never turns anything red.

  This keeps "no expected failures" (D4) literal, with one rule for every phase and no global switch to remove later. A global "expect timeout" while the core is empty, like the `--expect-fail` of SingleStepTests, was rejected: it only holds while the core is empty, since from phase 3 the tests of phase 4 would report `fail` and not `timeout`. Gate criterion 1 already shows on a synthetic ROM that `gb-romtest` loads and runs a ROM.
- **Lists written in phase 1: the phase 3 gate only.**
  - `tests/roms/blargg.cmake`: `cpu_instrs`, `instr_timing`, `mem_timing`, `mem_timing-2`.
  - `tests/roms/mooneye.cmake`: `acceptance/timer/*` and the CPU `acceptance/` tests that do not depend on the PPU.
  - `tests/roms/bootroms.cmake`: `dmg_boot.bin`.

  All are `PHASE 3`, so they are disabled today. Budgets come from gb-cycle's `timeout_frames` (data, not logic). The phase 4 and 5 lists need decisions that belong to those phases (reference palettes, frame budgets, which Mealybug tests), so they are written when those phases start.
- **Evidence for gate criterion 2.**
  - A configure with network downloads and verifies the c-sp zip and `dmg_boot.bin`. Where the boot ROM sources are blocked, as in Claude Code's cloud container, whose proxy refuses `gbdev.gg8.se` and `web.archive.org`, it is reported as missing and the configure goes on.
  - A CMake script test (`tests/cmake/test_gb_rom_source.cmake`, with `file://` fixtures and no network, like `test_gb_fetch.cmake`) shows:
    - an archive with the right SHA-256 is unpacked;
    - one with a wrong SHA-256 is rejected and nothing is unpacked;
    - a second URL is used when the first is unreachable, but not when the first gives a wrong hash;
    - a listed path missing from a verified source stops the configure.
  - `ctest -N` lists the phase 3 tests, disabled.
  - The CI asset cache key also hashes `tests/roms/*.cmake`.
- **GBEmulatorShootout is not a phase 1 source.** The maintainer wants its score measured by its own criterion, the screenshot, which means nothing without a PPU. It is proposed in the phase 4 dossier as an informative measure, never a gate.

### D3 refined, as built

- **Where.** `gb_rom_source()` is in `cmake/GbRomSource.cmake`, next to `gb_fetch` (`cmake/GbFetch.cmake`), and plain CMake, so it also runs from `cmake -P` scripts. The lists are in `tests/roms/`: `sources.cmake` (the c-sp archive), `bootroms.cmake`, `blargg.cmake` and `mooneye.cmake`.
- **`gb_fetch` takes a list of URLs**, mirrors of the same bytes tried in order. Only an unreachable URL falls through to the next one; a wrong hash returns `BAD_HASH` at once.
- **`gb_rom_source(<name> URL <url>... SHA256 <hex> [FILE <file name>])`.**
  - With `PATHS` the source is an archive. It is downloaded into `GB_ASSET_CACHE_DIR/archives/<name>` and kept there, and only the listed top-level folders are unpacked, into `GB_ROM_DIR/<name>` (`game-boy-test-roms`, default `<build>/roms`). c-sp v7.0 is 3.7 MB packed and 172 MB unpacked, mostly suites no phase uses yet (gambatte alone is 113 MB); `blargg` and `mooneye-test-suite` are 27 MB and unpack in about 0.05 s. So, as gb-cycle copies only the files it lists (`fetch/materialize.rs`), only the archive is cached and each build tree unpacks what it needs. A listed folder the archive does not hold fails the extraction. The marker `.gb-rom-source` holds the SHA-256 and `PATHS` and is written last: a later configure neither downloads nor unpacks again, and new `PATHS` unpack again from the cached archive. Each phase adds the folders its lists need.
  - With `FILE` the source is that one file, `GB_ASSET_CACHE_DIR/files/<name>/<file name>`, hashed again on every configure (`dmg-boot-rom/dmg_boot.bin`).
  - Its outcome is `VERIFIED` or `MISSING`, read with `gb_rom_source_status()`. A wrong hash stops the configure. `GB_DOWNLOAD_ASSETS=OFF` uses only what is already on disk.
- **`gb_rom_test()` gains `PHASE` (required) and `SOURCE`.** With `SOURCE`, `ROM` and `REFERENCE` are relative to the source, and when it is verified a missing path stops the configure; disabled tests are checked too, so a typo cannot wait for its phase. Every test gets the label `phase<n>`. `GB_ACTIVE_PHASE` is set in `tests/CMakeLists.txt`, and the configure stops if it disagrees with the "Active phase" line of `docs/ROADMAP.md`.
- **Lists (all `PHASE 3`, label `gate`, disabled today).**
  - Blargg, 21 tests: `cpu_instrs`, `mem_timing` and `mem_timing-2`, each combined and as individual ROMs, and `instr_timing`. The first three report over serial; `mem_timing-2` has cartridge RAM and is judged by `memory-byte` on `$A000` with its signature. Budgets from gb-cycle: 1,200 frames, 3,600 for the combined `cpu_instrs`.
  - Mooneye, 27 tests for DMG-ABC: the 13 of `acceptance/timer` and 14 CPU, interrupt, serial and post-boot tests, 180 frames each. Mooneye's `quit` skips the screen when `LY` never reaches 144 (`is_ppu_broken`), so they run without a PPU. Left out, from reading the test sources: the tests that need OAM DMA (the `*_timing` tests that measure accesses with it, `oam_dma*`), the ones that wait on `LY` or a VBLANK/STAT interrupt, the ones that read PPU or APU registers (`unused_hwio-GS`, `boot_hwio-dmgABCmgb`), and other models. OAM DMA is phase 4, bus side included (maintainer's decision, decision log). The reasons are listed in `mooneye.cmake`.
- **Evidence for gate criterion 2.**
  - `gb_fetch_verifies_sha256` (`tests/cmake/test_gb_fetch.cmake`) adds the URL list: an unreachable first URL falls through, a wrong file from the first URL does not, every URL unreachable is `UNREACHABLE`.
  - `gb_rom_source_verifies_sha256` (`tests/cmake/test_gb_rom_source.cmake`, `file://` fixtures, no network): an archive with the right SHA-256 stays in the asset cache, only its `PATHS` are unpacked, and not again; new `PATHS` unpack again from the cached archive, offline; a folder the archive does not hold, or no `PATHS`, stops the configure; an interrupted extraction is redone; a wrong SHA-256 stops the configure and unpacks nothing; an unreachable source, or one not downloaded with downloads off, is `MISSING`; a boot ROM is taken from its second URL when the first is unreachable, but not after a wrong file. In real configures of a small project: a ROM missing from a verified source stops the configure, also in a disabled test; one missing from an unverified source does not; an undeclared source and a missing `PHASE` stop it; a later-phase test is `DISABLED` and an active-phase one is not, each with its `phase<n>` label. Each check was shown to turn red by breaking the code it guards (marker ignored, marker without `PATHS`, every path unpacked, no cleanup before unpacking, no `DISABLED`, no path check, a wrong hash not fatal, a wrong hash falling through to the next URL).
  - A configure with network downloads and verifies the c-sp archive; in the cloud container `dmg_boot.bin` is reported missing (both hosts refused by its proxy) and the configure goes on. `ctest -N -L phase3` lists the 48 phase 3 tests, all "Not Run (Disabled)".

## D4. `gb-romtest` and test lists

- **`gb-romtest`**: a minimal C binary under `tools/`. Takes ROM, model, budget, stop condition and detector as arguments, prints the verdict and exits with a code CTest understands (`skipped` uses CTest's `SKIP_RETURN_CODE`).
- **Test lists** are CMake files, one per suite (`tests/roms/<suite>.cmake`), with one call per test:

  ```cmake
  gb_rom_source(mooneye
      URL https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip
      SHA256 <sha256>)

  gb_rom_test(mooneye-acceptance-di-timing-gs
      ROM mooneye/acceptance/di_timing-GS.gb
      DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
      LABELS phase3 gate)

  gb_rom_test(blargg-mem-timing-2
      ROM blargg/mem_timing-2/mem_timing.gb
      DETECTOR memory-byte STOP memory-result BUDGET_FRAMES 1200
      MEMORY ADDRESS 0xA000 PASS 0x00 RUNNING 0x80 SIGNATURE 0xA001 0xDE 0xB0 0x61
      LABELS phase3 gate)
  ```

- Labels select what runs: `ctest -L phase3`, `ctest -L gate`. Held-out tests carry a `held-out` label (D7).
- **No expected failures.** Every listed test is expected to pass once its phase is done; tests of later phases are registered as disabled (see "D3 refined for gate criterion 2"). Refined when phase 3 became active (`docs/research/phase-2.md`, decision log): the active phase's tests whose mechanism has not landed are listed as pending (`tests/roms/pending.cmake`, `WILL_FAIL`), and its held-out tests are disabled until it closes with `GB_RUN_HELD_OUT=ON`. Refined again when phase 4 closed (`docs/research/phase-4.md`, decision log, 2026-12-04): a held-out test of a closed phase whose failure was analysed at closing and kept by the maintainer's decision is registered `EXPECT fail`, with its reason beside it in the test list.

### D1–D4 as built

- **Where.** `tools/gb-romtest/`: `main.c` (arguments, run loop), `detect.c` (detectors and stop conditions, pure functions), `png.c` (PNG decoder), `sha256.c`, and `empty_core.c`, the phase 1 stand-in for the core. `gb_rom_test()` is in `cmake/GbRomTest.cmake`; the self-tests are in `tests/romtest/`.
- **Arguments** mirror `gb_rom_test()`: `--rom`, `--rom-sha256`, `--boot-rom`, `--model dmg-b`, `--budget-frames`, `--detector`, `--stop`, `--memory-address`, `--memory-pass`, `--memory-running`, `--memory-fail V,V…`, `--memory-signature ADDR=V,V…`, `--reference`, `--palette RRGGBB,…` (shades 0 to 3) and `--expect`. Detector, stop condition and budget are mandatory.
- **Exit codes:** 0 pass, 1 fail, 2 usage or configuration error (never a verdict), 3 timeout, 4 hang, 77 skipped. With `--expect V`, 0 if the verdict is V and 1 otherwise.
- **Stop conditions:**
  - `serial` stops at the first `Passed` or `Failed` received. Blargg's shell prints `Passed` from `tests_passed` (`common/testing.s`) and `Failed` or `Failed #n` from `exit` (`common/runtime.s`).
  - `ld-b-b` and illegal opcodes are seen through the `instruction` callback, which calls `gb_request_stop()`.
  - `memory-result` is checked after every frame through `gb_peek()`. With fail values declared, only the pass value or one of them finishes the test; otherwise any value but `running` does.
  - `frame` makes the budget itself the stop point (demos and commercial ROMs). For the other stop conditions, reaching the budget is a `timeout`.
- **Framebuffer.**
  - Before running, every pixel is set to `0xFFFF`, a value no DMG shade has, so a pixel the core never wrote cannot match a reference, even an all-white one.
  - The grey value is Pillow's `convert("L")`, `(R·19595 + G·38470 + B·7471 + 0x8000) >> 16`, the conversion the shootout compares in. It was checked against Pillow on 20,000 random colours.
  - A reference pixel equally near two declared shades is a configuration error, like one further than 50 from all of them.
- **PNG decoder of its own instead of `stb_image`.** About 700 lines covering every colour type and bit depth, all row filters, and stored, fixed and dynamic deflate blocks, with every CRC and the Adler-32 checked. It follows the precedent of the SingleStepTests JSON parser: no third-party code to keep clean under `-pedantic -Werror` on every target. Interlaced PNGs are rejected. Fixtures in `tests/romtest/data/` were written by `make_fixtures.py` and are validated by Pillow. The dmg-acid2 reference (2-bit greyscale) decodes and maps exactly as Pillow does; it was checked locally and is not committed.
- **SHA-256 at run time.** Local ROMs may be added or replaced after configuring, so `gb-romtest` verifies `--rom-sha256` every time it runs. A mismatch is an error, never a run. `gb_rom_test(... LOCAL)` requires `SHA256` (AGENTS.md, rule 10).
- **Paths.** `ROM` and `REFERENCE` are absolute or relative to `GB_ROM_DIR` (default `<build>/roms`, where downloaded suites are unpacked). With `LOCAL`, the ROM is relative to `GB_LOCAL_ROMS` (cache variable or environment variable). A missing ROM, boot ROM or reference reports `skipped`.
- **Phase 1 evidence for the gate** (`ctest -L romtest`):
  - Unit tests with synthetic inputs (`test_detect.c`, `test_png.c`):
    - serial: `Passed`, `Passed all tests`, `Failed #2`, no output.
    - Fibonacci registers, each register one off, and Mooneye's `$42` pattern.
    - `memory-byte` with and without its signature, running, pass and fail values.
    - A framebuffer equal to and one pixel off its reference, the reference decoded from a PNG.
  - `gb-romtest` linked with the empty core:
    - Each detector with its own stop condition reports `timeout`.
    - Each detector stopped at a fixed frame reports `fail`, including against an all-white reference.
    - A missing local ROM and a missing reference report `skipped`.
    - A wrong SHA-256 and a palette that does not describe its reference are configuration errors.
    - `--expect` fails on any other verdict.
  - Each check was shown to turn red by breaking the code it guards: a detector that always passes, an ignored signature, no `timeout`, a zero-filled framebuffer, a missing asset reported as `fail`, and an opcode dropped from the illegal list.
- **Not covered by the empty core:** `hang` only has unit tests, since the empty core fetches no opcode.
- **Deferred:**
  - The visual diff image and the shootout score are informative and not needed before phase 4.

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

### D5 refined for gate criteria 4 and 5

Refined with the maintainer on 2026-12-02, before any code, against SameBoy at commit `ea667ad79aa28409f034b1fd6da7304e1844750d`.

- **`CY` from SameBoy's public API.** `GB_run()` runs exactly one `GB_cpu_run()` (one instruction, one interrupt dispatch or one halted step), flushes its pending cycles before returning (`Core/sm83_cpu.c`, `flush_pending_cycles` at the end of `GB_cpu_run`) and returns the time it took in 8 MHz units, 2 per T-cycle at single speed (`Core/timing.c`, `GB_advance_cycles`: `cycles <<= 1` when not in double speed). Inside the call that fetches an opcode, nothing advances before the fetch: `cycle_read` leaves the fetch's 4 T-cycles pending and the execution callback runs right after it. So, at the execution callback:

  `CY = (sum of the values returned by every earlier GB_run) / 2 + 4`

  No internal field is read. The tool checks at run time that the callback fires at most once per `GB_run`, the one assumption it can observe. The formula holds for DMG at single speed; CGB double speed is revisited in phase 15.
- **Code layout.** Two parts, so the comparison logic can be tested without SameBoy:
  - `compare.c`/`compare.h`: the state record, the gameboy-doctor line with `CY`, the 20-entry ring buffer per side and the first-divergence report. Strict C17 like the rest of the repository.
  - The SameBoy and gb-c sides: each produces one state record per fetched opcode through the same interface. Only the SameBoy side builds with `-std=gnu11`.
  - When a side produces no entry within its budget (gb-c's empty core never fetches), that is a divergence at the first entry, not a hang.
- **Evidence for gate criterion 4: two layers, as for the detectors.**
  - Unit test of the comparator on synthetic traces, no SameBoy: identical traces yield no divergence; a single field altered at entry N is reported at entry N, naming the field and showing the 20 previous entries of both sides; with fewer than 20 earlier entries, all of them are shown.
  - Integration test: two SameBoy instances run the same synthetic ROM, and the second has a register altered (through `GB_get_registers`) at instruction N. The comparison must stop exactly at N. The test drives both instances through the side interface, so the tool itself carries no fault-injection option.
  - gb-c's empty core is not the "altered state": it diverges at the first entry, which shows neither the window nor that the divergence found is the first one.
- **Synthetic ROMs, generated by the tool.** Each is 32 KiB, no mapper: `JP $0150` at the entry point, the 48-byte logo every homebrew toolchain writes (as `rgbfix` does), a minimal header, and `INC B; JR -3` at `$0150` so every entry differs from the previous one. The DMG boot ROM locks up when the header checksum is wrong (Pan Docs, "The Cartridge Header", `$014D`), so `$014D` always holds the checksum computed over `$0134–$014C`. One ROM has a title byte chosen so that the checksum is `$00`; the other has a non-zero checksum. They need no download, are deterministic, and also serve the integration test above. Only `dmg_boot.bin` is needed.
- **Post-boot dump (gate criterion 5).** SameBoy runs as `GB_MODEL_DMG_B` with the official `dmg_boot.bin`, and the state is sampled at the same point as every trace entry: the execution callback for the opcode at `$0100`. It holds:
  - the CPU registers, `IME` and `CY` (the T-cycles the boot ROM took);
  - `$FF00–$FF7F` and `IE`, read with `GB_safe_read_memory`, that is, what the CPU would read, unused bits included;
  - the internal 16-bit `DIV` counter. `$FF04` shows only its upper 8 bits, while the lower bits decide when the timer's selected bit falls (Pan Docs, "Timer obscure behaviour"; Mooneye `boot_div` tests, phase 3). SameBoy has no public API for it, so the tool builds with `GB_INTERNAL` and reads `gb->div_counter`, **for this field only**. If a new pinned commit renames it, the build fails: a loud failure, never a silent wrong value.

  VRAM (the logo) and HRAM (power-on garbage) are not dumped; phase 3 does not use them. The dump is a text file per ROM (`tests/sameboy/post-boot-dmg-checksum-zero.txt` and `post-boot-dmg-checksum-nonzero.txt`), committed. A CTest test regenerates both and compares them with the committed files, so a change of SameBoy commit that moves the post-boot state turns red instead of going unnoticed.
- **How SameBoy is fetched.** By `git fetch` of the pinned commit by its full 40-character hash, which already verifies the content. A GitHub-generated tarball is not used: its bytes are not promised to be stable (D3 refined). Only `Core/*.c` is built, as a static library private to the tool. Nothing is committed. Without the download, or without `dmg_boot.bin`, the tool's tests report `skipped`. SameBoy is licensed under the Expat (MIT) licence.
- **Where it runs in CI.** Only on the native GCC and Clang jobs (Linux x86-64 GCC, Linux x86-64 Clang, macOS ARM64). SameBoy needs GNU C, so MSVC cannot build it, and the QEMU jobs add nothing: the tool is a measuring bench, not a portability claim. The core's portability is still proven on all seven jobs. As a consequence, the criterion "no divergence on `cpu_instrs`" (phase 3, moved to phase 4 by phase 3's D9) is checked on those jobs only; the comparison measures CPU semantics, which do not depend on byte order or data model, and the ROM tests still run everywhere. On those jobs the comparisons run in the `asan-ubsan` preset only; the other presets configure with `GB_SAMEBOY_COMPARE=OFF` and run only the tool's unit tests (the comparisons are deterministic and took over 95% of each preset's test time; reasons in `.github/workflows/ci.yml`). The nightly run still compares in every preset, so the optimised and C11 builds of the core and the tool are checked against SameBoy once a day.

### D5 as built

- **Where.** `tools/sameboy-compare/`:
  - `compare.c`, `rom.c`: the trace entry, the gameboy-doctor line with `CY`, the comparator and the synthetic ROMs. Strict C17, no SameBoy, unit-tested on every CI job.
  - `sameboy_side.c`: the SameBoy side and the post-boot capture, the only file built as GNU C against SameBoy's headers.
  - `gbc_side.c`: the gb-c side, through `include/gb/gb.h` only. It links the same core as `gb-romtest`: the empty core in phase 1.
  - `main.c`: `sameboy-compare compare`, `dump` and `make-rom`. Exit codes as `gb-romtest`: 0 no divergence, 1 divergence, 2 error, 77 skipped.
  - SameBoy's pin is `tools/sameboy-compare/sameboy.cmake`; `gb_fetch_sameboy()` (`cmake/GbSameBoy.cmake`) runs `git init`, `git fetch --depth 1 <url> <40-character hash>` and checks out `FETCH_HEAD` into `GB_ASSET_CACHE_DIR/sameboy/<commit>`, with a marker written last. A short hash is refused. `GB_DOWNLOAD_ASSETS` and `GB_ASSET_CACHE_DIR` moved from `tests/` to the top-level `CMakeLists.txt`, since `tools/` now downloads too.
  - SameBoy's `Core/*.c` is the static library `sameboy_core`: GNU C11, `GB_INTERNAL`, its own warnings silenced, never sanitized (it is the oracle, not the code under test), and `GB_DISABLE_TIMEKEEPING` so it never paces itself against the wall clock. `GB_SAMEBOY_COMPARE` is on by default only for native GCC or Clang outside Windows.
- **Format of a report.** The differing fields, then up to 20 earlier entries of each side, then both divergent entries with carets under the differing fields. An entry is prefixed by its index, counted from 0 at the first compared entry. A side that produced nothing shows `(no entry)` and the field `missing`.
- **Choices made while building**, all aligned with SameBoy or forced by its API:
  - **`CY` of a comparison starts at the handoff.** The SameBoy side reports `CY` as if power-on had been at the `$0100` fetch, so the first entry has `CY:4`, the value gb-c reports when `gb_reset()` starts it at `$0100` without a boot ROM. The time the boot ROM took is in the dump instead: 23,440,328 T-cycles at the callback, so the handoff fetch starts after 23,440,324.
  - **IME is read through `GB_INTERNAL` too.** SameBoy has no accessor for it, so the dump reads `gb->ime` as well as `gb->div_counter`. These are the only two internal fields; a rename still breaks the build loudly.
  - **SameBoy's power-on randomness is off** (`GB_random_set_enabled(false)`), as SameBoy's own tester does (`Tester/main.c`). Otherwise RAM, HRAM, OAM and wave RAM would be seeded from the clock and the dump would not be reproducible. So wave RAM (`$FF30–$FF3F`) reads `$00` in the dump, where real hardware holds power-on garbage: phase 3 must not compare it.
  - **I/O and `DIV` in the dump are SameBoy's state when the opcode at `$0100` was read.** `cycle_read()` reads at the start of the fetch M-cycle and leaves its 4 T-cycles pending until the next access (`Core/sm83_cpu.c`), so `DIV_COUNTER` (`$ABCC`) is the counter 4 T-cycles before the entry's `CY`. The dump's header says so. How the phase 3 core's own post-boot state maps onto this is part of the phase 3 decision on which fields to compare.
  - **The synthetic ROMs start with `NOP; JP $0150`**, the usual entry point. The title is `GB-C SYNTHETIC` with byte `$0142` tuned: `$00` gives checksum `$13`, and the zero ROM sets it so the checksum is `$00`.
  - **Dumps live in `tests/sameboy-compare/`** next to the tests, not in `tests/sameboy/`.
- **Evidence for gate criterion 4** (`ctest -L sameboy-compare`):
  - `test_sameboy_compare`, every job: synthetic traces of 200 entries; identical traces and a limit give no divergence; each of the 12 fields altered at entries 0, 1, 5, 19, 20, 21, 100 and 199 is reported there, with exactly the earlier entries of both sides that fit in 20 and the carets under that field only, even with a second divergence right after; several fields at once; a side that ends early diverges with `missing`; a side error stops the comparison.
  - `sameboy_vs_sameboy`, native GCC and Clang jobs: two SameBoy instances on the zero-checksum ROM agree for 5,000 entries; with B altered at entries 0 and 1,000, A at 7 and SP at 2,345 through `GB_get_registers`, the comparison stops exactly there, naming only that register.
  - `sameboy_compare_empty_core`: SameBoy against gb-c's empty core stops at entry 0 with `missing`, not in a hang.
  - `gb_fetch_sameboy_pins_commit`, every job with git: against a local repository, the pinned commit (not the tip) is checked out; a second call does not fetch; an unknown commit or an unreachable repository is `MISSING` and leaves nothing; downloads off use only what is there; an interrupted fetch is redone; a short hash stops the configure.
- **Evidence for gate criterion 5.** `post-boot-dmg-checksum-zero.txt` and `post-boot-dmg-checksum-nonzero.txt`, committed, hold the CPU line with `CY` from power-on, `IME`, `DIV_COUNTER`, `$FF00–$FF7F` and `IE`. `sameboy_post_boot_dmg_checksum_*` regenerate them from the pinned SameBoy and compare byte for byte. `sameboy_vs_sameboy` also checks the handoff registers against Pan Docs ("Power Up Sequence", DMG): A=`$01`, F=`$80` for checksum `$00` and `$B0` otherwise, BC=`$0013`, DE=`$00D8`, HL=`$014D`, SP=`$FFFE`. Both dumps also agree with Pan Docs on `DIV` (`$AB`), `LCDC` (`$91`), `STAT` (`$85`) and `IF` (`$E1`).
- **Shown to turn red** by breaking the code each test guards: the hook applied after the entry is captured (`sameboy_vs_sameboy`), `CY` without the fetch's 4 T-cycles (both dump tests), one byte of a committed dump, and a comparator that treats one side ending as the end of both (`test_sameboy_compare` and `sameboy_compare_empty_core`).
- **Without SameBoy or the boot ROM** the four tests that run SameBoy report `skipped`. With `GB_SAMEBOY_COMPARE` off (MSVC, MinGW, cross builds, and the CI presets other than `asan-ubsan` outside the nightly run) they are not registered; the unit tests still run.
- **Time.** The boot ROM takes about 0.6 s of host time per SameBoy instance in a debug build; `sameboy_vs_sameboy` runs twelve instances in under 10 s.

## D6. SingleStepTests runner

The phase 2 gate is "100% of SingleStepTests SM83, including per-cycle bus activity". Its runner is built in phase 1 so phase 2 starts with its measuring stick ready.

- **Input:** JSON files, one per opcode, each case holding an initial state, a final state and the bus activity of every cycle (SingleStepTests `sm83` README). Downloaded as in D3.
- **Runner:** C, under `tests/sst/`, with a small JSON parser embedded under `tests/` that does not allocate (e.g. `jsmn`, never in the core). For each case it loads the initial state into the CPU over a fake flat memory, runs one instruction and compares registers, memory and the cycle-by-cycle bus log.
- **Contract fixed in phase 1:** how the CPU is driven over a fake memory that records every access (address, data, read/write per M-cycle). It is an interface, not emulation; the CPU itself is phase 2.
- **CTest:** one test per opcode file, label `phase2`.

### D6 as built

- **Pinned data.** Commit `f9c30210245dd691661db39f5ace022c465ecc2f`, directory `v1/`: 500 files (244 base opcodes, since the 11 illegal ones and the `CB` prefix have none, plus 256 `CB` opcodes), 1,000 cases each, 161 MB. `tests/sst/sources.cmake` holds the SHA-256 of every file. They are downloaded one by one from `raw.githubusercontent.com` at configure time by `gb_fetch` (`cmake/GbFetch.cmake`) into `GB_ASSET_CACHE_DIR` (default `<build>/assets`, or the environment variable of the same name, which CI sets and caches). A file with a wrong SHA-256 stops the configure; an unreachable source leaves the file missing and its test reports `skipped`.
- **Format as found** (the upstream README is older than the data):
  - `cycles` holds one entry per M-cycle, starting with the opcode fetch of the instruction under test and ending with its last M-cycle; the fetch of the next opcode is not included. Pins are `r-m` (read), `-wm` (write) or `---` (no access).
  - `---` entries repeat the last address and data; the README says the bus is then disconnected and the values are there "for convenience". The cause is in Ares, from which the tests were generated: its `idle()` takes no address. The runner compares only the kind of those cycles. For reads and writes it compares the kind, the address and the data (a `null` would be skipped; the pinned data has none).
  - `initial.ie` is present in every case with a random 0 or 1 and never in `final`; the README says to ignore it, and the runner does. IE itself is the byte at `0xFFFF` of the flat RAM.
  - `final.ei` appears only in `fb.json` (EI), always 1, even when IME was already 1. The runner treats an absent `ei` as 0 and compares it, except as listed below.
  - `ram` lists the addresses an instruction touches; only those are compared. The bus log already catches a write anywhere else.
- **The CPU–memory contract** is `src/core/cpu.h`:
  - `gb_cpu` holds the architectural state as separate bytes (`a`, `f`, `b`… `sp`, `pc`, `ime`, `ime_toggle`), so nothing depends on how a register pair sits in memory.
  - `halted` is part of the observable state too (SameBoy's `halted`); SingleStepTests does not record it. Phase 2 adds `halt_bug`, `stopped` and `locked` (`docs/research/phase-2.md`, D8).
  - The CPU implements `gb_cpu_run()`: one instruction, opcode fetch included, as SameBoy's `GB_cpu_run()` and SingleStepTests slice it; while halted, one M-cycle, since a halted CPU never finishes an instruction.
  - The CPU's owner implements `gb_cpu_cycle_read()`, `gb_cpu_cycle_write()` and `gb_cpu_cycle_no_access()`, one M-cycle each, named after SameBoy's `cycle_read()`, `cycle_write()` and `cycle_no_access()`. The bus advances the rest of the system there; the CPU never counts time.
  - Every M-cycle is an event, internal ones included, and `gb_cpu_cycle_no_access()` carries the value the CPU drives on the address bus (`rr` for `INC rr`/`DEC rr`, `SP` for `PUSH`/`CALL`/`RST`, `HL` for `LD SP,HL`; GBCTR and SameBoy's `cycle_oam_bug()`), which the OAM corruption bug needs in phase 5. The runner records it but never compares it with SingleStepTests. Phase 2 split this function in two, as SameBoy does: `gb_cpu_cycle_no_access()` with no address for ALU-only cycles and `gb_cpu_cycle_idu(addr)` for the cycles where the IDU drives the bus (`docs/research/phase-2.md`, D4).
  - Phase 2 also added the interrupt inputs `gb_cpu_interrupt_enable()`, `gb_cpu_interrupt_flags()` and `gb_cpu_clear_interrupt_flag()`, implemented by the owner with no M-cycle; the runner's read 0 (`docs/research/phase-2.md`, D3). Phase 4 replaced `gb_cpu_clear_interrupt_flag()` with `gb_cpu_cycle_dispatch_push()` (`docs/research/phase-4.md`, the CPU/IF change).
  - The two sides are joined at link time, not through function pointers: a direct call per M-cycle, as in SameBoy. The core will link the CPU with its bus (phase 3); the runner links it with the fake memory.
- **What SingleStepTests is trusted for** (maintainer's decision, 2026-12-02): registers, final RAM, and the kind of every M-cycle with its address and data on reads and writes. That is what GBCTR's tables confirm for every instruction family with internal cycles. What it inherits from Ares without independent support is a **closed list of documented exceptions**, settled in phase 2 against GBCTR, Pan Docs and SameBoy, and in phase 3 with ROM tests:

  | File | Exception | Why |
  |---|---|---|
  | `fb.json` (EI) | `ei-with-ime-set`: `ei` not compared when IME was already 1 | Ares sets it unconditionally; SameBoy sets `ime_toggle` only when IME is clear. Unobservable with IME set |
  | `76.json` (HALT) | `cycles`: M-cycle log not compared. **Lifted** in phase 2 (D6): the runner steps a halted CPU up to the case's length and compares the whole log | Ares loops on `idle()` while halted and the generator cut it after two; SameBoy reads `[PC]` without time on entry |
  | `10.json` (STOP) | Not run | Ares reads no operand (1 byte); Pan Docs and SameBoy give 2 bytes with no interrupt pending. Without its PC and M-cycles nothing would be left: an empty CPU passes all 1,000 cases |

  Each exception masks only its own field, shown by `synthetic/except_pass.json` and `synthetic/except_fail.json`. Interrupt dispatch and HALT exits are not in SingleStepTests at all and get their own tests.
- **Runner.** `tests/sst/`: a pull JSON parser that never allocates (`sst_json.c`, written for this format instead of vendoring jsmn: no token array to size and no third-party code), the case model and fake machine (`sst.c`), and `sst_runner`. Exit codes: 0 verdict as expected, 1 not, 2 read or parse error, 77 file missing (`skipped`).
- **Phase 1 evidence for the gate:**
  - The runner is linked with an empty CPU (`tests/sst/empty_cpu.c`) and every `sst-*` test runs with `--expect-fail`: it passes only if every one of the 1,000 cases fails. 499,000 of 499,000 fail (the 499 files that are run, exceptions applied).
  - A NOP test double (`tests/sst/nop_cpu.c`) passes the hand-written `synthetic/pass.json`, fails every case of `synthetic/fail.json` (each differs from a passing case in exactly one register, flag, RAM byte or M-cycle), and passes all 1,000 real cases of `00.json` (NOP).
  - `--expect-fail` is itself shown to fail when a case passes.
- **Phase 2 switch:** link `src/core/cpu.c` instead of `empty_cpu.c` and drop `--expect-fail` (`tests/sst/CMakeLists.txt`).

## D7. Held-out tests

Held-out tests are a **discipline, not a mechanism**. Each phase names, in this dossier, a few tests that are not debugged while the phase is developed and are run when closing it. If a phase was built by fixing its gate tests one by one, the held-out run is the check that the fixes were mechanisms and not patches for those tests: a pass is a good sign, a failure is a warning raised before the phase closes.

- No tooling enforces it: they are ordinary CTest tests with a `held-out` label, runnable at any time, and reading their source code is not forbidden. The rule is only not to tune the emulator against them before closing.
- A held-out test that fails at closing and is then debugged becomes a normal gate test, recorded in the decision log. If an untouched equivalent exists, it takes its place.

| Phase | Held-out |
|---|---|
| 2 — CPU | SingleStepTests `27.json` (DAA), `e8.json`, `f8.json` (reopened in `docs/research/phase-2.md`, D9; first written as "none") |
| 3 — Bus, timer, interrupts | gbmicrotest timer families, 55 ROMs (`tests/roms/gbmicrotest.cmake`, see below) |
| 4 — DMG PPU | Mealybug Tearoom (DMG), AGE `m3-*`, local demos compared against SameBoy |

### Phase 3 held-out: gbmicrotest

The roadmap first promised "SameSuite folders for DMG interrupts and timer", but c-sp v7.0 has no `same-suite/timer/` folder and `same-suite/interrupt/` holds only `ei_delay_halt.gb`. Every other timer or interrupt candidate outside the phase 3 gate lists needs the PPU without saying so, read from their sources:

- SameSuite `interrupt/ei_delay_halt` and AGE `halt/*` turn the LCD off by waiting for `LY` = 144, and use VBlank and STAT interrupts.
- wilbertpol's Mooneye fork (`acceptance/timer/timer_if`) prints its result after `wait_vblank`, which busy-waits on `LY`.

Without a PPU they hang, so they are candidates for the phase 4 held-out, decided in its dossier.

gbmicrotest (Austin Appleby, written to debug the gate-level GateBoy; checked on a DMG-CPU B/C per its README and the c-sp howto) fits phase 3: an independent author with a different way of measuring (one read at one cycle, with `TIMA` used as a cycle counter) from Mooneye and Blargg, which build the gate. Three families are held out, **whole** (maintainer's decision):

| Family | ROMs | Mechanism |
|---|---|---|
| `timer_*` | 46 | `TIMA` increment on the falling edge of the selected `DIV` bit, `TIMA` reload delay, writes to `TIMA`/`TMA` around the reload, `DIV` phase |
| `int_timer_*` | 7 | Timer interrupt dispatch, with `HALT` and with `NOP`s |
| `div_inc_timing_*` | 2 | `DIV` increment timing |

- **Whole families, not a sample.** Each family sweeps adjacent cycles (`_a`, `_b`…); the cycle where the result flips is what it checks, and a sample would likely drop that edge. They are more than "a few" tests, but each runs in under two frames.
- **No boot or PPU dependency.** Every one resets `DIV` before measuring and touches no PPU register.
- **Registration.** `tests/roms/gbmicrotest.cmake`: `gb_rom_test(... PHASE 3 LABELS held-out)`, without `gate`; `memory-byte` on `$FF82`, pass `$01`, fail `$FF`, `memory-result` stop, two frames (c-sp howto and gb-cycle's `timeout_frames`). `gbmicrotest` is added to the archive's `PATHS`, so the configure checks every listed path. Until phase 3 they are disabled; `ctest -L held-out` selects them.
- **Left out:** `004-*` (result only in VRAM), `halt_bug`, `halt_op_dupe*` and `is_if_set_during_ime0` (STAT or LCD off/on, phase 4), `poweron_*` (post-boot state, already compared by gate criterion 5 and the phase 3 gate).
- **Pitfall: the result byte is HRAM.** `$FF82` is not cleared by the test before it runs and HRAM powers up with garbage on hardware. `memory-result` is checked after every frame, so a core that never writes the result could be judged on HRAM's initial value. gb-c's initial HRAM is deterministic (aligned with SameBoy), and these tests finish in a few hundred cycles, well within the first frame. The empty core reads `$FF` there and all 55 report `fail` (checked when the list was written).

## Open questions

- **CGB colour (phase 15).** CGB pixels are raw 15-bit colours, and references come from colour-corrected screenshots; a real colour tolerance may be needed there. Decided in the phase 15 dossier.
- **Post-boot fields checked in phase 3.** The dump holds PPU registers (`LCDC`, `STAT`, `LY`…) that a core without a PPU cannot match. Which fields the phase 3 check compares is decided in the phase 3 dossier.
- **docboy result byte** (D1): confirm against its upstream source. Deferred to the phase that adds docboy's test suite as a source (D3 refined: each source is added by the phase that needs it). Confirmed in phase 5, which added the suite: `$FFF0`, 1 pass, 2 fail (docboy `tests/config/dmg.json`; `docs/research/phase-5.md`, "ROM test lists").
- **Phase 4 held-out additions.** SameSuite `interrupt/ei_delay_halt`, AGE `halt/*` and wilbertpol's `timer_if` need the PPU (D7); whether they join the phase 4 held-out is decided in its dossier.
- **When in the M-cycle a CPU access samples the system (phase 3).** SameBoy reads at the start of the M-cycle and applies its 4 T-cycles afterwards (`cycle_read()`), so the post-boot dump's I/O and `DIV_COUNTER` are 4 T-cycles behind its `CY` (D5 as built). That is SameBoy's model, not a cited hardware fact. The phase 3 dossier settles it against GBCTR and Mooneye's `boot_div` tests before comparing the core's post-boot `DIV` with the dump.
- **GBEmulatorShootout score (phase 4).** Proposed in the phase 4 dossier as informative only, judged by its own screenshot criterion.
- **SingleStepTests exceptions (phase 2).** HALT, STOP and `ei` after EI (D6 as built) are settled against GBCTR, Pan Docs and SameBoy, then with ROM tests in phase 3.
- **Interrupt inputs of the CPU (phase 2 or 3).** `src/core/cpu.h` has no way yet for the CPU to see pending interrupts (`IE & IF`); SingleStepTests never dispatches one. Added when interrupts are implemented, aligned with how SameBoy's CPU reads them.
- **Address on internal cycles where GBCTR and SameBoy differ (phase 2).** GBCTR gives `$0000` for the internal cycles of `JP nn`, `RET`, `ADD HL,rr`… and "PCH" for `JR`; SameBoy leaves the bus unchanged and uses PC for `JR`. Decided in the phase 2 dossier, SameBoy by default.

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
| 2026-12-02 | D6 built: CPU–memory contract in `src/core/cpu.h` (link-time seam, SameBoy cycle names), own non-allocating JSON parser instead of jsmn, per-file SHA-256 downloads with `gb_fetch`, only the kind of `---` cycles compared, `initial.ie` ignored and absent `final.ei` read as 0. |
| 2026-12-02 | D6: SingleStepTests trusted only for what GBCTR confirms (maintainer's decision); closed list of exceptions for EI, HALT and STOP (STOP not run); internal M-cycles carry the CPU's address-bus value in the contract; `halted` added to the observable state. |
| 2026-12-02 | D1–D4 built: `gbc-run` renamed `gb-romtest` (maintainer's decision; `gbc` reads as Game Boy Color, and the tool only runs ROM tests), `gbc_rom_*` and `GBC_LOCAL_ROMS` renamed `gb_rom_*` and `GB_LOCAL_ROMS`. Own PNG decoder instead of `stb_image`; SHA-256 of local ROMs checked at run time; unwritten pixels never match; ties between shades are configuration errors. |
| 2026-12-02 | D3, D4 refined for gate criterion 2 (maintainer's decisions): two sources in phase 1 (c-sp v7.0 zip, `dmg_boot.bin`); one SHA-256 per archive; boot ROM with an Internet Archive fallback URL; a listed path missing from a verified source is fatal; `PHASE` per test against `GB_ACTIVE_PHASE`, later phases disabled; lists only for the phase 3 gate; GBEmulatorShootout deferred to phase 4, informative only. |
| 2026-12-02 | D3 refined, built: `gb_fetch` takes mirror URLs; `gb_rom_source()` with a marker written last; `gb_rom_test()` requires `PHASE`, checks paths in verified sources (disabled tests too) and labels `phase<n>`; `GB_ACTIVE_PHASE` checked against `docs/ROADMAP.md`. Mooneye phase 3 list excludes tests that need OAM DMA, the PPU or the APU. |
| 2026-12-02 | Only the c-sp archive is cached (3.7 MB); its `PATHS` are unpacked per build tree (27 MB of 172 MB), as gb-cycle materialises only listed files (maintainer's decision). |
| 2026-12-02 | OAM DMA belongs to phase 4, bus side included (maintainer's decision). The Mooneye `*_timing` tests that measure CPU accesses with it also busy-wait on `LY` (`wait_vblank`), so they need the PPU anyway; only `oam_dma/basic`, `reg_read` and `sources-GS` would run without one, too few to widen phase 3. |
| 2026-12-02 | D5 refined for gate criteria 4 and 5 (maintainer's decisions): `CY` from SameBoy's public API (`GB_run` return values), closing that open question; criterion 4 proven by comparator unit tests on synthetic traces and a SameBoy-against-SameBoy test with an altered register; synthetic ROMs generated by the tool for the post-boot dump (zero and non-zero header checksum); dump read by public API except the internal `DIV` counter (`GB_INTERNAL`); SameBoy fetched by `git fetch` of its pinned commit; the tool runs on the native GCC and Clang CI jobs only. |
| 2026-12-02 | D7: phase 3 held-out is gbmicrotest's `timer_*`, `int_timer_*` and `div_inc_timing_*` families, whole (maintainer's decision), registered in `tests/roms/gbmicrotest.cmake` with the `held-out` label; SameSuite has almost no DMG timer or interrupt tests, and the other candidates need the PPU. D1: gbmicrotest's `$FF82` protocol confirmed upstream. |
| 2026-12-02 | D5 built (gate criteria 4 and 5): a comparison counts `CY` from the `$0100` handoff; IME is read through `GB_INTERNAL` with the `DIV` counter (no accessor); SameBoy's power-on randomness is off, as in its own tester, so wave RAM reads `$00` in the dump; dump I/O and `DIV` are SameBoy's state at the start of the fetch M-cycle; dumps in `tests/sameboy-compare/`; asset options moved to the top-level `CMakeLists.txt`. |
| 2026-12-02 | Phase 1 closed (maintainer's decision): every gate criterion met, criteria 4 and 5 by #16. Dossier review: every open question is deferred to a named phase; the docboy result byte is deferred to the phase that adds docboy's suite. Phase 2 becomes active; `GB_ACTIVE_PHASE` follows. |
| 2026-12-02 | D6, D7 revisited by the phase 2 dossier: the HALT exception is lifted (phase 2, D6) and phase 2 gets three held-out SingleStepTests files (phase 2, D9). |
| 2026-12-16 | D3 refined (maintainer's decision): `GB_ACTIVE_PHASE` moves to `cmake/GbActivePhase.cmake`, its single source; `docs/ROADMAP.md` links it and the configure no longer reads the roadmap, so no Markdown file feeds the build and a change of documentation alone needs no CI (`.github/scripts/ci-tier.sh`). |

# AGENTS.md — gb-c

Rules for any person or agent working in this repository. Read the whole file before touching any code.

## What gb-c is

A Game Boy emulation core (DMG first; CGB, SGB and the rest later) written in **portable C**. The name says it: portability is a goal, not an extra. Planned targets: PC (SDL3), libretro, a GB core plugin for the bsnes fork (SGB via LLE), and homebrew on 3DS, Switch and Wii U.

**The DMG is a DMG-B**, the revision SameBoy emulates as `GB_MODEL_DMG_B` (other revisions are not emulated). Test names often carry the revisions they were checked on (Mooneye `-dmgABC`, `-GS`; AGE `-dmgC`). A test whose suffix excludes DMG-B is not registered. A test checked only on another revision (AGE's `dmgC` ROMs and references, Mealybug's `dmg_blob` images) may be registered: its failures are first compared with SameBoy (`GB_MODEL_DMG_B`) before they are read as gb-c faults, and the analysis is recorded in the phase dossier. Where a suite has a DMG-B reference (Mealybug `*_dmg_b.png`), that one is used.

**Other models from phase 12 on** (maintainer's decisions, 2026-12-10; `docs/ROADMAP.md`, phase 12; `docs/research/dmg-revisions.md`). The model is state the core holds (`gb_model`), never a guess from the ROM, and each test list names the models its reference was verified on. A behaviour enters a model other than the DMG-B only when a hardware reference taken on that model shows it (a test verified on it, a photo of the screen), and it enters as a mechanism that depends on the model, such as a landing point or a step, with a test that turns red without it. The DMG-B changes only with evidence from a DMG-B, so it stays SameBoy's model, but for the first pixel of a line and for where clearing `LCDC.5` lands, which DMG-B photographs show (maintainer's decisions, 2026-12-11; `docs/research/phase-12.md`, D19, D25). An emulator's model of another revision (docboy's, for example) is read for information but is never enough on its own. SameBoy is the oracle of the SGB and the SGB2 as it is of the MGB: its SGB cases enter each behind a comparison, the ones it marks unverified included, and the dossier records which they are (maintainer's decision, 2026-12-12; `docs/research/phase-13.md`, D19).

**Philosophy: slow and solid.** No phase starts until the previous one has passed its gate (see `docs/ROADMAP.md`). A big house on shaky foundations is worthless.

## Language

- **Everything in the repository is in English:** code, identifiers, comments, documentation, commit messages, branch names, PR titles and descriptions, issues and test names.
- **Conversation with the maintainer is in Spanish (Spain).** Chat replies, questions and reports addressed to the maintainer are written in Spanish from Spain; anything that ends up in the repository is written in English.

## Oracles and their role

| Oracle | Used for | NOT used for |
|---|---|---|
| **SameBoy** | Hardware mechanisms, block-based advance model, edge cases (CGB, write conflicts, revisions), `NO_SFC` interface + ICD callbacks | — |
| **docboy** | Seeing what happens T-cycle by T-cycle (fetcher, buses, OAM/VRAM locking); inspiration for structure and naming | Copying its lockstep scheduler |
| **Pan Docs, GBEDG, Gekkio (GBCTR)** | Prose specification; first source before reading any code | — |
| **GBE+** | Link-port peripherals (Game Link, Four Player Adapter, Game Boy Printer), the CGB infrared port and the HuC cartridges' infrared, beside SameBoy and gb-cycle, and the cartridge boards SameBoy does not model that it does: the MBC6, TAMA5 and the Pocket Sonar (MBC1S), the last with GBE+ as its only oracle (phase 21; maintainer's decision, 2026-12-15); Shonumi's Dan Docs and articles with it; the main reference for the Four Player Adapter, which SameBoy does not emulate | CPU, bus, PPU, timer, DMA and APU timing |
| **mGBA**, **Gearboy** | Phase 21's cartridge boards that SameBoy does not model (TAMA5, MBC6, Wisdom Tree and the unlicensed boards), read against each other and beside Pan Docs, GBE+ and docboy where those have the board; for each board, which of them it follows is in `docs/ROADMAP.md`, phase 21 (maintainer's decision, 2026-12-15). Gearboy's database of games is never followed (rule 3) | Anything else: CPU, bus, PPU, timer, DMA, APU, and every board SameBoy models |
| **Mesen2**, **Gambatte** | Read beside the others on the two phase 21 boards they model, the MBC6 (Mesen2) and Wisdom Tree (both); never the only oracle of a board | Anything else; Gambatte's test ROMs stay test sources, as before |
| **gb-cycle** | **Peripherals** (link port and its accessories: Game Link, Four Player Adapter, Game Boy Printer; CGB infrared port): an oracle with the same standing as SameBoy, read but never copied. **Everything else:** lessons-learned register only: which mechanisms were hard, where it ended up patching, what fails on demos and commercial ROMs. Its test-source data (URLs, paths, SHA-256) may be reused. One scoped exception: its fixtures of nitro2k01's `whichboot.gb` v1.1, a release its author publishes no reference picture of, judge that release in its ROM report, fetched from gb-cycle's repository at a pinned commit and noted in the test list as an emulator's output (maintainer's decision, 2026-12-14; `tests/roms/nitro2k01.cmake`) | CPU, bus, PPU, timer, DMA and APU: code, test-runner logic, fixtures but for that exception, or hardware truth. Any claim taken from its notes in those areas must be confirmed by Pan Docs, GBCTR, SameBoy or docboy |

An emulator's source code **is not hardware truth**: it is a well-tested hypothesis. When two oracles disagree, the disagreement is documented and settled with a test.

## Language and portability rules (mandatory)

1. **Strict C17, no GNU extensions.** Compile with `-std=c17 -Wall -Wextra -pedantic -Werror`. C17 is C11 with its errata fixed: same language, so the code must also compile with `-std=c11` as a fallback for older toolchains. C11 features are allowed (`_Static_assert`, `alignas`/`alignof`). Forbidden: statement expressions `({ ... })`, `typeof`/`__typeof__`, and `__attribute__` without an `#ifdef` and a portable fallback. SameBoy builds with `gnu11` and uses these extensions: its snippets are rewritten in standard C, never copied verbatim.
   - Use `_Static_assert` to verify struct sizes, table ranges and timing constants at compile time.
2. **Fixed-width integers** (`uint8_t`, `uint16_t`, `int16_t`…). Never assume the size of `int` or `long` or the signedness of `char`. CI includes 32-bit (ILP32) and Windows (LLP64, 32-bit `long`) targets and both signednesses of `char`.
3. **Zero undefined behaviour.** Watch integer promotion in 8-bit arithmetic, shifts and signed overflow. Development builds use UBSan and ASan.
4. **Endianness-independent.** No `*(uint16_t *)ptr` on emulated memory and no dumping structs to disk. Read and write byte by byte or through explicit helpers. CI includes a big-endian architecture.
5. **No global state.** Everything lives in `gb_core_t`; every function takes a pointer to it. Multiple instances must be able to coexist.
6. **No `malloc` inside the core.** The frontend allocates memory (the core reports how much it needs).
7. **The core knows nothing about the platform.** No SDL, files, threads or system clocks inside `src/core`. Input and output only through the public API and callbacks.
8. **C-only public API.** One public header; no C++ in the core.
9. **Tooling exception.** Development tools outside the core (e.g. `tools/sameboy-compare`, which links SameBoy) may use whatever standard their dependencies need (`gnu11` for SameBoy). The exception never applies to `src/core` or `include/`.
10. **Commercial ROMs stay local; boot ROMs are fetched, never stored.** Commercial ROMs and demos are never committed, downloaded by scripts, or uploaded to CI (not even as secrets): they are provided locally and verified by SHA-256. Official boot ROMs are never committed either, but the build may download them from the pinned community source the emulator-testing community already uses (gbdev, as GBEmulatorShootout does), locally and in CI, verified by SHA-256 and cached outside the repository. Tests that need a missing asset report `skipped`; an unreachable boot ROM source also yields `skipped`, never `fail`.

## Timing model

- **CPU at M-cycle granularity.** Every memory access advances 4 T-cycles.
- **PPU, timer, DMA and APU advance in blocks** from those accesses (`advance(gb, n)`), as state machines that process N dots/cycles per call. T-cycle precision where the hardware requires it, without lockstep.
- **Lockstep is forbidden** (calling every component on every T-cycle).
- Precision that does not pay for itself on modest hardware is made configurable **at compile time** (`#if`), never with an `if` in the hot loop.

## Anti-hack rules (the most important ones)

These rules exist because passing tests with hacks produces an emulator that fails on real games and demos.

1. **Every behaviour must be explained by a hardware mechanism**: a latch, a register delay, a bus conflict, a fetcher step, a counter edge. If the mechanism cannot be explained, the test stays red until it is understood, except under rule 8.
2. **No tables of observed results** and no scenario-named functions (`tile2_phase6_prefers_x`, `observed_lcdc3_table`…).
3. **No detection of ROMs, tests or code patterns** to change behaviour (title, checksum, PC, opcode sequences). One scoped exception: the cartridge loader (`cart.c`, through `cart/board.c`) may read the ROM image once, when it is loaded, to choose the board its header does not declare (MBC1M, MMM01, M161, MBC30), with SameBoy's rules, or docboy's where SameBoy has none, each citing its source and with a unit test. The board then never changes while the core runs, and nothing else may look at the ROM to change behaviour (maintainer's decision, 2026-12-10; `docs/research/phase-10.md`, D3). The Super Game Boy library's table of palettes by title (`src/sgb/`) is not a detection: it is the emulated Super NES program's own table, fed only by the header packets the boot ROM sends over `P1`, and it lives outside the core (maintainer's decision, 2026-12-12; `docs/research/phase-13.md`, D21).
4. **Every timing fix cites its source** in the commit or a comment: Pan Docs, GBCTR, a SameBoy line, a docboy line or a hardware test.
5. **Held-out tests.** Each phase dossier names a few tests that are not debugged while the phase is developed; they are run when closing it. It is a discipline, not a mechanism: no tooling hides them and reading their source is allowed. If they fail, look for the mechanism, not a patch.
6. **Demos and commercial ROMs are first-class tests** (Prehistorik Man, Demotronic, GBVideoPlayer, Pinball Fantasies…), compared frame by frame against SameBoy.
7. **Line budget per subsystem** (excluding tests). Exceeding it means stopping to review the design before continuing:

| Subsystem | Indicative budget |
|---|---|
| CPU | 2,000 |
| PPU | 4,000 |
| APU | 2,500 |
| Timer + interrupts | 500 |
| DMA (OAM + HDMA) | 600 |
| Joypad | 250 |
| Serial port (`serial.c`; the link port from phase 14) | 500 |
| Bus + memory map (without the cartridge) | 1,000 |
| OAM corruption bug (`oam_bug.c`; `docs/research/phase-12.md`, D22) | 400 |
| Cartridge loader (`cart.c`: header, dispatch, `.sav`) | 500 |
| Board detection (`cart/board.c`: the loader's type table and the rules that tell the boards no header declares; `docs/research/phase-10.md`, D9) | 250 |
| Each mapper file (one per chip with its variants and RTC: `mbc1.c` with MBC1M, `mbc3.c` with MBC30, `huc3.c`…; the MBC3's clock is a file of its own, `mbc3_rtc.c`) | 350 each |
| Save states (`src/core/state.c`; ROADMAP, phase 11) | 600 |
| CGB system registers (`cgb.c`: the banks, `KEY0`, `KEY1`, the small registers and the speed switch; `docs/research/phase-15.md`, D8, D24) | 400 |
| CGB save state (`src/core/state_cgb.c`: the blocks only a CGB model's state has, a row of its own as the Super Game Boy library's state has; `docs/research/phase-15.md`, D23; the figure is the dossier's estimate, confirmed when its step starts) | 300 |
| Audio output module (outside the core, `src/audio/`; `docs/research/phase-8.md`, D28) | 600 |
| Persistence codecs (outside the core, `src/persist/codec.c` and `sha256.c`; `docs/research/persistence-layer.md`) | 300 |
| Persistence files (outside the core; same note) | 300 |
| Super Game Boy library (outside the core, `src/sgb/` but for `state.c`, `default_border.c`, `start.c` and `start_logo.c`, with `include/gb/gb_sgb.h`: the Super NES side in HLE; `docs/research/phase-13.md`, D16, D18; strict) | 900 |
| Super Game Boy library's save state (`src/sgb/state.c`, a row of its own as the core's `state.c` has; `docs/research/phase-13.md`, D33; strict) | 150 |
| Super Game Boy library's default border (`src/sgb/default_border.c` with its header: the data of the border shown until a game sends one, and nothing else; `docs/research/phase-13.md`, D37; strict) | 300 |
| Super Game Boy library's start (`src/sgb/start.c` with its header: the animation and the jingle of the console's start, rewritten from SameBoy's; `docs/research/sgb-start.md`, D2; strict) | 300 |
| Super Game Boy library's start logo (`src/sgb/start_logo.c`: the data of the logo the start draws, and nothing else; `docs/research/sgb-start.md`, D2; strict) | 250 |
| Link library (outside the core, `src/link/` with `include/gb/gb_link.h`: the cable and the session of two linked consoles; `docs/research/phase-14.md`, D6, D13; strict) | 400 |
| SDL3 frontend (outside the core, `src/frontends/sdl3/` but for `headless.c` and `loop/pair.c` with its header; ROADMAP, phase 9; indicative only, see below) | 7,000 |
| Headless mode (`src/frontends/sdl3/headless.c`: the loop with no window and no audio device, a bench and not the player; `docs/research/phase-14.md`, the addendum of D12; indicative only) | 1,200 |
| Linked pair (`src/frontends/sdl3/loop/pair.c` with its header: two loops joined by the link library, the session's turns and its state; same note; indicative only) | 500 |

   Each unit's header counts with its `.c` file, as `cpu.h` always has with `cpu.c` (`apu.h` with `apu.c`, `ppu.h` with `ppu.c`, and so on); `src/core/core.h`, which assembles `gb_core_t` from them, `gb.c`, the public API's glue, and `power_on.h`, which holds only the power-on RAM's seed, count towards no row (maintainer's decision, 2026-12-10). Nothing else is added to `core.h`, and a new unit gets a header of its own. The cartridge is counted per file, not as one total, so that each new board adds a file without stretching the others; its files live in `src/core/cart/`, `cart/cart.h` counted with `cart.c` and each mapper's header with its file (maintainer's decisions, 2026-12-10; `docs/research/phase-10.md`, D8, D17). The two rows replace a single row of 1,000 lines, which phase 7 closed at 833. At the start of phase 10, with their headers, `cart.c` has 404 lines and the largest mapper file, `mbc3_rtc.c`, 224: the MBC3's clock left `mbc3.c` when its header took it to 352 (D16; maintainer's decision, 2026-12-10). The core's rows (CPU to save states) are strict: exceeding one stops the work for a design review. The SDL3 frontend's row is indicative only: a player for day-to-day use grows with its options and menu, so exceeding it is reported when its phase closes and the maintainer sets the figure again. It was planned at 3,000 lines and set to 5,000 when phase 9 closed (maintainer's decision, 2026-12-09; `docs/research/phase-9.md`, "Closing review"), on a count of 4,674 taken at PR #128; the frontend had 5,045 lines when phase 9 closed (PR #144), and the figure was set to 6,500 when phase 11 started, for the save-state slots it adds (maintainer's decision, 2026-12-10; `docs/research/phase-11.md`); it had 6,680 at the closing of phase 13, which added the Super Game Boy's host, picture, border and controllers, and the figure was set to 7,000 (maintainer's decision, 2026-12-13; `docs/research/phase-13.md`, D36). Phase 14 took it to 7,210, and the maintainer chose to split the row by what the code is for before raising the figure: the headless mode, 921 lines of bench, and the linked pair, 179, each have a row of their own, indicative as the frontend's, and the player they leave has 6,138 lines against its 7,000 (maintainer's decisions, 2026-12-15; `docs/research/phase-14.md`, the addendum of D12).

8. **Last-resort exception.** A test that stays red after its mechanism has been researched in depth (Pan Docs, GBCTR, hardware tests) and compared against SameBoy, docboy and other open-source emulators may be made to pass with a hack, only with the maintainer's explicit approval, recorded in the phase's decision log. The hack must:
   - be shaped like a mechanism: state the core can hold (a latch, a delay, a phase) and that reacts only to what the hardware sees. Following SameBoy's or docboy's own model of the case is allowed;
   - never detect ROMs, tests or code patterns (rule 3) and never use tables of observed results (rule 2);
   - be marked in the code with a `HACK:` comment citing the source it follows and the test that motivates it;
   - be listed in `docs/HACKS.md` with the test, what was tried, which emulators were read and what evidence would remove it;
   - have a test that turns red if the hack is removed.
   - be compiled only when `GB_HACKS` is defined, with every hack behind that one switch, so the core also builds without them and CI runs the tests both ways, showing how many pass by mechanism alone. The build defines it by default; without it, the tests that need a hack are expected to fail. H1 and H2, approved before this switch existed, moved behind it in a change of their own. A hack that is later explained as a mechanism leaves the switch and `docs/HACKS.md` (maintainer's decision, 2026-12-10). The aim stated by the maintainer is to pass as much of GBEmulatorShootout as possible, climbing in this order: a mechanism first, then a model whose hardware reference shows the case, and a hack behind `GB_HACKS` only as the last step.

   A held-out test never motivates a hack before its phase closes. This is the last resort, not a shortcut: by default a test without a mechanism stays red (rule 1).

## Phase cycle (every phase)

1. **Research dossier before starting**, in `docs/research/phase-N.md`: the hardware mechanisms in scope with their sources, how SameBoy and docboy model them and where they differ, the pitfalls gb-cycle hit in that area, and open questions. The maintainer reviews it **before** any code is written.
2. **Development** against the phase gate.
3. **Dossier review before closing:** every mechanism in the dossier is implemented as a mechanism (no patches), and every open question is resolved or explicitly deferred.
4. **Held-out run**, only then. Failures are analysed by mechanism; a held-out test that is debugged becomes a normal gate test (recorded in the phase decision log).

## Way of working

- **One step at a time.** Every task has an objective definition of done (test, trace or hash). Work from two phases is never mixed.
- **Test first.** No behaviour change without a test that failed before it.
- **Small, reviewable changes.** One commit per idea; the message explains the *why* and the mechanism.
- **When in doubt, ask** the maintainer instead of assuming.
- **Format with clang-format 21.1.8** and the repository's `.clang-format`: K&R with four-space indentation, the Linux kernel's braces and 80 columns. Install that exact release from PyPI with `pipx install clang-format==21.1.8` (or `pip` inside a virtual environment; a bare `pip install` fails on Homebrew and Ubuntu 24.04, PEP 668), and check that `clang-format --version` says 21.1.8 before using it, since another release earlier on `PATH` formats differently. Run `git ls-files '*.c' '*.h' '*.cpp' | xargs clang-format -i` before committing. CI rejects any file it would change and any line over 80 columns, so reviews do not report layout. Hand-aligned tables may sit between `/* clang-format off */` and `/* clang-format on */`, and still keep to 80 columns.
- **Analyse with clang-tidy 21.1.6** and the repository's `.clang-tidy` (21.1.8 is not published for clang-tidy; 21.1.6 is the newest LLVM 21 wheel). Install it the same way (`pipx install clang-tidy==21.1.6`) and check `clang-tidy --version`, since releases report different findings. Configure the `dev` preset with `CC=clang`, then run `jq -r '.[].file' build/dev/compile_commands.json | grep -v /assets/ | sort -u | xargs clang-tidy -p build/dev --quiet` (SameBoy's sources, in the asset cache, are not analysed). CI fails on any warning. A false positive is silenced at its line with `NOLINT(<check>)` and the reason beside it, never by turning the check off for the file.
- **Lint the shell scripts, the workflows and the Python with ShellCheck 0.12.0, actionlint 1.7.12 and ruff 0.17.7**, with the repository's `.shellcheckrc` and `ruff.toml` (ruff keeps pyflakes, pycodestyle and bugbear at 80 columns, and its formatter is not used; maintainer's decision, 2026-12-16). Install them from PyPI the same way (`pipx install shellcheck-py==0.12.0.1 actionlint-py==1.7.12.25 ruff==0.17.7`) and check their `--version`. Run `git ls-files -z '*.sh' | xargs -0 shellcheck`, `actionlint` (which also runs ShellCheck on every `run:` block, with no `.shellcheckrc`) and `ruff check`. CI fails on any warning, in the format job. A false positive is silenced at its line with `# shellcheck disable=SC<n>` or `# noqa: <rule>` and the reason beside it.
- **CI runs in tiers** (`.github/workflows/ci.yml`, "Tiers"; maintainer's decisions, 2026-12-11). A pull request runs the fast tier: Linux with GCC and Clang, the sanitizers, every SameBoy comparison in release, the build without hacks, 32-bit PowerPC under QEMU and a light Windows build. The full tier, with macOS, s390x, 32-bit ARM and every preset on every target, runs on each push to `main`, on the nightly run, and on a pull request that touches the CMake build (but for the test lists and bench under `tests/`), `.github/` or `tools/` or that carries the label `full-ci`; add that label when a change may behave differently on another byte order, data model or compiler. The SameBoy comparisons run under the sanitizers only in the full tier, so undefined behaviour that only they reach is first seen on `main`. The macOS job runs in a workflow of its own, "CI macOS" (`.github/workflows/ci-macos.yml`), with the same steps and on the same events; it is read by hand, opens no issue and stops no merge (maintainer's decision, 2026-12-11). A pull request of Markdown only runs the format check alone; `docs/ROADMAP.md` does not count as Markdown here, since the build reads the active phase from it.
- **ROM reports** (`make rom-report`; `tests/roms/reports/`; `tools/rom-report/rom_report.py`; maintainer's decisions, 2026-12-11 and 2026-12-12): a report shows how much of a published suite gb-c passes: GBEmulatorShootout's tests, Blargg's, Mooneye's and Mealybug Tearoom's suites, and those the maintainer adds from gb-cycle's reports (the acid tests, AGE, Ashiepaws' ROMs, Gambatte, gbmicrotest, little-things-gb, MagenTests, mbc3-tester, nitro2k01's ROMs, rtc3test, SameSuite, TurtleTests, wilbertpol's Mooneye). Each is a curated list of rows, a ROM on a model written as it is called (`DMG-B`, `DMG-C`, `MGB`, `SGB`, `CGB-E`), in the order and on the models the maintainer lists, never every model a test list registers. `make rom-report` (or `make rom-report REPORT=blargg`) writes `reports/<report>/test-report.md` and `index.html`, in a folder git ignores. A row has one of three states: passed, not passed, or not a test. A ROM that waits for a model (CGB, AGB, SGB), a ROM no test list registers yet (`not registered`: gb-c has not run it, so the row says nothing of the core), a known failure, a held-out ROM and a test skipped for a missing asset are rows not passed, with the reason in the `info` column, and the total stays the list's. The count is the rows that do not fail, passed or not a test, over every row shown, as gb-cycle's reports count theirs, so the two compare figure by figure (maintainer's decision, 2026-12-12). A row with `disabled = true` stays in the list as inventory and out of the report: not run, not shown, not counted, with a `comment` that says why; it is the maintainer's to set, not a way to hide a failure. A list says what is shown, not how a ROM is run: the detector, the reference and the budget stay in the test lists, and a row finds its tests by its source, path and model. The workflow "ROM reports pages" (`.github/workflows/rom-reports-pages.yml`) publishes them with GitHub Pages on each push to `main`, at https://pakitovic.github.io/gb-c/; it is outside the red-`main` rule. The CI job "ROM reports" runs the same script and writes the table to the run's summary; it turns red only when a test leaves its noted result or a list is wrong (a row with no test and no reason, a reason on a row a test now runs, a ROM of a whole suite that no row names). A phase that adds a model drops `missing` from the rows it now runs. A row not passed is a count, not a licence: the anti-hack rules decide what may be made to pass, and a held-out ROM stays not run until its phase closes.
- **A red `main` blocks merges.** A failed full run on `main` opens the issue "CI: main is red", and a failed nightly run "CI: the nightly run is red"; the next green run closes it. While either is open, no pull request that changes code is merged, except the one that fixes it. Check for them before merging. The macOS workflow is outside this rule.
- **Never push or open PRs without the maintainer's explicit permission.**
- No AI attribution of any kind: commits are authored and committed as the maintainer (never as Claude), no Co-Authored-By trailers, no "Generated with" footers or session links in PR descriptions.

## Git conventions

- **Branch names in English**, format `<type>/<short-slug>`:

| Prefix | For |
|---|---|
| `feat/` | New functionality |
| `fix/` | Bug fix |
| `refactor/` | Internal change without behaviour change |
| `chore/` | Tooling, dependencies, configuration |
| `docs/` | Documentation only |

  Example: `feat/sm83-alu-flags`.
- **Commit messages in English**, imperative mood, `<type>: <summary>` (e.g. `fix: delay TIMA reload by one M-cycle`). The body explains the why and cites the hardware source.
- **Clean up after a merge.** Once a PR is merged on GitHub, the session that worked on it in a local clone (above all on the maintainer's Mac, in `~/workspace/gb-c` or a sibling worktree such as `~/workspace/gb-c-pr131`) removes what it created there for that PR, so the clone holds no stale branches or worktrees:
  1. Check first: the PR reports `merged`; the local branch's tip is the PR's head commit (a squash merge leaves those commits outside `main`, so this, not `git branch -d`, shows nothing is lost); and `git status` in the worktree shows no changes. If any check fails, stop and ask the maintainer.
  2. Remove the worktree with `git worktree remove <path>` (its build directories go with it), then the branch with `git branch -D <branch>`, then run `git worktree prune` and `git fetch --prune`.
  3. Leave the main clone on `main`, up to date: `git switch main && git pull --ff-only`, unless it has changes of its own, which are reported, never discarded.

  Never delete unmerged work, a branch or worktree another thread is still using, or anything the session did not create. The asset cache (`~/.cache/gb-c-assets`) stays.

  A project thread that runs a Remote Control session on the maintainer's Mac leaves a worktree there (`~/.claude/worktrees/gb-c/<name>`, on a `claude/...` branch) and a "Local session (from a project)" in the desktop app. When the thread's work on the Mac ends, that session archives itself and removes its worktree and branch, with the same checks: the branch's commits are already in `main` or in a merged PR, and `git status` shows no changes.

## Working with Claude Code Projects (or any parallel agents)

- **One thread at a time by default.** Parallelise only with the maintainer's explicit permission and only for independent, low-risk tasks.
- **Active phase only.** The active phase is stated at the top of `docs/ROADMAP.md`. No work ahead of it.
- **One small task per thread**, tied to a specific criterion of the phase gate, with an objective definition of done.
- **Report when finished:** which criterion it advances, which tests prove it, what is pending and any open questions.
- **Closing a phase is the maintainer's decision**, not the agent's.
- The instructions to paste into the project are in `docs/PROJECT_INSTRUCTIONS.md`.

## Planned layout

```text
include/gb/      Public API (a single entry header)
src/core/        Portable core: cpu, bus, ppu, timer, dma, apu, cart
src/frontends/   sdl3, libretro, bsnes-plugin (outside the core)
tests/           Runner, unit tests and ROM-test lists
docs/            ROADMAP.md, hardware notes and decisions
```

## References

- Pan Docs — https://gbdev.io/pandocs/
- GBEDG — https://hacktix.github.io/GBEDG/
- Game Boy: Complete Technical Reference (Gekkio)
- SameBoy — https://github.com/LIJI32/SameBoy
- docboy — https://github.com/Docheinstein/docboy
- GBE+ — https://github.com/shonumi/gbe-plus
- mGBA — https://github.com/mgba-emu/mgba
- Gearboy — https://github.com/drhelius/Gearboy
- Mesen2 — https://github.com/SourMesen/Mesen2
- Gambatte (gambatte-core) — https://github.com/pokemon-speedrunning/gambatte-core
- TPP1 specification — https://github.com/TwitchPlaysPokemon/tpp1
- SingleStepTests SM83 — https://github.com/SingleStepTests/sm83

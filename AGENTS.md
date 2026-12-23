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
7. **Line budget per subsystem** (excluding tests). Exceeding it means stopping to review the design before continuing. The figures, one row per subsystem with the decision that set it, live in `tools/checks/line_budgets.toml`, and CI checks them in the format job with `tools/checks/line_budgets.py`, which prints the table. A line is a physical line, as `wc -l` counts it. Each unit's header counts with its `.c` file, as `cpu.h` always has with `cpu.c`; `src/core/core.h`, which assembles `gb_core_t` from them, `gb.c`, the public API's glue, and `power_on.h`, which holds only the power-on RAM's seed, count towards no row (maintainer's decision, 2026-12-10), nor do the public headers that are the API itself, `gb.h` and `gb_persist.h` (maintainer's decision, 2026-12-16), while a library's own header counts with it (`gb_audio.h`, `gb_sgb.h`, `gb_link.h`). Nothing else is added to `core.h`, and a new unit gets a header of its own and a row: the check fails on a C file under `src/` or `include/` that no row counts. The cartridge is counted per file, not as one total, so that each new board adds a file without stretching the others; its files live in `src/core/cart/` (maintainer's decisions, 2026-12-10; `docs/research/phase-10.md`, D8, D17). Every row is strict, and the check fails when one is exceeded, but for the SDL3 player's, the headless mode's and the linked pair's, which are indicative: a player for day-to-day use grows with its options and menu, so exceeding one is reported when its phase closes and the maintainer sets the figure again. A figure changes only by the maintainer's decision, in a change of that table. How each figure was set is in `docs/ROADMAP-closed.md`, "How the line budgets were set".

8. **Last-resort exception.** A test that stays red after its mechanism has been researched in depth (Pan Docs, GBCTR, hardware tests) and compared against SameBoy, docboy and other open-source emulators may be made to pass with a hack, only with the maintainer's explicit approval, recorded in the phase's decision log. The hack must:
   - be shaped like a mechanism: state the core can hold (a latch, a delay, a phase) and that reacts only to what the hardware sees. Following SameBoy's or docboy's own model of the case is allowed;
   - never detect ROMs, tests or code patterns (rule 3) and never use tables of observed results (rule 2). One scoped exception: SameBoy's own tables for a case it models with no known mechanism, which a phase's dossier names and the maintainer lets in for a registered test that needs one, as phase 15's D18 does for the CGB-E's `NR43` glitch maps (H3; maintainer's decision, 2026-12-20);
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
- **Check the rules a script can check** with `python3 tools/checks/code_rules.py` and `python3 tools/checks/line_budgets.py` (Python 3.11 or later, nothing to install; macOS's own `/usr/bin/python3` is 3.9, so on the Mac use a newer one, such as Homebrew's). The first reads the C of `src/` and `include/` for rules 1 (statement expressions, `typeof`, and `__attribute__` but in the first branch of an `#if` that tests the compiler and has an `#else`), 4 (a load through a cast to a pointer to a type wider than a byte, `*(uint16_t *)p` or `((uint16_t *)p)[i]`), 5 (objects at file scope that are not `const`, or `static` in a function, in `src/core/`), 6 (`malloc` and its kin in the core), 7 (the core includes only the C library headers that need no platform) and 8 (no C++ or Objective-C source), and for `HACK:` comments outside a branch built with `GB_HACKS` (anti-hack rule 8). These are patterns, not a compiler: the reviews still read for what they miss; the second keeps the line budgets (anti-hack rule 7). CI runs both in the format job and fails on any finding. A false positive is silenced at its line with a comment `gb-rules: allow <rule>` and the reason beside it.
- **CI runs in tiers** (`.github/workflows/ci.yml`, "Tiers"; maintainer's decisions, 2026-12-11 and 2026-12-21). A pull request and a push to `main` run the fast tier, which aims at 15 minutes or less (maintainer's decision, 2026-12-22): Linux with GCC, every test in dev and every SameBoy comparison in release; the build without hacks with every test but the comparisons, and the comparisons that guard a hack; Clang's sanitizers on the tests that run no ROM and on the active phase's ROM tests outside docboy's and Gambatte's CGB ones; 32-bit PowerPC built in its three presets, with the tests that run no ROM under QEMU; and a light Windows build. A push to `main` runs nothing when a green run of its pull request, in the fast or the full tier, tested the same files, the same git tree (a pull request's run tests its merge with `main` as `main` stood then), and neither issue on `main`'s CI is open (red, or cut by a time limit); a merge that makes a combination nobody tested runs, and so does any doubt (`.github/scripts/ci-tested-tree.sh`; maintainer's decision, 2026-12-22). The full tier, with s390x, 32-bit ARM, the full Windows jobs and every preset on every target (on the QEMU targets, the ROM tests in the sanitizer preset only, at night too: the plain and C11 presets would repeat the verdict; maintainer's decisions, 2026-12-22 and 2026-12-23), runs on the nightly run, by hand, and on a pull request that carries the label `full-ci`. Most pull requests never carry the label: the fast tier is their CI, and the nightly run checks the other targets after the merge. One that has a reason for it gets it once the review's findings are in it, never while it is a draft, since every push to a labelled pull request runs the whole tier again (`docs/AGENT_WORKFLOW.md`, "Independent review"; maintainer's decision, 2026-12-22). The reason is never which files a change touches, and the pull request's description says which it is: the change touches the CI or the build of another target (a job of the full tier, a toolchain file, `CMakePresets.json`, compiler flags); its result can depend on byte order, integer width or the signedness of `char` (multi-byte reads and writes, the save state, the `.sav` and its footers, shifts and masks on wide integers, `long` or `size_t` arithmetic, `char` used as a number); it is specific to a compiler or platform (an `#if` on either, `__attribute__`, an intrinsic, third-party code built in the tools); or it fixes a failure the nightly run found, which only the full tier checks. The other ROM tests under the sanitizers, every ROM test on PowerPC and the other SameBoy comparisons without hacks run only in the full tier, so undefined behaviour that only such a ROM reaches, a fault only another target shows when it runs a ROM, and such a comparison that only diverges without hacks are first seen in the nightly run, after the merge. The nightly run checks `main` only when it has changed since the last green nightly run; a night without changes runs nothing (`.github/scripts/ci-nightly-due.sh`). The macOS job runs in a workflow of its own, "CI macOS" (`.github/workflows/ci-macos.yml`), with the same steps, only at night (under the same rule) and by hand; it is read by hand, opens no issue and stops no merge (maintainer's decisions, 2026-12-11 and 2026-12-21). A pull request of Markdown only, wherever the files are, runs the format check alone: no Markdown file feeds the build, and the active phase lives in `cmake/GbActivePhase.cmake`; the format job only checks that the roadmap marks that phase `[~]` (`.github/scripts/check-active-phase.sh`; maintainer's decision, 2026-12-16).
- **ROM reports** (`make rom-report`; `tests/roms/reports/`; `tools/rom-report/rom_report.py`; maintainer's decisions, 2026-12-11 and 2026-12-12): a report shows how much of a published suite gb-c passes: GBEmulatorShootout's tests, Blargg's, Mooneye's and Mealybug Tearoom's suites, and those the maintainer adds from gb-cycle's reports (the acid tests, AGE, Ashiepaws' ROMs, Gambatte, gbmicrotest, little-things-gb, MagenTests, mbc3-tester, nitro2k01's ROMs, rtc3test, SameSuite, TurtleTests, wilbertpol's Mooneye). Each is a curated list of rows, a ROM on a model written as it is called (`DMG-B`, `DMG-C`, `MGB`, `SGB`, `CGB-E`), in the order and on the models the maintainer lists, never every model a test list registers. `make rom-report` (or `make rom-report REPORT=blargg`) writes `reports/<report>/test-report.md` and `index.html`, in a folder git ignores. A row has one of three states: passed, not passed, or not a test. A ROM that waits for a model (CGB, AGB, SGB), a ROM no test list registers yet (`not registered`: gb-c has not run it, so the row says nothing of the core), a known failure, a held-out ROM and a test skipped for a missing asset are rows not passed, with the reason in the `info` column, and the total stays the list's. The count is the rows that do not fail, passed or not a test, over every row shown, as gb-cycle's reports count theirs, so the two compare figure by figure (maintainer's decision, 2026-12-12). A row with `disabled = true` stays in the list as inventory and out of the report: not run, not shown, not counted, with a `comment` that says why; it is the maintainer's to set, not a way to hide a failure. A list says what is shown, not how a ROM is run: the detector, the reference and the budget stay in the test lists, and a row finds its tests by its source, path and model. The workflow "ROM reports pages" (`.github/workflows/rom-reports-pages.yml`) publishes them with GitHub Pages on each push to `main`, at https://pakitovic.github.io/gb-c/; it is outside the red-`main` rule. The CI job "ROM reports" runs the same script and writes the table to the run's summary; it turns red only when a test leaves its noted result or a list is wrong (a row with no test and no reason, a reason on a row a test now runs, a ROM of a whole suite that no row names). A phase that adds a model drops `missing` from the rows it now runs. A row not passed is a count, not a licence: the anti-hack rules decide what may be made to pass, and a held-out ROM stays not run until its phase closes.
- **A red `main` blocks merges.** A failed run on `main` (the fast tier) opens the issue "CI: main is red", and a failed nightly run "CI: the nightly run is red"; the next green run closes it. Once the fix of a nightly failure is merged, a manual run of `ci.yml` on `main` with `tier: nightly` closes its issue the same day, instead of the next night. While either is open, no pull request that changes code is merged, except the one that fixes it. Check for them before merging. A run that only a time limit cut, with no failed test in its logs, is not red (`.github/scripts/ci-verdict.sh`): it opens the issue "CI: main was cut by a time limit", or the nightly run's, which blocks no merge, and its cut jobs run again once on their own (`.github/workflows/ci-rerun-cuts.yml`), unless a newer push follows. A test that passes its own limit, or that had been running for more than 30 minutes at the cut, is a failed test, so a hang still blocks but in the last 30 minutes of a job (maintainer's decision, 2026-12-23). The macOS workflow is outside this rule.
- **Never push or open PRs without the maintainer's explicit permission.** The permission is given in writing, once per thread, and then covers that thread's push, pull request and merge under the merge rule of `docs/AGENT_WORKFLOW.md`.
- No AI attribution of any kind: commits are authored and committed as the maintainer (never as Claude), no Co-Authored-By trailers, no "Generated with" footers or session links that an agent writes into a commit or a PR description. The one footer the GitHub connector appends to a PR description on its own is accepted and is not a review finding (maintainer's decision, 2026-12-05).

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
- **Active phase only.** The active phase is set in `cmake/GbActivePhase.cmake`, which `docs/ROADMAP.md` links and `CLAUDE.md` brings in. No work ahead of it.
- **One small task per thread**, tied to a specific criterion of the phase gate, with an objective definition of done.
- **Report when finished:** which criterion it advances, which tests prove it, what is pending and any open questions.
- **Closing a phase is the maintainer's decision**, not the agent's.
- The instructions to paste into the project are in `docs/PROJECT_INSTRUCTIONS.md`.
- **How agents work day to day** (permissions, independent review, the merge rule, the maintainer's Mac, held-out discipline, differences from SameBoy) is in `docs/AGENT_WORKFLOW.md`. It is mandatory, like this file.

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

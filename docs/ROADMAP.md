# gb-c roadmap

Each phase has a scope, deliverables and a **gate**: objective criteria that must be met before the next phase starts. A phase is not closed because it "seems to work", but because it passes its gate.

States: `[ ]` pending · `[~]` in progress · `[x]` closed

> **Active phase:** the one `cmake/GbActivePhase.cmake` sets, the single source the build and the agents read it from (maintainer's decision, 2026-12-16); here it is the phase marked `[~]`, which the format job checks against that file. Work only happens in the active phase. The maintainer changes it when a gate is passed.

Every phase follows the cycle in `AGENTS.md`: research dossier → development → dossier review → held-out run.

---

## Phase 0 — Foundations without emulation `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 0.

---

## Phase 1 — The test bench before the emulator `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 1.

---

## Phase 2 — SM83 CPU in isolation `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 2.

---

## Phase 3 — Bus, memory map, timer and interrupts `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 3.

---

## Phase 4 — DMG PPU with Pixel FIFO `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 4.

---

## Phase 5 — DMG OAM corruption bug `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 5.

---

## Phase 6 — Joypad and STOP `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 6.

---

## Phase 7 — Mappers and `.sav` `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 7.

---

## Phase 8 — DMG APU `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 8.

---

## Phase 9 — SDL3 frontend `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 9.

---

## Phase 10 — Uncommon DMG mappers `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 10.

---

## Phase 11 — Save states `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 11.

---

## Phase 12 — Models and revisions `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 12.

---

## Phase 13 — SGB and SGB2 `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 13.

---

## Phase 14 — Game Link `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 14.

---

## Phase 15 — CGB `[~]`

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
- [x] Every CGB model: the state round trip of phase 11, its SHA-256 the same on all seven CI targets; a state of another model refused. The committed digests of the models before this phase do not change. `cgb-acid2` on the six and three more ROMs on the CGB-E, registered at the closing.
- [x] Every test registered before this phase keeps its verdict.
- [x] `tools/sameboy-compare frames` and `audio` find no difference against SameBoy's CGB-E on Super Mario Bros. Deluxe, with an input script that reaches play and a frame count fixed in the dossier; local, `skipped` in CI and checked on the maintainer's machine (D22). 6,000 frames, no difference.
- [x] Speed, read on the maintainer's machine with the bench: one CGB core in double speed runs above 10x real time, and two linked CGBs in double speed above 5x each (D26). 14.8x one core, 5.5x each of two linked.
- [x] The player: the headless mode's frame and audio hashes match `gb-romtest`'s on CGB ROMs; unit tests of the colour curves against SameBoy's; the CGB models, "Automatic", the colour correction and the borrowed border on a CGB checked on the maintainer's machine against the addendum's checklist. Every line of the checklist passed on 2026-12-23.
- [x] Dossier review done, with every difference from SameBoy noted in it, each with its kind, decided one at a time by the maintainer; difference 9 of phase 14 among them. Nine differences decided while the phase was built and fourteen at the closing.
- [x] **Held-out** tests run at the end (D25): `cgb-acid-hell`; wilbertpol's `-C` tests; three docboy families, `apu/ch4`, `double_speed/hdma` and `double_speed/timers`, chosen by the maintainer after the first run on SameBoy; Prehistorik Man in compatibility mode, Demotronic and one video of each GBVideoPlayer compared with SameBoy's CGB-E on the picture (local, `skipped` in CI); the state round trip on a ROM outside the gate's list. Failures are analysed by mechanism; debugged tests become normal gate tests. Every one passes or matches SameBoy's CGB-E but ten of docboy's, which SameBoy fails too (`docs/research/phase-15.md`, "Step 21: the held-out run").
- [x] `cgb.c` within its 400 lines, `write_land.c` within its 400 and `state_cgb.c` within its row, the CPU, PPU, APU, timer, DMA, bus, serial port and `state.c` within theirs, and the SDL3 player's size reported against its indicative 7,000 (`AGENTS.md`). All within; the player at 7,165 lines, its figure set to 7,500 (2026-12-23).

---

## Later phases (detailed when reached)

One feature per phase, however small. Phases 5–22 were numbered on 2026-12-03 to keep whole numbers in order (old 4b → 5, 5 → 8, 6 → 7, 7 → 9, 8 → 17, 9 → 21, 10 → 22); the documents were updated to match. On 2026-12-10 the DMG uncommon mappers became phase 10 and save states phase 11, the rest moving up by two (maintainer's decision); the documents were updated again. The same day the models and revisions phase (the MGB, DMG-0 and DMG-C) became phase 12 and the SGB phase 13, ahead of the link-port peripherals, which move to 14–17 (maintainer's decision, `docs/research/dmg-revisions.md`, "Decisions of 2026-12-10"); the documents were updated to match. On 2026-12-12 the CGB and the AGB moved ahead of the Four Player Adapter, the Printer and the Camera, which are peripherals that work the same on a DMG and a CGB and touch no CPU, PPU or APU: the Game Link stays phase 14, since the SGB2's link connector needs it, then come the CGB (15), the AGB (16), the Four Player Adapter (17), the Printer (18) and the Camera (19), while infrared, the CGB mappers, the integrations and homebrew keep 20 to 23 (maintainer's decision); the documents were updated to match. On 2026-12-15 a tools phase (a debugger and a server for agents) became phase 23 and homebrew moved to 24 (maintainer's decision).

- **Phase 16 — AGB:** the Game Boy Advance in GB/CGB mode and its boot ROM, and the Game Boy Player, the AGB inside the GameCube's Game Boy Player, which SameBoy models as a bit of the model, `GB_MODEL_GBP_A` (`Core/model.h`), and Gambatte-Speedrun times as a platform of its own; the dossier settles what it changes and whether it enters (maintainer's decision, 2026-12-15). Read for the dossier (2026-12-21; `docs/research/phase-15.md`, "Before step 18", and the comparison of emulators it points to): SameBoy has one AGB, the AGB-A, about 20 places from the CGB-E (the APU's digital mix and wave RAM access, infrared, frame parity, the colour curve, the HDMA collision, less switch bounce), and names `AGB_0`, `AGB_B`, `AGB_E` and `GBP_E` only in comments; the AGB-0 differs from the AGB-A only by its boot ROM, `cgb_agb0_boot.bin`, 2 bytes from `cgb_agb_boot.bin` (vibeEmu, `Agb0`; the same logo fix as the CGB-E's), so it fits as a name or a boot-ROM pairing, not a model; the GBP-A differs from the AGB-A only by having no switch bounce (`Core/joypad.c:8`), which gb-c does not emulate, so in the core it is the AGB-A; vibeEmu and nubo model far less of the AGB than SameBoy (the APU and the boot state), so SameBoy stays the oracle; the AGS's AGB-B and E stay out.
- **Phase 17 — Four Player Adapter (DMG-07)** on the link port, for two to four players, with four cores and the hub in one process (`docs/research/link-performance-notes.md`). Four cores under phase 14's rule ran at 3.4× to 4.2× real time each on the maintainer's machine, around the bare minimum and far from the comfortable 10×, and the cost is the cores themselves, so the phase starts with a profile of one core (`docs/research/phase-14.md`, "Measurements").
- **Phase 18 — Game Boy Printer** on the link port.
- **Phase 19 — Game Boy Camera:** the Pocket Camera cartridge and its sensor, with the image supplied by the frontend.
- **Phase 20 — Infrared:** the CGB infrared port (`RP`), with CGB-to-CGB sessions and IR peripherals such as Pokémon Pikachu 2 GS and the Mystery Gift sender, and the infrared link of HuC1 and HuC3 cartridges, whose LED and receiver phase 10 leaves dark (SameBoy wires both to the same `infrared_callback`), with the receiver's echo of the cartridge's own LED as SameBoy's `ir_run()` models it (`docs/research/phase-10.md`, D22), with their GBKISS protocol and the GBKISS LINK as GBE+ and Shonumi's article model them; and HuC3's tone generator, which phase 10 leaves silent (`docs/research/phase-10.md`, M9, D21). Two CGBs linked by infrared are the most demanding case to run at full speed, since a level read with no shared clock makes the cores meet more often (`docs/research/link-performance-notes.md`).
- **Phase 21 — More cartridge boards:** the boards no earlier phase builds, with the emulator each one follows where SameBoy has none (maintainer's decision, 2026-12-15). Four come first and make the gate: MBC6 (flash) and MBC7 (EEPROM and accelerometer), whose games are CGB-only, then TAMA5 and TPP1. The rest are researched and built one at a time after them, each a step of its own with its own test, in the order the dossier sets, with no promise to reach them all: a board not reached stays listed here for later. The phase is no longer only the CGB's: TAMA5, the Pocket Sonar and the unlicensed boards are DMG cartridges, and TPP1 runs on either.
  - **Oracles.** SameBoy stays the first oracle wherever it models a board (MBC7, TPP1). For a board SameBoy does not model, the oracle is the open-source emulator or emulators that do, read as the table below names them, beside Pan Docs where it has a chapter: an exception to aligning with SameBoy, scoped to those boards (maintainer's decision, 2026-12-15; `AGENTS.md`, "Oracles and their role"). Where two of them disagree, the disagreement is documented and settled with a test, or by the maintainer where no test tells them apart. A board with a single oracle (the Pocket Sonar, BBD, PKJD, Rocket, BHGOS, Vast Fame, Bung/EMS, Poke 2-in-1) says so in the dossier, since nothing checks that oracle. Which emulator models which board was read in their code on 2026-12-15, at SameBoy `ea667ad7`, mGBA `bd002408`, Gearboy `1564f72f`, GBE+ `4db249fe`, docboy `63fba7b0`, Mesen2 `b9fa69dd` and Gambatte (gambatte-core, `5a41a68c`; sinamas's repository holds only a README); BGB and Emulicious are closed and were not read.

    | Board | Kind | Pan Docs | Oracles (what models it) |
    |---|---|---|---|
    | MBC6 | Nintendo, flash, CGB games | "MBC6" | GBE+ (`src/dmg/mbc6.cpp`, Dan Docs "Net de Get"), mGBA, Mesen2, Gearboy; settled between them when the phase is detailed (`docs/research/phase-10.md`, M9) |
    | MBC7 | Nintendo, EEPROM and accelerometer, CGB games | "MBC7" | SameBoy, with docboy's `cgb/docboy/mbc/mbc7/*` as tests |
    | TAMA5 | Bandai, RTC and alarm (Tamagotchi 3, Game de Hakken!! Tamagotchi) | — | mGBA (`src/gb/mbc/tama5.c`), GBE+ (`src/dmg/tama5.cpp`), Gearboy (`src/TAMA5MemoryRule.cpp`), read against each other; its clock counts emulated clocks, as the MBC3's and HuC3's do (phases 7 and 10) |
    | TPP1 | Homebrew, open specification: up to 16 MiB of ROM, RTC, rumble | — | SameBoy (`GB_TPP1`, `Core/mbc.c`) and the specification with its test ROM (TwitchPlaysPokemon/tpp1, `specification.md`, `testrom/`) |
    | Pocket Sonar (MBC1S) | Bandai, sonar | — | GBE+ only (`src/dmg/mmu.cpp`, `mbc1s_*`; Shonumi's article), with the sonar's picture supplied by the frontend, as the camera's is (phase 19) |
    | Wisdom Tree | Unlicensed | "Other MBCs" | docboy (`cartridge/wisdomtree`), mGBA, Gambatte, Mesen2, Gearboy |
    | Sachen MMC1, MMC2 | Unlicensed, with the logo trick that passes the boot ROM's check | — | mGBA (`src/gb/mbc/unlicensed.c`), Gearboy |
    | Hitek, Li Cheng, NT (old and new), Sintax, GGB81 | Unlicensed | — | mGBA, Gearboy |
    | BBD, PKJD | Unlicensed | — | mGBA only |
    | Rocket, BHGOS, Vast Fame (VF001) | Unlicensed | — | Gearboy only |
    | Bung/EMS, Poke 2-in-1 | Unlicensed (a multicart; an MBC3-like board) | — | Gearboy only (`CartridgeBungEMS`, `src/Cartridge.cpp`; `IsPoke2in1()`, `src/MBC3MemoryRule.h`; maintainer's decision, 2026-12-15) |

  - **Open before the dossier.** Most of these boards are not declared by the header (Wisdom Tree is told by its title, as Pan Docs says; the unlicensed boards often carry another board's type), so telling them apart extends the scoped exception to rule 3 that phase 10 gave the cartridge loader, one rule per board with its source and a unit test, and needs the maintainer's decision for each; `cart/board.c` has 240 lines of its 250, so its row is reviewed first. Gearboy tells several unlicensed boards from a database of games, which rule 3 rules out; for those the dossier proposes mGBA's rules from the header, or a choice the frontend makes, never the core. The dossier also studies the GBX footer, 64 bytes appended to a ROM file by whoever dumped or converted it, ending in `GBX!`, which declares the board, its RAM, battery, clock and rumble (mGBA, `src/gb/gb.c`; Mesen2, `Core/Gameboy/GbxFooter.h`): a board the file declares needs no detection, so it fits rule 3, though most dumps carry no footer and it does not replace the loader's rules (maintainer's decision, 2026-12-15). Game Genie and GameShark sit between the cartridge and the console, but every emulator read models them as cheats, not as a device: they stay out of this phase.
- **Phase 22 — Integrations:** first, fuzzing of the core's two doors for outside data, before any host hands it files from other people: `gb_state_load` (phase 11's save states) and the loading of a cartridge and its `.sav` (phase 7's header and battery RAM, phase 10's board detection, the RTC footers), each a small libFuzzer target built with ASan. The targets run every night from a corpus the run keeps, and each failure they find becomes a regression test in the normal suite, with the input that caused it (maintainer's decision, 2026-12-16). Then the libretro core and bsnes plugin in `NO_SFC` mode for SGB and SGB2 via LLE. The plugin is the first host that reads the clock inside the ICD's pixel callback: the core hands a line's 160 pixels over in one batch as mode 3 ends, where SameBoy hands each over as it leaves the FIFO, so the phase measures it with a test and hands them over one at a time (maintainer's decision, 2026-12-13; `docs/research/phase-13.md`, "The differences from SameBoy, one at a time", 16). The libretro core needs access to the live battery-backed RAM (`RETRO_MEMORY_SAVE_RAM`) instead of the `.sav` copy, and keeps its own RTC region, asking for the time, since the core reads no clock (maintainer's decision, 2026-12-07; `docs/research/persistence-layer.md`). It writes and reads SameBoy's BESS footer (`BESS.md`) beside phase 11's native state, for `retro_serialize()` across versions and other emulators (maintainer's decision, 2026-12-10). It publishes the emulated memory map with `RETRO_ENVIRONMENT_SET_MEMORY_MAPS`, so a frontend's achievements (RetroAchievements, through rcheevos), cheats and memory tools read the memory without a copy, as SameBoy's, mGBA's and Gearboy's libretro cores do (maintainer's decision, 2026-12-15).
- **Phase 23 — Tools:** a debugger and a server for agents, both outside the core (maintainer's decision, 2026-12-15). The core gains read-only debug access, which changes no emulated state and no timing, as phase 9's debug switches do (`docs/research/debug-layers.md`), and both tools are built on it. The debugger has a disassembler, breakpoints and watchpoints, step-by-step execution, memory, VRAM, OAM, palette and I/O viewers, a trace and RGBDS's `.sym` files, as SameBoy's (`Core/debugger.c`, `sm83_disassembler.c`, `symbol_hash.c`), Mesen2's, Gearboy's and docboy's command-line one have. The server speaks the Model Context Protocol over `gb-headless`, with tools for execution control, memory, the hardware's state and rewind, so an agent can stop at a frame, read the state and test a hypothesis without a throwaway harness. Gearboy already has one (its README: "MCP server for AI-assisted debugging"). The server comes after the debugger, since it needs the same access; `tools/sameboy-compare` keeps finding where two cores diverge, and the server helps with why.
- **Phase 24 — Homebrew:** 3DS, Switch, Wii U; performance measurement and compile-time configurable precision.

Each will be detailed with scope, deliverables and gate **only once the previous one is closed**.

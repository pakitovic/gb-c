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

## Phase 15 — CGB `[x]`

Closed. Scope, deliverables and gate: `docs/ROADMAP-closed.md`, phase 15.

---

## Phase 16 — AGB `[~]`

**Scope:** the Game Boy Advance in GB/CGB mode and its boot ROM, and the Game Boy Player, the AGB inside the GameCube's Game Boy Player, which SameBoy models as a bit of the model, `GB_MODEL_GBP_A` (`Core/model.h`), and Gambatte-Speedrun times as a platform of its own; the dossier settles what it changes and whether it enters (maintainer's decision, 2026-12-15). Read for the dossier (2026-12-21; `docs/research/phase-15.md`, "Before step 18", and the comparison of emulators it points to): SameBoy has one AGB, the AGB-A, about 20 places from the CGB-E (the APU's digital mix and wave RAM access, infrared, frame parity, the colour curve, the HDMA collision, less switch bounce), and names `AGB_0`, `AGB_B`, `AGB_E` and `GBP_E` only in comments; the AGB-0 differs from the AGB-A only by its boot ROM, `cgb_agb0_boot.bin`, 2 bytes from `cgb_agb_boot.bin` (vibeEmu, `Agb0`; the same logo fix as the CGB-E's), so it fits as a name or a boot-ROM pairing, not a model; the GBP-A differs from the AGB-A only by having no switch bounce (`Core/joypad.c:8`), which gb-c does not emulate, so in the core it is the AGB-A; vibeEmu and nubo model far less of the AGB than SameBoy (the APU and the boot state), so SameBoy stays the oracle; the AGS's AGB-B and E stay out.

The dossier is written and its five questions are decided (maintainer's decisions, 2026-12-24; `docs/research/phase-16.md`, "The questions, as decided"): one model, the AGB-A; the AGB-0 is its boot ROM and the Game Boy Player does not enter; where a dump of a real GBA contradicts SameBoy, gb-c follows the hardware if there is a mechanism and a registered test that needs it; the `NR43` glitch of the AGB stays out, but for writes with bit 7 clear, which Shantae's sound needs (maintainer's decision, 2026-12-26).

**Depends on phase 15:** the CGB-E, which the AGB is but for the differences below, and the model asked by family where each mechanism lives.

**Deliverables**
- Research dossier `docs/research/phase-16.md`, reviewed by the maintainer.
- The model predicates in a unit of their own, `src/core/model.c`, with a strict row of 120 lines, "D or later" told apart from "exactly D or E"; a refactor with no behaviour change (step 1).
- `GB_MODEL_AGB_A`, with `cgb_agb_boot.bin` and `cgb_agb0_boot.bin` fetched from the pinned source with SHA-256, never stored; the handoff with no boot ROM; `RP` and `$FEA0`–`$FEFF` (step 2).
- A battery RAM detector in `gb-romtest` and the lists on `agb-a`: AntonioND's `gbc-hw-tests` at a pinned commit, with its dumps from a GBA and a GBA SP, Mooneye, AGE, SameSuite and Gambatte's `_gba.png` pictures (step 3).
- The AGB's APU: the wave RAM lock and `NRx4` (step 4), and the digital mix in the audio module (step 5).
- The OAM DMA collision and the repeated frame (step 6; OAM DMA and HDMA from `$E000` up stay as SameBoy has them, maintainer's decision, 2026-12-24), the `TAC` write glitch (step 7) and the LCD's turning off one cycle later, if its mechanism is found (step 8).
- The SDL3 player's "AGB-A" under "Model" (maintainer's decision, 2026-12-24) and the AGB's colour curve; the ROM reports' AGB rows (step 9).

**Gate** (the evidence, criterion by criterion: `docs/research/phase-16.md`, "Closing review")
- [x] The predicates' refactor leaves every registered test, comparison and state digest unchanged.
- [x] Mooneye `boot_regs-A`, `boot_div-A` and `boot_hwio-C`, and whichboot, with the boot ROM and from the post-boot state; no trace divergence from SameBoy's AGB on the boot ROM, with a CGB and a DMG cartridge, and on Blargg `cpu_instrs`.
- [x] Every Mooneye, AGE and SameSuite ROM verified on an AGB, or that SameBoy's AGB passes, passes; the rest are analysed in the dossier.
- [x] Gambatte's 17 `_gba.png` pictures.
- [x] SameSuite `channel_1_freq_change_timing-A`, and a unit test that turns red for each APU difference of the dossier's M3.
- [x] `tools/sameboy-compare audio` finds no difference from SameBoy's AGB on Blargg's `cgb_sound` singles.
- [x] `gbc-hw-tests` with GBA dumps: each ROM passes or is analysed; `tac_set_enabled` and `tac_set_everything` match to the byte.
- [x] Shantae: `tools/sameboy-compare frames` and `audio` find no difference from SameBoy's AGB; local, `skipped` in CI and checked on the maintainer's machine.
- [x] The state round trip on the AGB, its SHA-256 the same on every CI target; no earlier model's committed digest changes.
- [x] Every test registered before this phase keeps its verdict.
- [x] The player's AGB, checked on the maintainer's machine.
- [x] Dossier review done, with every difference from SameBoy noted in it, each with its kind, decided one at a time by the maintainer.
- [x] **Held-out** tests run at the end: `gbc-hw-tests`' SP dumps of `interrupts/`, `lcd/mode2/`, `lcd/mode3/` and `lcd/lcd_frame_timings/ly_equals_lyc/`; wilbertpol's `boot_regs-A`; the state round trip on a ROM outside the gate's list; one of the two Zelda Oracle games against SameBoy's AGB (local, `skipped` in CI). Run on 2026-12-26: 50 of 64 passed, 13 more once given the frames they need, and one fails as SameBoy does ("Step 10: the held-out run").
- [x] Every row of `tools/checks/line_budgets.toml` within its figure.

---

## Later phases (detailed when reached)

One feature per phase, however small. Phases 5–22 were numbered on 2026-12-03 to keep whole numbers in order (old 4b → 5, 5 → 8, 6 → 7, 7 → 9, 8 → 17, 9 → 21, 10 → 22); the documents were updated to match. On 2026-12-10 the DMG uncommon mappers became phase 10 and save states phase 11, the rest moving up by two (maintainer's decision); the documents were updated again. The same day the models and revisions phase (the MGB, DMG-0 and DMG-C) became phase 12 and the SGB phase 13, ahead of the link-port peripherals, which move to 14–17 (maintainer's decision, `docs/research/dmg-revisions.md`, "Decisions of 2026-12-10"); the documents were updated to match. On 2026-12-12 the CGB and the AGB moved ahead of the Four Player Adapter, the Printer and the Camera, which are peripherals that work the same on a DMG and a CGB and touch no CPU, PPU or APU: the Game Link stays phase 14, since the SGB2's link connector needs it, then come the CGB (15), the AGB (16), the Four Player Adapter (17), the Printer (18) and the Camera (19), while infrared, the CGB mappers, the integrations and homebrew keep 20 to 23 (maintainer's decision); the documents were updated to match. On 2026-12-15 a tools phase (a debugger and a server for agents) became phase 23 and homebrew moved to 24 (maintainer's decision).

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

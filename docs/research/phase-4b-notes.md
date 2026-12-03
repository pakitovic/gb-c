# Phase 4b pre-research notes — DMG OAM corruption bug

**This is not the phase 4b dossier.** These are notes gathered on 2026-12-03,
while refining phase 4b in `docs/ROADMAP.md`, before phase 4 closed. Nothing
here has been reviewed as a decision. When phase 4b starts, its research
dossier `docs/research/phase-4b.md` confirms each point against its source,
absorbs what holds, and this file is deleted (git history keeps it).

Sources read: Pan Docs `OAM_Corruption_Bug.md`; SameBoy `ea667ad7`
(`Core/memory.c`, `GB_trigger_oam_bug*`; `Core/display.c`, mode 2
`accessed_oam_row`); docboy `63fba7b` (`bus/oambus.tpp`,
`tests/config/dmg.json`); c-sp v7.0 (`blargg/game-boy-test-roms-howto.md`);
GBEmulatorShootout (`testroms/blargg.py`); gb-cycle `docs/hardware/PPU.md`,
`docs/TODO.md` (lessons only).

## Notes

- SameBoy and docboy model more than Pan Docs: SameBoy changes the read formula by row (`$20`, `$40`, `$60`) and model, and picks "the DMGs that output zeros" for a case that is non-deterministic on its author's unit; docboy distinguishes cases by the low bits of the CPU address and by row `$9C`. The two models disagree with each other and with Pan Docs' "the address has no effect".
- SameBoy also corrupts on reads while OAM is read-blocked but not write-blocked (rows `0` and `$A0`, at the mode 2 edges); Pan Docs and gb-cycle limit the bug to mode 2. To settle with a test.
- Open since phase 2: whether the untimed `[PC]` reads on `HALT` and `STOP` entry trigger the bug (`docs/research/phase-2.md`, D6, D7).
- Open in SameBoy: corruption during OAM DMA ("Todo") and the T-cycle of the trigger inside the M-cycle ("Todo: test T-cycle timing"); docboy needs the value written one T-cycle earlier for row 0.
- Pan Docs: `POP` and `RET` trigger three times, not four; a `PUSH` write and its IDU cycle in the same M-cycle behave as one write.
- gb-cycle kept `oam_bug` green against shootout screenshots with no independent oracle comparison (`docs/TODO.md`, `OAM-CORRUPTION-ORACLE`); lesson only.

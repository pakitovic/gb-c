# Phase 5 pre-research notes — DMG OAM corruption bug

**This is not the phase 5 dossier.** These are notes gathered on 2026-12-03,
while refining phase 5 in `docs/ROADMAP.md`, before phase 4 closed. Nothing
here has been reviewed as a decision. When phase 5 starts, its research
dossier `docs/research/phase-5.md` confirms each point against its source,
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
- Open since phase 2: the address on the bus during `JR`'s internal (IDU) cycle. GBCTR writes "PCH"; SameBoy (`sm83_cpu.c:675`) and docboy put PC there, and so does gb-c (`docs/research/phase-2.md`, D4). It only matters for the bug when code runs from `$FExx`, where PC is in `$FE00-$FEFF` and "PCH" (`$00FE`) is not. To settle with a test, or record as unobservable, when the IDU trigger lands.
- Open in SameBoy: corruption during OAM DMA ("Todo") and the T-cycle of the trigger inside the M-cycle ("Todo: test T-cycle timing"); docboy needs the value written one T-cycle earlier for row 0.
- Pan Docs: `POP` and `RET` trigger three times, not four; a `PUSH` write and its IDU cycle in the same M-cycle behave as one write.
- gb-cycle kept `oam_bug` green against shootout screenshots with no independent oracle comparison (`docs/TODO.md`, `OAM-CORRUPTION-ORACLE`); lesson only.
- A commercial case, found by the phase 4 held-out run (`docs/research/phase-4.md`, "Held-out run"): Alleyway (local ROM) runs `INC BC` with BC = `$FEDF` at `$0FBB` in mode 2 (LY 29) at frame 3245 from power-on; SameBoy corrupts OAM row 8 exactly as Pan Docs' write formula gives (a = `$0820`, b = `$A020`, c = `$0818`, the other three words copied from row 7), and the picture changes on lines 29-30. A candidate frame-by-frame check for this phase, with `JOYP` (phase 6) in place or patched.
- A test case from the phase 4 held-out run: AGE `oam/oam-write-dmgC` writes OAM with `LD [HL+],A` at mode 2 edges. At instruction 2,265,967 from power-on (HL = `$FE08`, LY 1, mode 2) SameBoy copies row 1 over row 0 (`oam_bug_secondary_read_corruption`, `Core/memory.c:111-123`) and gb-c does not; SameBoy still fails the test with gb-c's final registers (B=0 C=107 D=20 E=6 H=152 L=16), so passing it may need more than SameBoy's model. Its reference revision is DMG-C. It is registered `EXPECT fail` (`tests/roms/age.cmake`, phase 4 closing): if this phase makes it pass or change verdict it turns red, and its `EXPECT` is removed or revisited.

# Hacks register

Every hack in gb-c is listed here (`AGENTS.md`, anti-hack rule 8). A hack is
the last resort: allowed only after the mechanism has been researched in
depth and compared against SameBoy, docboy and other open-source emulators,
and only with the maintainer's explicit approval. This register exists so
that someone can remove each hack once the real mechanism is understood.

**Current hacks: 1** (H1).

## Template

Copy this block for each new hack, newest last.

```markdown
### H<n>. <short name>

- **Where:** `<file>:<function>` (the code carries a `HACK:` comment).
- **Motivating test:** `<test name>` (never a held-out test before its phase closes).
- **Approved:** <date>, by the maintainer; decision log of `docs/research/phase-<N>.md`.
- **Behaviour:** what the hack does, in hardware terms (latch, delay, phase).
- **Source it follows:** SameBoy `<file:line>` / docboy `<file:line>` / none.
- **What was tried:** the mechanisms considered and why each failed.
- **Emulators read:** SameBoy, docboy, …, with what each does.
- **Guard test:** the test that turns red if the hack is removed.
- **What would remove it:** the evidence or experiment that would explain the mechanism.
```

### H1. LCDC.1 cleared one clock early during an object fetch or at pixel 0

- **Where:** `src/core/ppu.c:gb_ppu_obj_clear_lands_early`, used by
  `src/core/bus.c:land_write` (both carry a `HACK:` comment).
- **Motivating test:** Mealybug `m3_lcdc_obj_en_change` and
  `m3_lcdc_obj_en_change_variant`, phase 4 held-out tests moved to the gate
  by the maintainer's decision so that this could be modelled.
- **Approved:** 2026-12-04, by the maintainer; decision log of
  `docs/research/phase-4.md`.
- **Behaviour:** a DMG `LCDC` write reaches the PPU in two steps, 2 clocks
  before its M-cycle (the old value with the new bit 0) and 1 clock before
  (the whole value) (`phase-4.md`, D8). Clearing `LCDC.1` lands with the
  first step instead of the second when, at that clock, an object is being
  fetched (from the fetch's first dot until its high tile byte is read,
  and not for an object stacked at the X of one fetched since the last
  pixel left, as SameBoy's `during_object_fetch`) or the pixel about to
  leave is pixel 0. In the first case it aborts the fetch one clock
  earlier (`phase-4.md`, D8, the object fetch abort). The pixel 0
  condition is not limited to mode 3: `x_pos` is 0 after a reset too, as
  SameBoy's `position_in_line` can be, but nothing reads `LCDC.1` at that
  clock outside mode 3, so it is invisible in both.
- **Source it follows:** SameBoy `ea667ad7`, `Core/sm83_cpu.c:218-235`
  (`GB_CONFLICT_DMG_LCDC`): it clears `GB_LCDC_OBJ_EN` from the earlier
  write when `position_in_line == 0` (all models but the MGB) or
  `during_object_fetch`. SameBoy leaves the MGB out of the pixel 0 case
  (`gb->model != GB_MODEL_MGB`, `sm83_cpu.c:230`): gb-c emulates only the
  DMG-B today, and phase 15 (MGB) must follow that exclusion. Its comment: "LCDC.1 is very nasty because it is
  read both by the FIFO when popping pixels, and the object-fetching state
  machine, and both behave differently when it comes to access conflicts.
  Hacks ahead."
- **What was tried:** the fetch abort alone (SameBoy `memory.c:1551-1557`)
  leaves `m3_lcdc_obj_en_change` 2 pixels off and `_variant` 18 off
  (98 before); adding the early clear during a fetch leaves both 2 pixels
  off; adding the pixel 0 case passes both. No hardware explanation of why
  the two readers see the clear at different clocks was found in Pan Docs,
  GBCTR or the dossier's sources.
- **Emulators read:** SameBoy (the model above, which passes both Mealybug
  tests: SameBoy's `GB_MODEL_DMG_B` matches their `*_dmg_blob.png`
  references, so the DMG-B rule of `AGENTS.md` is met); docboy passes both too (GBEmulatorShootout) with its own
  T-cycle PPU, not yet compared case by case.
- **Guard test:** `sameboy_frames_objects-lcdc1-2`, `-3` and `-e14` to
  `-e20` turn red without the fetch case, and so does Mealybug
  `m3_lcdc_obj_en_change_variant`; `-e16` to `-e20` and both Mealybug
  tests without the pixel 0 case. `-p21` to `-p30` turn red if stacked
  objects are not left out.
- **What would remove it:** a T-cycle account of where the object fetch
  and the pixel mixer sample `LCDC.1` (for example from docboy's model or
  a die-level reading of the DMG PPU) that yields both cases as one
  latch timing.

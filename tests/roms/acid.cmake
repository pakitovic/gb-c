# dmg-acid2 in the phase 4 gate, rung 1: functional raster
# (docs/ROADMAP.md; docs/research/phase-4.md, "ROM test lists").
#
# It draws a face that only comes out right when the background, window,
# objects, their priorities and the LCDC bits are drawn as the hardware
# draws them, and needs no T-cycle timing (c-sp v7.0,
# dmg-acid2/game-boy-test-roms-howto.md). It ends with LD B,B; the last
# complete frame is judged (phase-4.md, D3).
#
# Budget: the shootout's runtime, 1.5 s, in frames (phase-4.md, D3).
#
# PHASE 4: pending (pending.cmake) until the functional raster lands.
#
# Phase 12 runs it on every model (docs/ROADMAP.md, phase 12 gate): it
# needs no timing, so no revision changes its face. On the DMG-0 it is
# held-out (models.cmake; docs/research/phase-12.md, D24). Phase 13 adds
# the SGB (docs/ROADMAP.md, phase 13 gate), judged on the Game Boy's own
# 160x144 shades (docs/research/phase-13.md, D12).

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (c-sp
# v7.0, dmg-acid2/game-boy-test-roms-howto.md).
set(gb_acid_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(dmg-acid2 PHASE 4
  SOURCE game-boy-test-roms
  ROM dmg-acid2/dmg-acid2.gb
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 90
  REFERENCE dmg-acid2/dmg-acid2-dmg.png PALETTE ${gb_acid_palette}
  MODELS dmg-0 dmg-c mgb sgb
  LABELS gate rung1)

# On the DMG-0 from its own boot ROM, held-out (phase-12.md, D24;
# models.cmake, GB_ROM_MODEL_OWN): the boot ROM's 334 frames over the
# budget above.
gb_rom_test(dmg-acid2@dmg-0 PHASE 12
  SOURCE game-boy-test-roms
  ROM dmg-acid2/dmg-acid2.gb
  MODEL dmg-0 BOOT_ROM dmg0-boot-rom
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 424
  REFERENCE dmg-acid2/dmg-acid2-dmg.png PALETTE ${gb_acid_palette}
  LABELS held-out model-dmg-0)

# The same run with --hashes (docs/research/phase-9.md, D20): its last
# frame is the one the test above validates, so its frames digest is
# pinned here. It changes only if a frame of this run changes, which the
# phase 9 hash comparisons would then report too; it was taken from
# gb-romtest itself (19 complete frames before LD B,B), and the test
# above with its own verdict, run with --hashes, must still pass. The
# blank frames before the boot ROM's picture hold GB_PIXEL_LCD_OFF since
# phase 9's second step (docs/research/phase-9.md, D29).
gb_rom_test(dmg-acid2_hashes PHASE 9
  SOURCE game-boy-test-roms
  ROM dmg-acid2/dmg-acid2.gb
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 90
  REFERENCE dmg-acid2/dmg-acid2-dmg.png PALETTE ${gb_acid_palette}
  HASHES)
set_tests_properties(dmg-acid2_hashes PROPERTIES PASS_REGULAR_EXPRESSION
  "frames-sha256: 6cae3ba8437b0754734e5ec07cc1841adbf19c937f8bb4ef5f39e1af318cb5cb \\(19 frames\\)(.|\n)*verdict: pass")

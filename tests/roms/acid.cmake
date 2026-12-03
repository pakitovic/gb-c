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

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (c-sp
# v7.0, dmg-acid2/game-boy-test-roms-howto.md).
set(gb_acid_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(dmg-acid2 PHASE 4
  SOURCE game-boy-test-roms
  ROM dmg-acid2/dmg-acid2.gb
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 90
  REFERENCE dmg-acid2/dmg-acid2-dmg.png PALETTE ${gb_acid_palette}
  LABELS gate rung1)

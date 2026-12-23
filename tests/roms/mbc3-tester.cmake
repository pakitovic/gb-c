# HyperHacker's MBC3 Bank Tester in the phase 10 gate (docs/ROADMAP.md,
# phase 10; docs/research/phase-10.md, D14): a 4 MiB ROM (header $11, no
# RAM) that draws one tile per ROM bank it reaches, up to 255 with an
# MBC30 and 128 with a plain MBC3. Its header makes it an MBC30 by
# SameBoy's rule, a ROM over 2 MiB (M2, D9).
#
# The test loops forever (c-sp v7.0, mbc3-tester/game-boy-test-roms-howto.md:
# "can be checked after first 40 frames"), but its picture does not stay:
# about every 140 frames it turns the LCD off and redraws its tiles over
# some 40 frames, so a frame inside a redraw fails. The judged frame, the
# last complete frame of 700, sits inside a settled window both with no
# boot ROM, as here (windows 620-720), and with the official boot ROM
# (670-760), whose start shifts the phase. Measured for this list's review
# (PR #145) with SameBoy's MBC30 rules on gb-c and against SameBoy
# ea667ad7 (GB_MODEL_DMG_B) by sameboy-compare frames, which found no
# difference in 600 frames.

# Reference palette (phase-4.md, D2), shades 0 to 3 (the howto above).
set(gb_mbc3_tester_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(mbc3-tester PHASE 10
  SOURCE game-boy-test-roms
  ROM mbc3-tester/mbc3-tester.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 700
  REFERENCE mbc3-tester/mbc3-tester-dmg.png
  PALETTE ${gb_mbc3_tester_palette}
  LABELS gate)

# On the CGB-E, for the mbc3-tester ROM report: the same frame of the same
# run. PHASE 15 (docs/research/phase-15.md, "Step 21: the report rows").
# c-sp's mbc3-tester-cgb.png has #7BFF4A where the how-to beside it, the
# boot ROM and SameBoy have #7BFF31, so the reference is that picture with
# the how-to's colour (references/make_references.py).
gb_rom_test(mbc3-tester@cgb-e PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-e
  ROM mbc3-tester/mbc3-tester.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 700
  REFERENCE "${CMAKE_CURRENT_SOURCE_DIR}/references/mbc3-tester-cgb.png"
  COLOURS replicate
  LABELS gate model-cgb-e)

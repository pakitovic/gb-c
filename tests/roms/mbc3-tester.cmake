# HyperHacker's MBC3 Bank Tester in the phase 10 gate (docs/ROADMAP.md,
# phase 10; docs/research/phase-10.md, D14): a 4 MiB ROM (header $11, no
# RAM) that draws one tile per ROM bank it reaches, up to 255 with an
# MBC30 and 128 with a plain MBC3. Its header makes it an MBC30 by
# SameBoy's rule, a ROM over 2 MiB (M2, D9).
#
# The test loops forever and draws its result once (c-sp v7.0,
# mbc3-tester/game-boy-test-roms-howto.md: "can be checked after first 40
# frames"). It is judged on the last complete frame of 600 frames, the
# ten seconds after which SameBoy ea667ad7 (GB_MODEL_DMG_B) was measured to
# match the DMG picture when the dossier was written; any frame after the
# picture settles gives the same verdict.

# Reference palette (phase-4.md, D2), shades 0 to 3 (the howto above).
set(gb_mbc3_tester_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(mbc3-tester PHASE 10
  SOURCE game-boy-test-roms
  ROM mbc3-tester/mbc3-tester.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 600
  REFERENCE mbc3-tester/mbc3-tester-dmg.png
  PALETTE ${gb_mbc3_tester_palette}
  LABELS gate)

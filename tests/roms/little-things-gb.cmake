# little-things-gb (pinobatch), from c-sp v7.0: Telling LYs, gate criterion
# 5 of phase 6 (docs/ROADMAP.md; docs/research/phase-6.md, "ROM test
# lists").
#
# Telling LYs shows where in the frame each of the eight buttons was
# pressed, from the LY its joypad interrupt reads, and passes once all
# eight are pressed with enough variety: at least 5 bits differ between
# the AND and the OR of the eight LYs (tellinglys/src/main.z80, "Fewer than
# 5 bits of entropy"). An emulator that raises the interrupt at the same
# point of every frame fails it, as gb-cycle did (phase-6.md, "Pitfalls").
#
# The input script is docboy's (tests/config/dmg.json, D7): the eight
# buttons pressed one after the other, the first at 2,621,440 clocks from
# $0100, each released 1,310,720 clocks after its press. No boot ROM, as
# docboy runs it. The result is a picture: c-sp's tellinglys-dmg.png,
# judged on the last complete frame of an 800-frame budget (phase-4.md,
# D3). SameBoy matches it at 50,000,000 clocks, about 712 frames (D7);
# 5 seconds after the last press is enough (c-sp,
# little-things-gb/game-boy-test-roms-howto.md, "Exit Condition").
#
# PHASE 6: a gate test (criterion 5) since the joypad landed.

set(gb_little_things_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(little-things-gb-tellinglys PHASE 6
  SOURCE game-boy-test-roms
  ROM little-things-gb/tellinglys.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 800
  REFERENCE little-things-gb/tellinglys-dmg.png
  PALETTE ${gb_little_things_palette}
  INPUTS 2621440:a:press 3932160:a:release
         6553600:b:press 7864320:b:release
         9175040:start:press 10485760:start:release
         11796480:select:press 13107200:select:release
         14417920:left:press 15728640:left:release
         17039360:right:press 19660800:right:release
         22282240:up:press 23592960:up:release
         24903680:down:press 26214400:down:release
  LABELS gate)

# firstwhite, for the little-things-gb ROM report (tests/roms/reports/
# little-things-gb.toml), registered on 2026-12-14 so the report measures
# it: no gate names it, so it carries no label of its own, as gbmicrotest's
# (gbmicrotest.cmake). It shows whether the first frame after the LCD is
# turned on is drawn white, and passes on every console but the Super Game
# Boy (c-sp v7.0, little-things-gb/game-boy-test-roms-howto.md,
# "firstwhite"). PHASE 4: the LCD's first frame after it is turned on.
#
# From the post-boot state, judged on the last frame of the how-to's half
# second, 30 frames.
gb_rom_test(little-things-gb-firstwhite PHASE 4
  SOURCE game-boy-test-roms
  ROM little-things-gb/firstwhite.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
  REFERENCE little-things-gb/firstwhite-dmg-cgb.png
  PALETTE ${gb_little_things_palette})

# Both on the CGB-E, for the same report: the same runs, against c-sp's
# pictures for the CGB, in the colours of a game with no colour. PHASE 15
# (docs/research/phase-15.md, "Step 21: the report rows").
gb_rom_test(little-things-gb-tellinglys@cgb-e PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-e
  ROM little-things-gb/tellinglys.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 800
  REFERENCE little-things-gb/tellinglys-cgb.png COLOURS replicate
  INPUTS 2621440:a:press 3932160:a:release
         6553600:b:press 7864320:b:release
         9175040:start:press 10485760:start:release
         11796480:select:press 13107200:select:release
         14417920:left:press 15728640:left:release
         17039360:right:press 19660800:right:release
         22282240:up:press 23592960:up:release
         24903680:down:press 26214400:down:release
  LABELS gate model-cgb-e)
gb_rom_test(little-things-gb-firstwhite@cgb-e PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-e
  ROM little-things-gb/firstwhite.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
  REFERENCE little-things-gb/firstwhite-dmg-cgb.png COLOURS replicate
  LABELS gate model-cgb-e)

# The SDL3 frontend's headless mode against gb-romtest (docs/research/
# phase-9.md, D8, D20, D21, D32; cmake/GbHeadlessTest.cmake).
#
# Each ROM runs through gb-romtest --hashes and through the frontend's own
# loop with no window, with the boot ROM, budget and input script of its
# own gb_rom_test(), and both must print the same frames and audio digests
# (gate, first criterion); the same run rewound by up to 120 frames from
# two thirds of its budget and replayed must print them too (second
# criterion). One test per ROM makes the three runs. Nothing new is fetched: every ROM is already a gate test of
# an earlier phase.
#
#   dmg-acid2                      background, window and objects
#   Blargg dmg_sound.gb            every channel, a long audio stream
#   little-things-gb tellinglys    the input script, eight presses
#   CasualPokePlayer latch-rtc-test  MBC3's RTC on emulated clocks only
#   Mooneye intr_2_mode0_timing_sprites  objects and mode 3's length
#
# latch-rtc-test's budget of 30 frames rewinds from frame 20 by 19, all the
# buffer holds: the first snapshot is taken after the first frame, as
# SameBoy stores none at the reset.

gb_headless_test(headless-dmg-acid2 PHASE 9
  SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
  BUDGET_FRAMES 90
  LABELS gate)

gb_headless_test(headless-blargg-dmg-sound PHASE 9
  SOURCE game-boy-test-roms ROM "blargg/dmg_sound/dmg_sound.gb"
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 2700
  LABELS gate)

gb_headless_test(headless-tellinglys PHASE 9
  SOURCE game-boy-test-roms ROM little-things-gb/tellinglys.gb
  BUDGET_FRAMES 800
  INPUTS 2621440:a:press 3932160:a:release
         6553600:b:press 7864320:b:release
         9175040:start:press 10485760:start:release
         11796480:select:press 13107200:select:release
         14417920:left:press 15728640:left:release
         17039360:right:press 19660800:right:release
         22282240:up:press 23592960:up:release
         24903680:down:press 26214400:down:release
  LABELS gate)

gb_headless_test(headless-latch-rtc-test PHASE 9
  SOURCE gbemu-shootout ROM cpp/latch-rtc-test.gb
  BUDGET_FRAMES 30
  LABELS gate)

gb_headless_test(headless-mooneye-intr-2-mode0-timing-sprites PHASE 9
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ppu/intr_2_mode0_timing_sprites.gb
  BUDGET_FRAMES 300
  LABELS gate)

# Held-out (D32): run only when the phase closes (GB_RUN_HELD_OUT=ON).
# docboy's joypad_buttons_dpad with A and right pressed at the handoff, as
# its gb_rom_test() a_right case (docboy.cmake), and Blargg's oam_bug.gb,
# a long run.
gb_headless_test(headless-docboy-joypad-buttons-dpad PHASE 9
  SOURCE docboy ROM joypad/interactive_visual/joypad_buttons_dpad.gb
  BUDGET_FRAMES 60
  INPUTS 0:a:press 0:right:press
  LABELS held-out)

gb_headless_test(headless-blargg-oam-bug PHASE 9
  SOURCE game-boy-test-roms ROM "blargg/oam_bug/oam_bug.gb"
  BUDGET_FRAMES 1500
  LABELS held-out)

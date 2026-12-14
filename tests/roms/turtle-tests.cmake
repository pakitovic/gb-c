# Powerlated's TurtleTests, from c-sp v7.0, for the turtle-tests ROM report
# (tests/roms/reports/turtle-tests.toml), registered on 2026-12-14 so the
# report measures them: no gate names them, so they carry no label of
# their own, as gbmicrotest's (gbmicrotest.cmake).
#
# Both show when the window's WY condition is taken: window_y_trigger with
# the window on screen, window_y_trigger_wx_offscreen with WX past the
# right edge. Their how-to names no console they were verified on and
# expects them to pass on any DMG (c-sp v7.0,
# turtle-tests/game-boy-test-roms-howto.md), so a failure would be
# compared with SameBoy first (AGENTS.md, "The DMG is a DMG-B"). Both
# pass, measured from the post-boot state and with the boot ROM.
#
# From the post-boot state, judged on the last frame of the how-to's half
# second, 30 frames. PHASE 4: the window.

# Reference palette of this suite, shades 0 to 3 (the how-to, above).
set(gb_turtle_tests_palette FFFFFF AAAAAA 555555 000000)

foreach(rom window_y_trigger window_y_trigger_wx_offscreen)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(turtle-tests-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM turtle-tests/${rom}/${rom}.gb
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
    REFERENCE turtle-tests/${rom}/${rom}.png
    PALETTE ${gb_turtle_tests_palette})
endforeach()

# ax6's rtc3test in the phase 7 held-out (docs/ROADMAP.md, phase 7;
# docs/research/phase-7.md, D17): the MBC3 real-time clock, on a cartridge
# with an RTC and a battery but no RAM (header $0F).
#
# Its menu picks one of three subtests with the buttons (c-sp v7.0,
# rtc3test/game-boy-test-roms-howto.md): A runs the basic tests (13
# emulated seconds), down then A the range tests (8 s), down, down, A the
# sub-second writes (26 s). Each is one test, with the presses spread an
# eighth of a second apart from one second after $0100, and judged on the
# last complete frame of a budget that covers the subtest with two
# seconds to spare. SameBoy ea667ad7 (GB_MODEL_DMG_B, RTC on emulated
# clocks, the same presses) matches all three DMG pictures.
#
# PHASE 7, held-out: disabled until phase 7 closes (GB_RUN_HELD_OUT=ON).

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (the
# howto above).
set(gb_rtc3test_palette FFFFFF AAAAAA 555555 000000)

# <picture> <frames> <inputs, joined by commas>, clocks from $0100.
set(gb_rtc3test_subtests
  "basic-tests|960|4194304:a:press,4718592:a:release"
  "range-tests|660|4194304:down:press,4718592:down:release,5242880:a:press,5767168:a:release"
  "sub-second-writes|1800|4194304:down:press,4718592:down:release,5242880:down:press,5767168:down:release,6291456:a:press,6815744:a:release")
foreach(subtest IN LISTS gb_rtc3test_subtests)
  string(REPLACE "|" ";" subtest "${subtest}")
  list(GET subtest 0 picture)
  list(GET subtest 1 frames)
  list(GET subtest 2 inputs)
  string(REPLACE "," ";" inputs "${inputs}")
  gb_rom_test(rtc3test-${picture} PHASE 7
    SOURCE game-boy-test-roms
    ROM rtc3test/rtc3test.gb
    DETECTOR framebuffer STOP frame BUDGET_FRAMES ${frames}
    REFERENCE rtc3test/rtc3test-${picture}-dmg.png
    PALETTE ${gb_rtc3test_palette}
    INPUTS ${inputs}
    LABELS held-out)
  # On the CGB-E, for the rtc3test and GBEmulatorShootout ROM reports: the
  # same runs against c-sp's pictures for the CGB. PHASE 15
  # (docs/research/phase-15.md, "Step 21: the report rows").
  gb_rom_test(rtc3test-${picture}@cgb-e PHASE 15
    SOURCE game-boy-test-roms MODEL cgb-e
    ROM rtc3test/rtc3test.gb
    DETECTOR framebuffer STOP frame BUDGET_FRAMES ${frames}
    REFERENCE rtc3test/rtc3test-${picture}-cgb.png COLOURS replicate
    INPUTS ${inputs}
    LABELS gate model-cgb-e)
endforeach()

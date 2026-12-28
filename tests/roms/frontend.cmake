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

# --- Phase 12: the model in the frontend (docs/research/phase-12.md, D23) ----
#
# Each model's boot ROM, as the build fetched it, is the one the player
# pairs with that model by SHA-256 (src/frontends/sdl3/loop/model.c): the
# digests there are tried on the real files, which are never stored.
# Skipped where a boot ROM could not be fetched. Phase 13 adds the three
# SGB models (docs/research/phase-13.md, D23) and phase 15 the six CGB
# ones (docs/research/phase-15.md, the addendum of D16, P1), phase 16 the
# AGB-A and two names of the player's, the AGB-0, an AGB-A with another
# boot ROM, and the DMG-A, a DMG-B (docs/research/phase-16.md, the addendum
# of D7).
set(GB_BOOT_ROM_agb-0 agb0-boot-rom)
set(GB_BOOT_ROM_dmg-a ${GB_BOOT_ROM_dmg-b})
foreach(model IN ITEMS dmg-0 dmg-a dmg-b dmg-c mgb sgb sgb-pal sgb2
                       cgb-0 cgb-a cgb-b cgb-c cgb-d cgb-e agb-0 agb-a)
  gb_rom_source_status(${GB_BOOT_ROM_${model}} gb_fm_dir gb_fm_status)
  get_property(gb_fm_file GLOBAL PROPERTY
    GB_ROM_SOURCE_FILE_${GB_BOOT_ROM_${model}})
  add_test(NAME frontend-boot-rom@${model}
    COMMAND test_frontend_model ${model} "${gb_fm_dir}/${gb_fm_file}")
  set_tests_properties(frontend-boot-rom@${model} PROPERTIES
    SKIP_RETURN_CODE 77 LABELS "phase12;frontend")
endforeach()
set_property(TEST frontend-boot-rom@sgb frontend-boot-rom@sgb-pal
  frontend-boot-rom@sgb2 PROPERTY LABELS "phase13;frontend")
set_property(TEST frontend-boot-rom@cgb-0 frontend-boot-rom@cgb-a
  frontend-boot-rom@cgb-b frontend-boot-rom@cgb-c frontend-boot-rom@cgb-d
  frontend-boot-rom@cgb-e PROPERTY LABELS "phase15;frontend")
set_property(TEST frontend-boot-rom@agb-0 frontend-boot-rom@agb-a
  frontend-boot-rom@dmg-a
  PROPERTY LABELS "phase16;frontend")

# gb-headless --model: the frontend's loop sets the core up as each new
# model and runs dmg-acid2 from that model's boot ROM, 334 frames of boot
# ROM and the ROM's 90, with the hashes of gb-romtest --model, and again
# through its rewind buffer.
foreach(model IN ITEMS dmg-0 dmg-c mgb)
  gb_headless_test(headless-dmg-acid2@${model} PHASE 12
    SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 424
    LABELS gate model-${model})
endforeach()

# --- Phase 13: the Super Game Boy in the frontend (docs/research/
# phase-13.md, D20, D23) ------------------------------------------------------
#
# The frontend's loop hosts an SGB model with the Super Game Boy library:
# the 106 frames the console holds the CPU, the header packets of the boot
# ROM, the ICD's picture and the library's composed one, hashed with the
# core's frame as gb-romtest --hashes hashes them, and again through the
# rewind buffer, which then holds the library too. dmg-acid2 runs from
# each model's boot ROM; sgb-ext-test, with its MLT_REQ packets, from the
# boot ROM and with none, where the loop hands the library the header
# (D9).
foreach(model IN ITEMS sgb sgb-pal sgb2)
  gb_headless_test(headless-dmg-acid2@${model} PHASE 13
    SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 424
    LABELS gate model-${model})
endforeach()
gb_headless_test(headless-sgb-ext-test@sgb PHASE 13
  SOURCE gbemu-shootout ROM cpp/sgb-ext-test.gb
  MODEL sgb BOOT_ROM sgb-boot-rom
  BUDGET_FRAMES 460
  LABELS gate model-sgb)
gb_headless_test(headless-sgb-ext-test-post-boot@sgb PHASE 13
  SOURCE gbemu-shootout ROM cpp/sgb-ext-test.gb
  MODEL sgb
  BUDGET_FRAMES 460
  LABELS gate model-sgb)

# The borrowed border (docs/research/phase-13.md, D25): on D13's border ROM
# the border the headless mode borrows on the DMG-B has the digest below,
# which is SameBoy's borrowed border (sameboy_border_sgb-border,
# tests/sameboy-compare/sgb.cmake), and the DMG-B's own digests are those
# of the run without it (tests/cmake/borrowed_border.cmake). No boot ROM:
# nothing to skip. The CGB-E borrows the same border for the same game with
# the CGB flag (docs/research/phase-15.md, the addendum of D16, P5;
# sameboy_border_sgb-border-dual_cgb-e).
string(REPLACE ";" "|" gb_bb_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
foreach(run IN ITEMS "|dmg-b|sgb-border|13" "@cgb-e|cgb-e|sgb-border-dual|15")
  string(REPLACE "|" ";" run "${run}")
  list(GET run 0 suffix)
  list(GET run 1 model)
  list(GET run 2 rom)
  list(GET run 3 phase)
  add_test(NAME headless-borrowed-border${suffix}
    COMMAND "${CMAKE_COMMAND}"
            "-DMAKE_ROM=$<TARGET_FILE:gbsc-make-rom>"
            "-DHEADLESS=$<TARGET_FILE:gb-headless>"
            "-DEMULATOR=${gb_bb_emulator}"
            -DMODEL=${model} -DROM=${rom}
            "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/borrowed-border${suffix}"
            -DSHA256=dab470935f2094043895abbf836e10bb5f91610f5a8866a397d607b2900d90e8
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/borrowed_border.cmake")
  gb_phase_labels(phase_labels ${phase})
  set_tests_properties(headless-borrowed-border${suffix} PROPERTIES
    LABELS "${phase_labels};rom;gate;frontend")
endforeach()

# --- Phase 15: the CGB in the frontend (docs/research/phase-15.md, the
# addendum of D16, P7) --------------------------------------------------------
#
# The frontend's loop on a CGB prints gb-romtest's hashes, and again
# through the rewind buffer: cgb-acid2 from the boot ROM and from the
# post-boot state, dmg-acid2 in compatibility mode from each model's boot
# ROM, Blargg's cgb_sound for the APU's stream and interrupt_time in double
# speed. The budgets are those of their gb_rom_test() (cgb.cmake, "acid").
gb_headless_test(headless-cgb-acid2@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM cgb-acid2/cgb-acid2.gbc
  MODEL cgb-e BOOT_ROM cgbe-boot-rom
  BUDGET_FRAMES 600
  LABELS gate model-cgb-e)
gb_headless_test(headless-cgb-acid2-post-boot@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM cgb-acid2/cgb-acid2.gbc
  MODEL cgb-e
  BUDGET_FRAMES 90
  LABELS gate model-cgb-e)
foreach(model IN ITEMS cgb-0 cgb-a cgb-b cgb-c cgb-d cgb-e)
  gb_headless_test(headless-dmg-acid2@${model} PHASE 15
    SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 600
    LABELS gate model-${model})
endforeach()
gb_headless_test(headless-blargg-cgb-sound@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM "blargg/cgb_sound/cgb_sound.gb"
  MODEL cgb-e BOOT_ROM cgbe-boot-rom
  BUDGET_FRAMES 2700
  LABELS gate model-cgb-e)
gb_headless_test(headless-blargg-interrupt-time@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM blargg/interrupt_time/interrupt_time.gb
  MODEL cgb-e
  BUDGET_FRAMES 120
  LABELS gate model-cgb-e)

# --- Phase 16: the AGB in the frontend (docs/research/phase-16.md, the
# addendum of D7) -------------------------------------------------------------
#
# The same on the AGB-A: cgb-acid2 from its boot ROM and from the
# post-boot state, dmg-acid2 in compatibility mode, Blargg's cgb_sound,
# whose channels the loop hands to the digital mix (M2), and
# interrupt_time in double speed.
gb_headless_test(headless-cgb-acid2@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM cgb-acid2/cgb-acid2.gbc
  MODEL agb-a BOOT_ROM agb-boot-rom
  BUDGET_FRAMES 600
  LABELS gate model-agb-a)
gb_headless_test(headless-cgb-acid2-post-boot@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM cgb-acid2/cgb-acid2.gbc
  MODEL agb-a
  BUDGET_FRAMES 90
  LABELS gate model-agb-a)
gb_headless_test(headless-dmg-acid2@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
  MODEL agb-a BOOT_ROM agb-boot-rom
  BUDGET_FRAMES 600
  LABELS gate model-agb-a)
gb_headless_test(headless-blargg-cgb-sound@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM "blargg/cgb_sound/cgb_sound.gb"
  MODEL agb-a BOOT_ROM agb-boot-rom
  BUDGET_FRAMES 2700
  LABELS gate model-agb-a)
gb_headless_test(headless-blargg-interrupt-time@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM blargg/interrupt_time/interrupt_time.gb
  MODEL agb-a
  BUDGET_FRAMES 120
  LABELS gate model-agb-a)

# Self-tests of gb-romtest (docs/ROADMAP.md, phase 1 gate, first
# criterion): every detector reports pass and fail on synthetic inputs, and
# with the empty core every detector reports fail or timeout, and a missing
# local asset reports skipped.

set(gb_romtest_data "${CMAKE_CURRENT_SOURCE_DIR}/data")

# --- Unit tests: detectors, input script, PNG decoder, SHA-256, hashes -----

gb_add_test(test_romtest_detect test_detect.c)
target_link_libraries(test_romtest_detect PRIVATE romtest)

gb_add_test(test_romtest_png test_png.c)
target_link_libraries(test_romtest_png PRIVATE romtest)
target_compile_definitions(test_romtest_png PRIVATE
  GB_ROMTEST_DATA_DIR="${gb_romtest_data}")

gb_add_test(test_romtest_script test_script.c)
target_link_libraries(test_romtest_script PRIVATE bench_common)

gb_add_test(test_romtest_model test_model.c)
target_link_libraries(test_romtest_model PRIVATE bench_common)

gb_add_test(test_romtest_sha256 test_sha256.c)
target_link_libraries(test_romtest_sha256 PRIVATE bench_common)

gb_add_test(test_romtest_hashes test_hashes.c)
target_link_libraries(test_romtest_hashes PRIVATE bench_common)

gb_add_test(test_romtest_serial_bits test_serial_bits.c)
target_link_libraries(test_romtest_serial_bits PRIVATE bench_common)

# --- gb-romtest on the empty core ----------------------------------------------
# gb-romtest-empty-core (tools/gb-romtest/CMakeLists.txt): gb-romtest's
# own code, linked with the empty core instead of gb::core.

# The ROM: 32 KiB of NOPs, written by a test so that cross builds produce
# it through their emulator like any other test program.
add_executable(make_nop_rom make_nop_rom.c)
target_link_libraries(make_nop_rom PRIVATE gb_compile_options)
if(MSVC)
  target_compile_definitions(make_nop_rom PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
set(gb_nop_rom "${CMAKE_CURRENT_BINARY_DIR}/nop.gb")
add_test(NAME romtest_make_nop_rom COMMAND make_nop_rom "${gb_nop_rom}")
set_tests_properties(romtest_make_nop_rom PROPERTIES
  FIXTURES_SETUP romtest_nop_rom)

# SHA-256 of 32,768 zero bytes: gb-romtest verifies the ROM it loads.
set(gb_nop_rom_sha256
  c35020473aed1b4642cd726cad727b63fff2824ad68cedd7ffb73c7cbd890479)

set(gb_greens E0F8D0 88C070 346856 081820)
set(gb_framebuffer
  REFERENCE "${gb_romtest_data}/reference-greens.png" PALETTE ${gb_greens})
set(gb_blargg_memory
  MEMORY ADDRESS 0xA000 PASS 0x00 RUNNING 0x80 SIGNATURE 0xA001 0xDE 0xB0 0x61)

# Gambatte's two kinds of result (docs/research/phase-8.md, D21): sound
# expected, which the empty core never makes, and a hexadecimal result,
# which it never draws.
set(gb_outaudio SOUND 1)
set(gb_hex HEX F0)
# A console's battery RAM dump (docs/research/phase-16.md, D6).
set(gb_battery BATTERY "${gb_romtest_data}/battery.dump")

set(gb_romtest_self_tests romtest_make_nop_rom)

# Each detector with its own stop condition: the signal never comes, so
# the budget runs out.
foreach(case
    "serial;serial;"
    "mooneye-registers;ld-b-b;"
    "mooneye-registers;ed;"
    "memory-byte;memory-result;gb_blargg_memory"
    "framebuffer;ld-b-b;gb_framebuffer"
    "outaudio;ld-b-b;gb_outaudio"
    "gambatte-hex;ld-b-b;gb_hex"
    "battery-ram;ld-b-b;gb_battery")
  list(GET case 0 detector)
  list(GET case 1 stop)
  list(GET case 2 extra)
  set(test romtest_empty_core_${detector}_${stop}_timeout)
  gb_rom_test(${test} PHASE 1 EMPTY_CORE ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
    DETECTOR ${detector} STOP ${stop} BUDGET_FRAMES 60 ${${extra}}
    EXPECT timeout)
  list(APPEND gb_romtest_self_tests ${test})
endforeach()

# Each detector judged at a fixed frame, as demos are: the empty core
# produced nothing to pass.
foreach(case
    "serial;"
    "mooneye-registers;"
    "memory-byte;gb_blargg_memory"
    "framebuffer;gb_framebuffer"
    "outaudio;gb_outaudio"
    "gambatte-hex;gb_hex"
    "battery-ram;gb_battery")
  list(GET case 0 detector)
  list(GET case 1 extra)
  set(test romtest_empty_core_${detector}_fail)
  gb_rom_test(${test} PHASE 1 EMPTY_CORE ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
    DETECTOR ${detector} STOP frame BUDGET_FRAMES 60 ${${extra}}
    EXPECT fail)
  list(APPEND gb_romtest_self_tests ${test})
endforeach()

# Silence is outaudio's pass when silence is expected: the empty core
# reports no change, so its mix stays at 0 over the last frame.
gb_rom_test(romtest_empty_core_outaudio_silence_passes PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
  DETECTOR outaudio STOP frame BUDGET_FRAMES 15 SOUND 0
  EXPECT pass)
list(APPEND gb_romtest_self_tests romtest_empty_core_outaudio_silence_passes)

# A blank reference, all shade 0: a core that drew nothing must not pass
# it because the buffer happened to start zeroed.
gb_rom_test(romtest_empty_core_fails_blank_reference PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 60
  REFERENCE "${gb_romtest_data}/reference-blank.png" PALETTE ${gb_greens}
  EXPECT fail)
list(APPEND gb_romtest_self_tests romtest_empty_core_fails_blank_reference)

# A local ROM that is not there, and a reference that is not there.
gb_rom_test(romtest_missing_local_rom_is_skipped PHASE 1 EMPTY_CORE
  ROM gb-c-missing-local-rom.gb LOCAL SHA256 ${gb_nop_rom_sha256}
  DETECTOR serial STOP serial BUDGET_FRAMES 1 EXPECT skipped)
gb_rom_test(romtest_missing_reference_is_skipped PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR framebuffer STOP frame BUDGET_FRAMES 1
  REFERENCE gb-c-missing-reference.png PALETTE ${gb_greens}
  EXPECT skipped)
gb_rom_test(romtest_missing_battery_dump_is_skipped PHASE 16 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR battery-ram STOP frame BUDGET_FRAMES 1
  BATTERY gb-c-missing-dump.sav EXPECT skipped)
list(APPEND gb_romtest_self_tests
  romtest_missing_local_rom_is_skipped romtest_missing_reference_is_skipped
  romtest_missing_battery_dump_is_skipped)

# A cartridge with no RAM fails against a dump, and says where it ends. A
# test that judges more bytes than the dump holds is a configuration error,
# never a verdict, and so is a dump with no detector to read it, or the
# detector with no dump.
gb_rom_test(romtest_battery_reports_the_first_byte PHASE 16 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR battery-ram STOP frame BUDGET_FRAMES 1
  ${gb_battery} BATTERY_BYTES 5)
set_tests_properties(romtest_battery_reports_the_first_byte PROPERTIES
  PASS_REGULAR_EXPRESSION
  "battery: 5 of 5 bytes differ, first at .00000, past the RAM's end")
gb_rom_test(romtest_rejects_battery_bytes_past_the_dump PHASE 16 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR battery-ram STOP frame BUDGET_FRAMES 1
  ${gb_battery} BATTERY_BYTES 17)
set_tests_properties(romtest_rejects_battery_bytes_past_the_dump PROPERTIES
  PASS_REGULAR_EXPRESSION "the dump holds fewer bytes than the test judges")
gb_rom_test(romtest_rejects_battery_without_its_detector PHASE 16 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR serial STOP frame BUDGET_FRAMES 1
  ${gb_battery})
gb_rom_test(romtest_rejects_battery_ram_without_a_dump PHASE 16 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR battery-ram STOP frame BUDGET_FRAMES 1)
set_tests_properties(romtest_rejects_battery_without_its_detector
  romtest_rejects_battery_ram_without_a_dump PROPERTIES
  PASS_REGULAR_EXPRESSION "battery-ram and --battery need each other")
gb_rom_test(romtest_rejects_battery_bytes_without_a_dump PHASE 16 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR serial STOP frame BUDGET_FRAMES 1
  BATTERY_BYTES 5)
set_tests_properties(romtest_rejects_battery_bytes_without_a_dump PROPERTIES
  PASS_REGULAR_EXPRESSION "--battery-bytes needs --battery")
list(APPEND gb_romtest_self_tests romtest_battery_reports_the_first_byte
  romtest_rejects_battery_bytes_past_the_dump
  romtest_rejects_battery_without_its_detector
  romtest_rejects_battery_ram_without_a_dump
  romtest_rejects_battery_bytes_without_a_dump)

# --expect must itself fail on any other verdict, or the tests above could
# never turn red.
gb_rom_test(romtest_expect_rejects_another_verdict PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR serial STOP serial BUDGET_FRAMES 1
  EXPECT pass)
set_tests_properties(romtest_expect_rejects_another_verdict PROPERTIES
  PASS_REGULAR_EXPRESSION "expected pass")
list(APPEND gb_romtest_self_tests romtest_expect_rejects_another_verdict)

# --frames-after-stop only follows $ED: with another stop it is a usage
# error, never a verdict. gb_rom_test() refuses the pair itself, so this
# runs the tool directly.
add_test(NAME romtest_rejects_frames_after_another_stop
  COMMAND gb-romtest-empty-core --rom "${gb_nop_rom}" --budget-frames 1
    --detector serial --stop ld-b-b --frames-after-stop 2)
set_tests_properties(romtest_rejects_frames_after_another_stop PROPERTIES
  PASS_REGULAR_EXPRESSION "--frames-after-stop needs --stop ed"
  LABELS "phase1;romtest")

# A ROM with another SHA-256 is never run.
gb_rom_test(romtest_rejects_wrong_sha256 PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}"
  SHA256 0000000000000000000000000000000000000000000000000000000000000000
  DETECTOR serial STOP serial BUDGET_FRAMES 1)
set_tests_properties(romtest_rejects_wrong_sha256 PROPERTIES
  PASS_REGULAR_EXPRESSION "refusing to use it")
list(APPEND gb_romtest_self_tests romtest_rejects_wrong_sha256)

# A palette that does not describe the reference is a configuration error,
# never a fail.
gb_rom_test(romtest_rejects_palette_far_from_reference PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR framebuffer STOP frame BUDGET_FRAMES 1
  REFERENCE "${gb_romtest_data}/reference-greens.png"
  PALETTE 000000 101010 202020 303030)
set_tests_properties(romtest_rejects_palette_far_from_reference PROPERTIES
  PASS_REGULAR_EXPRESSION "further than 50 grey levels")
list(APPEND gb_romtest_self_tests romtest_rejects_palette_far_from_reference)

# A CGB's picture is compared as 15-bit colours (docs/research/phase-15.md,
# D10): the reference's 8-bit channels are read back through the rule
# COLOURS names. The empty core drew nothing, so it fails against one, and
# a reference whose channels the rule cannot have produced (the DMG greens)
# is a configuration error, never a fail.
gb_rom_test(romtest_empty_core_colours_fail PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256} MODEL cgb-e
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 60
  REFERENCE "${gb_romtest_data}/reference-colours.png" COLOURS replicate
  EXPECT fail)
gb_rom_test(romtest_rejects_reference_not_in_colours PHASE 1 EMPTY_CORE
  ROM "${gb_nop_rom}" MODEL cgb-e
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1
  REFERENCE "${gb_romtest_data}/reference-greens.png" COLOURS replicate)
set_tests_properties(romtest_rejects_reference_not_in_colours PROPERTIES
  PASS_REGULAR_EXPRESSION "is not a 15-bit colour under the declared rule")

# The model says which of the two a picture is: colours on a model that
# draws shades, or a palette on a CGB, is a configuration error, never a
# verdict. Without it a black reference read as colours passes the shades
# of a DMG whose screen is all shade 0, since colour 0 is black. Both are
# registered by hand: gb_rom_test() refuses them before the tool can.
add_test(NAME romtest_rejects_colours_on_dmg
  COMMAND gb-romtest-empty-core --rom "${gb_nop_rom}" --model dmg-b
    --detector framebuffer --stop frame --budget-frames 1
    --reference "${gb_romtest_data}/reference-colours.png"
    --colours replicate)
set_tests_properties(romtest_rejects_colours_on_dmg PROPERTIES
  PASS_REGULAR_EXPRESSION "--colours needs a CGB model")
add_test(NAME romtest_rejects_palette_on_cgb
  COMMAND gb-romtest-empty-core --rom "${gb_nop_rom}" --model cgb-e
    --detector framebuffer --stop frame --budget-frames 1
    --reference "${gb_romtest_data}/reference-greens.png"
    --palette E0F8D0,88C070,346856,081820)
set_tests_properties(romtest_rejects_palette_on_cgb PROPERTIES
  PASS_REGULAR_EXPRESSION "it takes --colours, not --palette")
list(APPEND gb_romtest_self_tests romtest_empty_core_colours_fail
  romtest_rejects_reference_not_in_colours
  romtest_rejects_colours_on_dmg romtest_rejects_palette_on_cgb)

# The input script reaches the core (docs/research/phase-6.md, D7): the
# empty core reads the buttons last set back at $FF00, active low
# (tools/gb-romtest/empty_core.c), and its CPU sits at the $0100 handoff
# from clock 0. A press at 0 is read at the first frame's end; one at the
# second frame's end is not there when the first frame is judged, and is
# when the second is. The last case reads $FF as still running, so it is
# judged at each frame's end until $EF shows: B, pressed and released at
# the first frame's last clock, must not be seen there (it would read $DF
# and fail), and A, due at the second frame's last instruction boundary
# (the empty core steps 4 clocks at a time), must be.
set(gb_input_memory
  DETECTOR memory-byte STOP memory-result
  MEMORY ADDRESS 0xFF00 PASS 0xEF FAIL 0xFF)
gb_rom_test(romtest_empty_core_input_lands PHASE 6 EMPTY_CORE
  ROM "${gb_nop_rom}" ${gb_input_memory} BUDGET_FRAMES 1
  INPUTS 0:a:press)
gb_rom_test(romtest_empty_core_input_waits_for_its_clock PHASE 6 EMPTY_CORE
  ROM "${gb_nop_rom}" ${gb_input_memory} BUDGET_FRAMES 1
  INPUTS 140448:a:press EXPECT fail)
gb_rom_test(romtest_empty_core_input_lands_at_its_clock PHASE 6 EMPTY_CORE
  ROM "${gb_nop_rom}" DETECTOR memory-byte STOP memory-result
  MEMORY ADDRESS 0xFF00 PASS 0xEF RUNNING 0xFF BUDGET_FRAMES 2
  INPUTS 70224:b:press 70224:b:release 140444:a:press)
list(APPEND gb_romtest_self_tests romtest_empty_core_input_lands
  romtest_empty_core_input_waits_for_its_clock
  romtest_empty_core_input_lands_at_its_clock)

foreach(test IN LISTS gb_romtest_self_tests)
  if(NOT test STREQUAL "romtest_make_nop_rom")
    set_tests_properties(${test} PROPERTIES FIXTURES_REQUIRED romtest_nop_rom)
  endif()
endforeach()
set_tests_properties(
  ${gb_romtest_self_tests}
  test_romtest_detect
  test_romtest_png
  test_romtest_sha256
  test_romtest_hashes
  PROPERTIES LABELS "phase1;romtest")

# --hashes (docs/research/phase-9.md, D20). The empty core draws nothing
# and reports no audio change, so its three complete frames are each
# 23,040 unwritten pixels ($FFFF, tools/gb-romtest/detect.h), 138,240
# bytes of $FF in all, whose SHA-256 was computed apart from gb-c
# (Python's hashlib), and its audio stream is empty.
set(gb_ff_frames_sha256
  afe2c17fb6ccec9430f2652528a1be831c4e62c89a133ac1de757d46ca41795c)
set(gb_empty_sha256
  e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855)
gb_rom_test(romtest_empty_core_hashes PHASE 9 EMPTY_CORE
  ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
  DETECTOR serial STOP frame BUDGET_FRAMES 3 HASHES)
set_tests_properties(romtest_empty_core_hashes PROPERTIES
  PASS_REGULAR_EXPRESSION
  "frames-sha256: ${gb_ff_frames_sha256} \\(3 frames\\)\naudio-sha256: ${gb_empty_sha256} \\(0 changes\\)")
# The real core: its audio changes reach the second digest, and its
# frames are the ones it drew, not buffers left unwritten: four frames of
# $FFFF pixels (the budget of 3 frames is counted in clocks, and the first
# VBlank after the handoff comes before a whole frame) would give the
# digest that FAIL_REGULAR_EXPRESSION rejects, computed apart with
# Python's hashlib. dmg-acid2_hashes (tests/roms/acid.cmake) pins the
# frames of a picture the framebuffer detector validates.
gb_rom_test(romtest_hashes_reach_audio PHASE 9
  ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
  DETECTOR serial STOP frame BUDGET_FRAMES 3 HASHES)
set_tests_properties(romtest_hashes_reach_audio PROPERTIES
  PASS_REGULAR_EXPRESSION
  "audio-sha256: [0-9a-f]+ \\([1-9][0-9]* changes\\)"
  FAIL_REGULAR_EXPRESSION
  "f9a486630f80d54d5f935ebcc08235bed18e8d9f6786729b6ed368527f9174d2")
# PASS_REGULAR_EXPRESSION replaces CTest's check of the exit status, so
# the verdict is checked by a run of its own: --hashes must leave it
# alone, and EXPECT fail exits 0 only on fail.
gb_rom_test(romtest_hashes_keep_the_verdict PHASE 9
  ROM "${gb_nop_rom}" SHA256 ${gb_nop_rom_sha256}
  DETECTOR serial STOP frame BUDGET_FRAMES 3 HASHES EXPECT fail)
set(gb_romtest_hash_tests romtest_empty_core_hashes
  romtest_hashes_reach_audio romtest_hashes_keep_the_verdict)
set_tests_properties(${gb_romtest_hash_tests}
  PROPERTIES FIXTURES_REQUIRED romtest_nop_rom)
set_property(TEST ${gb_romtest_hash_tests} APPEND PROPERTY LABELS romtest)

# Two consoles (--rom2; docs/research/phase-14.md, D10). gb_rom_test()
# keeps the empty core to one console, so these run the tool directly.
# The empty core's silence passes outaudio and its lack of serial output
# fails serial, which gives a console of each verdict. The run passes only
# when both consoles do: --expect must then see fail with a failing
# console on either side, and pass with two that pass.
set(gb_romtest_two gb-romtest-empty-core --budget-frames 15)
set(gb_romtest_passes --detector outaudio --stop frame --sound 0)
set(gb_romtest_fails --detector serial --stop frame)
add_test(NAME romtest_two_consoles_pass
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --rom2 "${gb_nop_rom}" ${gb_romtest_passes} --expect pass)
add_test(NAME romtest_two_consoles_second_fails
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --rom2 "${gb_nop_rom}" ${gb_romtest_fails} --expect fail)
add_test(NAME romtest_two_consoles_first_fails
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_fails}
    --rom2 "${gb_nop_rom}" ${gb_romtest_passes} --expect fail)
# Each console's verdict is printed, the second with its own ROM's hash
# checked.
add_test(NAME romtest_two_consoles_report_each
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --rom2 "${gb_nop_rom}" --rom-sha256 ${gb_nop_rom_sha256}
    ${gb_romtest_fails})
set_tests_properties(romtest_two_consoles_report_each PROPERTIES
  PASS_REGULAR_EXPRESSION
  "console 1 verdict: pass.*console 2 verdict: fail.*\nverdict: fail")
add_test(NAME romtest_second_console_rejects_wrong_sha256
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --rom2 "${gb_nop_rom}" --rom-sha256
    0000000000000000000000000000000000000000000000000000000000000000
    ${gb_romtest_passes})
set_tests_properties(romtest_second_console_rejects_wrong_sha256 PROPERTIES
  PASS_REGULAR_EXPRESSION "refusing to use it")
# Usage errors, never a verdict: a third console, a second one with no
# detector, and the options that take one console.
add_test(NAME romtest_rejects_a_third_console
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --rom2 "${gb_nop_rom}" ${gb_romtest_passes} --rom2 "${gb_nop_rom}")
set_tests_properties(romtest_rejects_a_third_console PROPERTIES
  PASS_REGULAR_EXPRESSION "--rom2 given twice")
add_test(NAME romtest_second_console_needs_a_detector
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --rom2 "${gb_nop_rom}")
set_tests_properties(romtest_second_console_needs_a_detector PROPERTIES
  PASS_REGULAR_EXPRESSION "^usage: gb-romtest")
# With two consoles the digests are each console's (docs/research/
# phase-14.md, "Step 4 as built"); a linked SGB2 is refused until the
# session counts the clocks its host holds its CPU for (D14, step 4b).
add_test(NAME romtest_hashes_name_each_console
  COMMAND ${gb_romtest_two} --rom "${gb_nop_rom}" ${gb_romtest_passes}
    --hashes --rom2 "${gb_nop_rom}" ${gb_romtest_passes})
set_tests_properties(romtest_hashes_name_each_console PROPERTIES
  PASS_REGULAR_EXPRESSION
  "console-1-frames-sha256: .*console-2-audio-sha256: ")
set(gb_romtest_two_tests romtest_two_consoles_pass
  romtest_two_consoles_second_fails romtest_two_consoles_first_fails
  romtest_two_consoles_report_each
  romtest_second_console_rejects_wrong_sha256
  romtest_rejects_a_third_console romtest_second_console_needs_a_detector
  romtest_hashes_name_each_console)
set_tests_properties(${gb_romtest_two_tests} PROPERTIES
  FIXTURES_REQUIRED romtest_nop_rom LABELS "phase14;romtest")

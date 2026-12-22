# Phase 12: the MGB against SameBoy's GB_MODEL_MGB.
#
# docs/research/phase-12.md, D12 and "Test lists": both cores run as the
# Game Boy Pocket (--model mgb) with its boot ROM, and each case of M3 is
# judged by the comparison its own phase built, under the same budget as
# the DMG-B's test above: the power-on RAM (a, b); phase 5's synthetic
# OAM sweeps and the Blargg oam_bug singles (c, d, e); objects-lcdc1-e16
# to -e20 (g); the audio stream of dmg_sound 10 (h); the window ROMs (i);
# and, as phases 3 and 4 did for the DMG-B, the MGB boot ROM from $0000
# and Blargg's cpu_instrs from the $0100 handoff. The selection delay (f)
# is a unit test.
#
# Every one was pending while the core refused the model
# (tests/roms/models.cmake, GB_ROM_PENDING_MODELS), passing only on the
# tool's report of that refusal (GB_MODEL_REFUSED). The fourth step
# landed the MGB and emptied gb_sc_mgb_pending. A missing ROM or boot ROM
# exits 77 (skipped).
#
# Included twice by CMakeLists.txt: with SameBoy built, and with
# gb_sc_mgb_missing set when it was not downloaded, where every test is
# listed and skipped as the DMG-B's are.
#
# The held-out ones (D24) were disabled until the phase closed, as
# gb_rom_test()'s, and run as gate tests since: the audio stream of the
# other eleven singles, the oam_bug aggregate and halt_bug frame by frame
# (334 frames of boot ROM over their gb-romtest budgets) and one local
# commercial ROM, Pokemon Pinball with phase 7's script. Their budgets held at the closing run
# (phase-12.md, "Held-out run").
gb_rom_source_status(mgb-boot-rom gb_sc_mgb_boot_dir gb_sc_mgb_boot_status)
set(gb_sc_mgb_boot_rom "${gb_sc_mgb_boot_dir}/mgb_boot.bin")
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
set(gb_sc_mgb_tests "")
set(gb_sc_mgb_held_out "")

# Registers one comparison on the MGB: the test's name, the output that
# passes it, then sameboy-compare's command and arguments.
function(gb_sc_mgb_test name pass)
  if(gb_sc_mgb_missing)
    add_test(NAME ${name}@mgb COMMAND "${CMAKE_COMMAND}" -E echo
             "skipped: SameBoy ${GB_SAMEBOY_COMMIT} was not downloaded")
    set_tests_properties(${name}@mgb PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  else()
    add_test(NAME ${name}@mgb
      COMMAND ${gb_sc_mgb} ${ARGN} ${gb_sc_mgb_args})
    set_tests_properties(${name}@mgb PROPERTIES
      PASS_REGULAR_EXPRESSION "${pass}" SKIP_RETURN_CODE 77)
  endif()
  set(gb_sc_mgb_tests ${gb_sc_mgb_tests} ${name}@mgb PARENT_SCOPE)
endfunction()

set(gb_sc_mgb test_power_on_ram)
set(gb_sc_mgb_args "${gb_sc_mgb_boot_rom}" mgb)
gb_sc_mgb_test(sameboy_power_on_ram "1/1 cases passed")
set(gb_sc_mgb sameboy-compare)
set(gb_sc_mgb_args --model mgb --boot-rom "${gb_sc_mgb_boot_rom}")

# The MGB's post-boot state is SameBoy's (D17, fourth step): the two
# committed dumps, regenerated and compared as the DMG-B's are
# (check_dump.cmake). They differ from the DMG-B's in A, $FF, and in wave
# RAM; test_post_boot holds gb_reset() to them.
set(gb_sc_mgb "${CMAKE_COMMAND}")
set(gb_sc_mgb_args -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
foreach(kind zero nonzero)
  gb_sc_mgb_test(sameboy_post_boot_mgb_checksum_${kind} "identical to"
    "-DTOOL=$<TARGET_FILE:sameboy-compare>" -DSB_MODEL=mgb
    "-DBOOT_ROM=${gb_sc_mgb_boot_rom}" -DKIND=checksum-${kind}
    "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-mgb-checksum-${kind}.txt"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-mgb-checksum-${kind}.txt")
  set_tests_properties(sameboy_post_boot_mgb_checksum_${kind}@mgb PROPERTIES
    SKIP_REGULAR_EXPRESSION "skipped")
endforeach()
set(gb_sc_mgb sameboy-compare)
set(gb_sc_mgb_args --model mgb --boot-rom "${gb_sc_mgb_boot_rom}")

foreach(kind zero nonzero)
  gb_sc_mgb_test(sameboy_compare_mgb_boot_rom_checksum_${kind}
    "^no divergence in 2300000 instructions"
    compare --synthetic checksum-${kind} --from 0000
    --max-instructions 2300000)
endforeach()
# cpu_instrs does not finish on an MGB: Blargg's runtime keeps the A the
# boot ROM hands over and takes bit 4 of it for a CGB ($11), which the
# MGB's $FF has too, so after its first test it writes $30 to JOYP and $01
# to KEY1 and runs STOP for a speed switch ($05EF-$060C in the ROM). With
# no row selected nothing wakes a DMG-family CPU from it. Both cores agree
# on the 1,392,797 instructions up to that STOP and then stand still, the
# comparison's end; the DMG-B's test runs all 100,000,000.
gb_sc_mgb_test(sameboy_compare_cpu_instrs
  "^no divergence in 1392797 instructions"
  compare --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000)

foreach(rom IN LISTS gb_sc_oam_bug_synthetic_roms)
  gb_sc_mgb_test(sameboy_compare_${rom}
    "^no divergence in ${gb_sc_oam_bug_synthetic_instructions} instructions"
    compare --synthetic ${rom}
    --max-instructions ${gb_sc_oam_bug_synthetic_instructions})
endforeach()
foreach(rom IN LISTS gb_sc_oam_bug_roms)
  # 7-timing_effect from power-on, as on the DMG-B (above).
  set(instructions 10000000)
  set(from 0100)
  if(rom STREQUAL "7-timing_effect")
    set(instructions 12205200)
    set(from 0000)
  endif()
  gb_sc_mgb_test(sameboy_compare_blargg_oam_bug_${rom}
    "^no divergence in ${instructions} instructions"
    compare --rom "${gb_sc_roms_dir}/blargg/oam_bug/rom_singles/${rom}.gb"
    --from ${from} --max-instructions ${instructions})
endforeach()

# objects-window-lcdc5 and the window-lcdc5 ROMs clear LCDC.5 in mode 3:
# known differences from SameBoy on the DMG-B (phase-12.md, D25), they
# still agree with it in every frame on the MGB, which keeps its landing.
set(gb_sc_mgb_frame_roms ${gb_sc_window_roms})
list(FILTER gb_sc_mgb_frame_roms INCLUDE REGEX
  "^(window-|objects-window-lcdc5$|objects-lcdc1-e(16|17|18|19|20)$)")
foreach(rom IN LISTS gb_sc_mgb_frame_roms)
  gb_sc_mgb_test(sameboy_frames_${rom} "^no difference in 1700 frames"
    frames --synthetic ${rom} --frames 1700)
endforeach()

# The clocks since the last frame by SameBoy's stretches, as on the DMG-B
# (CMakeLists.txt; phase-13.md, D31).
gb_sc_mgb_test(sameboy_frames_icd-lcd-wait-4 "^no difference in 700 frames"
  frames --synthetic icd-lcd-wait-4 --frames 700)

# The five objects-lcdc1 ROMs need H1 on the MGB too, for the clear that
# lands during an object fetch (docs/HACKS.md, H1; phase-12.md, D11): built
# without GB_HACKS each reports the frame the DMG-B's does (CMakeLists.txt,
# gb_sc_hack_frames; measured on the MGB on 2026-12-11).
foreach(entry IN ITEMS e16:338 e17:345 e18:345 e19:338 e20:338)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frame)
  set_property(TEST sameboy_frames_objects-lcdc1-${rom}@mgb APPEND PROPERTY
    LABELS needs-hack)
  if(NOT GB_HACKS AND NOT gb_sc_mgb_missing)
    set_tests_properties(sameboy_frames_objects-lcdc1-${rom}@mgb PROPERTIES
      PASS_REGULAR_EXPRESSION "^frame ${frame} differs")
  endif()
endforeach()

foreach(entry IN LISTS gb_sc_audio_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  gb_sc_mgb_test(sameboy_audio_blargg_dmg_sound_${number}
    "^no difference in ${frames} frames"
    audio --rom "${gb_sc_roms_dir}/blargg/dmg_sound/rom_singles/${rom}.gb"
    --frames ${frames})
  if(NOT number STREQUAL "10")
    list(APPEND gb_sc_mgb_held_out
      sameboy_audio_blargg_dmg_sound_${number}@mgb)
  endif()
endforeach()

gb_sc_mgb_test(sameboy_frames_blargg_halt_bug "^no difference in 500 frames"
  frames --rom "${gb_sc_roms_dir}/blargg/halt_bug.gb" --frames 500)
gb_sc_mgb_test(sameboy_frames_blargg_oam_bug "^no difference in 1900 frames"
  frames --rom "${gb_sc_roms_dir}/blargg/oam_bug/oam_bug.gb" --frames 1900)
if(GB_LOCAL_ROMS STREQUAL "")
  set(gb_sc_mgb_local "GB_LOCAL_ROMS-is-not-set")
else()
  set(gb_sc_mgb_local "${GB_LOCAL_ROMS}")
endif()
gb_sc_mgb_test(sameboy_frames_pokemon_pinball "^no difference in 6000 frames"
  frames --rom
  "${gb_sc_mgb_local}/Pokemon Pinball (Europe) (En,Fr,De,Es,It) (Rumble Version) (SGB Enhanced) (GB Compatible).gbc"
  --rom-sha256
  6c98bfb838beb284be3665b3bc60db33fdce8fbd60544f6ee203ef0ba06d571e
  --frames 6000
  --input-file "${CMAKE_CURRENT_SOURCE_DIR}/scripts/pokemon-pinball.txt")
# Mooneye's madness/mgb_oam_dma_halt_sprites passes on gb-c's MGB, which
# draws the object its picture shows from the OAM bus a HALT holds
# (tests/roms/mooneye.cmake; ppu.c, dma_held), and fails on SameBoy's,
# which draws none: a difference of kind (b), by the maintainer's
# decisions of 2026-12-21 and 2026-12-22
# (docs/research/dmg-revisions.md, "The MGB's OAM DMA held by HALT"). The
# comparison is held to it: the first frame with the object, 12 past the
# boot ROM's 334.
gb_sc_mgb_test(sameboy_frames_mooneye_mgb_oam_dma_halt_sprites
  "^frame 346 differs\n 42 SameBoy" frames --rom
  "${gb_sc_roms_dir}/mooneye-test-suite/madness/mgb_oam_dma_halt_sprites.gb"
  --frames 450)
list(APPEND gb_sc_mgb_held_out sameboy_frames_blargg_halt_bug@mgb
  sameboy_frames_blargg_oam_bug@mgb sameboy_frames_pokemon_pinball@mgb
  sameboy_frames_mooneye_mgb_oam_dma_halt_sprites@mgb)
set_property(TEST sameboy_frames_pokemon_pinball@mgb APPEND PROPERTY
  LABELS local)

set(gb_sc_mgb_pending "")
foreach(test IN LISTS gb_sc_mgb_tests)
  if(test IN_LIST gb_sc_mgb_held_out)
    set_property(TEST ${test} APPEND PROPERTY
      LABELS phase12 sameboy-compare held-out gate model-mgb)
  else()
    set_property(TEST ${test} APPEND PROPERTY
      LABELS phase12 sameboy-compare gate model-mgb)
    if(test IN_LIST gb_sc_mgb_pending AND NOT gb_sc_mgb_missing)
      set_tests_properties(${test} PROPERTIES
        PASS_REGULAR_EXPRESSION "${GB_MODEL_REFUSED}")
    endif()
  endif()
endforeach()

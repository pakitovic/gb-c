# Phase 15: the CGB-E against SameBoy's GB_MODEL_CGB_E.
#
# docs/research/phase-15.md, D9, D10, D17 and "Test lists": both cores run
# as the model (--model cgb-e) with cgbE_boot.bin, the boot ROM the CGB-E
# has of its own (tests/roms/bootroms.cmake). What this list holds is the
# part of the gate the bench of earlier phases already judges:
#
#   - the boot ROM from $0000 with a DMG cartridge, with a zero and a
#     non-zero header checksum, as phases 4, 12 and 13 did for theirs;
#   - Blargg's cpu_instrs from the $0100 handoff;
#   - the picture, compared as 15-bit colours (D10;
#     tools/sameboy-compare/colour.h), on cgb-acid2.
#
# The rest of the gate comes with the step that builds its mechanism (D17):
# the power-on RAM and the post-boot dumps with the third, the boot ROM
# with a CGB cartridge with the fifth, the synthetic sweeps of each
# register with theirs.
#
# Every one is pending while the core refuses the model
# (tests/roms/models.cmake, GB_ROM_PENDING_MODELS): it passes only on the
# tool's report of that refusal (GB_MODEL_REFUSED), so a usage error or a
# crash stays red. The step that lands the model in the core empties
# gb_sc_cgb_pending or gives each test left in it the first difference it
# must report. The instruction and frame counts are the DMG-B's budgets
# and are measured against SameBoy then. A missing ROM or boot ROM exits
# 77 (skipped).
#
# Included twice by CMakeLists.txt: with SameBoy built, and with
# gb_sc_cgb_missing set when it was not downloaded, where every test is
# listed and skipped as the DMG-B's are.
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
set(gb_sc_cgb_tests "")

# Registers one comparison on a CGB model: the model, the test's name,
# the output that passes it, then the command and its arguments.
function(gb_sc_cgb_test model name pass)
  if(gb_sc_cgb_missing)
    add_test(NAME ${name}@${model} COMMAND "${CMAKE_COMMAND}" -E echo
             "skipped: SameBoy ${GB_SAMEBOY_COMMIT} was not downloaded")
    set_tests_properties(${name}@${model} PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  else()
    add_test(NAME ${name}@${model} COMMAND ${ARGN})
    set_tests_properties(${name}@${model} PROPERTIES
      PASS_REGULAR_EXPRESSION "${pass}" SKIP_RETURN_CODE 77)
  endif()
  set_property(TEST ${name}@${model} APPEND PROPERTY
    LABELS phase15 sameboy-compare gate model-${model})
  set(gb_sc_cgb_tests ${gb_sc_cgb_tests} ${name}@${model} PARENT_SCOPE)
endfunction()

gb_rom_source_status(cgbe-boot-rom gb_sc_cgb_boot_dir gb_sc_cgb_boot_status)
set(gb_sc_cgb_boot_rom "${gb_sc_cgb_boot_dir}/cgbE_boot.bin")
set(gb_sc_cgb_args --model cgb-e --boot-rom "${gb_sc_cgb_boot_rom}")

foreach(kind zero nonzero)
  gb_sc_cgb_test(cgb-e sameboy_compare_cgb-e_boot_rom_checksum_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic checksum-${kind} --from 0000
    --max-instructions 2300000 ${gb_sc_cgb_args})
endforeach()
gb_sc_cgb_test(cgb-e sameboy_compare_cpu_instrs
  "^no divergence in 100000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000 ${gb_sc_cgb_args})
gb_sc_cgb_test(cgb-e sameboy_frames_cgb-acid2
  "^no difference in 450 frames"
  sameboy-compare frames
  --rom "${gb_sc_roms_dir}/cgb-acid2/cgb-acid2.gbc" --frames 450
  ${gb_sc_cgb_args})

set(gb_sc_cgb_pending ${gb_sc_cgb_tests})
if(NOT gb_sc_cgb_missing)
  foreach(test IN LISTS gb_sc_cgb_pending)
    set_property(TEST ${test} APPEND PROPERTY LABELS pending)
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "${GB_MODEL_REFUSED}")
  endforeach()
endif()

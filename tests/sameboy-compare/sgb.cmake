# Phase 13: the SGB and the SGB2 against SameBoy's
# GB_MODEL_SGB_NTSC_NO_SFC and GB_MODEL_SGB2_NO_SFC.
#
# docs/research/phase-13.md, D5, D6, D12, D22 and "Test lists": both cores
# run as the model (--model sgb or sgb2) with its boot ROM, SameBoy as its
# _NO_SFC model, the Game Boy side alone, as gb-c's core is (D12, amended;
# tools/sameboy-compare/sameboy_side.c). What this list holds is the part
# of the gate the bench of earlier phases already judges:
#
#   - the power-on RAM of each (M2; the SGB2's WRAM is its own, D22);
#   - each boot ROM from $0000, with a zero and a non-zero header
#     checksum, as phases 4 and 12 did for the DMG-B and the MGB;
#   - Blargg's cpu_instrs from the $0100 handoff on the SGB;
#   - phase 5's synthetic OAM sweeps on both: the SGB2's OAM corruption
#     reads differ from the DMG-B's and the SGB's do not (M3; D22).
#
# The second step (D17) landed the three models in the core, with the
# post-boot dumps of both, regenerated here from SameBoy and compared as
# the DMG-B's and the MGB's are (check_dump.cmake); test_post_boot holds
# gb_reset() to them and test_boot_handoff@sgb, @sgb-pal and @sgb2
# (CMakeLists.txt) to gb-c's own run of each boot ROM. The third step
# landed the SGB2's OAM corruption reads (M3, i), which the read sweeps
# here hold: each of its three formulas turns one of them red when it is
# taken out (docs/research/phase-13.md, "Step 3 as built").
#
# The rest of the gate comes with the step that builds its bench: the
# ROMs of M3's other cases with the ICD interface, and the comparison of the composed
# 256x224 picture (D13's ROMs, the commercial ones) with the library.
#
# The instruction counts are the DMG-B's budgets. A missing ROM or boot
# ROM exits 77 (skipped).
#
# Included twice by CMakeLists.txt: with SameBoy built, and with
# gb_sc_sgb_missing set when it was not downloaded, where every test is
# listed and skipped as the DMG-B's are.
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
set(gb_sc_sgb_tests "")

# Registers one comparison on an SGB model: the model, the test's name,
# the output that passes it, then the command and its arguments.
function(gb_sc_sgb_test model name pass)
  if(gb_sc_sgb_missing)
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
    LABELS phase13 sameboy-compare gate model-${model})
  set(gb_sc_sgb_tests ${gb_sc_sgb_tests} ${name}@${model} PARENT_SCOPE)
endfunction()

foreach(model sgb sgb2)
  gb_rom_source_status(${model}-boot-rom gb_sc_sgb_boot_dir
                       gb_sc_sgb_boot_status)
  set(gb_sc_sgb_boot_rom "${gb_sc_sgb_boot_dir}/${model}_boot.bin")
  set(gb_sc_sgb_args --model ${model} --boot-rom "${gb_sc_sgb_boot_rom}")

  gb_sc_sgb_test(${model} sameboy_power_on_ram "1/1 cases passed"
    test_power_on_ram "${gb_sc_sgb_boot_rom}" ${model})
  foreach(kind zero nonzero)
    set(gb_sc_sgb_dump post-boot-${model}-checksum-${kind}.txt)
    gb_sc_sgb_test(${model} sameboy_post_boot_${model}_checksum_${kind}
      "identical to"
      "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
      -DSB_MODEL=${model} "-DBOOT_ROM=${gb_sc_sgb_boot_rom}"
      -DKIND=checksum-${kind}
      "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/${gb_sc_sgb_dump}"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${gb_sc_sgb_dump}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
    if(NOT gb_sc_sgb_missing)
      set_tests_properties(sameboy_post_boot_${model}_checksum_${kind}@${model}
        PROPERTIES SKIP_REGULAR_EXPRESSION "skipped")
    endif()
    gb_sc_sgb_test(${model} sameboy_compare_${model}_boot_rom_checksum_${kind}
      "^no divergence in 2300000 instructions"
      sameboy-compare compare --synthetic checksum-${kind} --from 0000
      --max-instructions 2300000 ${gb_sc_sgb_args})
  endforeach()
  if(model STREQUAL "sgb")
    gb_sc_sgb_test(sgb sameboy_compare_cpu_instrs
      "^no divergence in 100000000 instructions"
      sameboy-compare compare
      --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
      --max-instructions 100000000 ${gb_sc_sgb_args})
  endif()
  # The OAM sweeps on both: the SGB2 has reads of its own, and the SGB
  # reads as the DMG-B, which they hold too (M3, i).
  foreach(rom IN LISTS gb_sc_oam_bug_synthetic_roms)
    gb_sc_sgb_test(${model} sameboy_compare_${rom}
      "^no divergence in ${gb_sc_oam_bug_synthetic_instructions} instructions"
      sameboy-compare compare --synthetic ${rom}
      --max-instructions ${gb_sc_oam_bug_synthetic_instructions}
      ${gb_sc_sgb_args})
  endforeach()
endforeach()

# The SGB on a PAL Super NES runs the SGB's boot ROM and differs from it
# only in its rate, which nothing in the core reads but the cartridge
# clocks: one trace of the boot ROM holds that to SameBoy's PAL model.
gb_rom_source_status(sgb-boot-rom gb_sc_sgb_boot_dir gb_sc_sgb_boot_status)
foreach(kind zero nonzero)
  gb_sc_sgb_test(sgb-pal sameboy_compare_sgb-pal_boot_rom_checksum_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic checksum-${kind} --from 0000
    --max-instructions 2300000 --model sgb-pal
    --boot-rom "${gb_sc_sgb_boot_dir}/sgb_boot.bin")
endforeach()

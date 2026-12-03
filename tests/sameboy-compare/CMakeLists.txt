# Self-tests of tools/sameboy-compare (docs/ROADMAP.md, phase 1 gate,
# criteria 4 and 5; docs/research/phase-1.md, "D5 refined for gate criteria
# 4 and 5").

set(gb_sc_labels "phase1;sameboy-compare")

# --- Unit tests, no SameBoy: every CI job ----------------------------------------

# The comparator on synthetic traces.
gb_add_test(test_sameboy_compare test_compare.c)
target_link_libraries(test_sameboy_compare PRIVATE gbsc)

# The synthetic ROMs' header.
gb_add_test(test_sameboy_compare_rom test_rom.c)
target_link_libraries(test_sameboy_compare_rom PRIVATE gbsc)

# gb-c's post-boot state against the committed dumps (docs/research/
# phase-3.md, D6): reads the core's private header for the system counter.
gb_add_test(test_post_boot test_post_boot.c)
target_link_libraries(test_post_boot PRIVATE gbsc)
target_include_directories(test_post_boot PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
target_compile_definitions(test_post_boot PRIVATE
  "GB_POST_BOOT_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"")
set_tests_properties(test_post_boot PROPERTIES LABELS "phase3;core")

# How SameBoy is fetched, against a local git repository. The git found
# here is passed on: in script mode FindGit misses the Windows install
# that the configure finds (MinGW job).
find_package(Git QUIET)
if(GIT_FOUND)
  add_test(NAME gb_fetch_sameboy_pins_commit
    COMMAND "${CMAKE_COMMAND}"
            "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_fetch_sameboy_test"
            "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_fetch_sameboy.cmake")
  set(gb_sc_fetch_test gb_fetch_sameboy_pins_commit)
endif()

set_tests_properties(test_sameboy_compare test_sameboy_compare_rom
  ${gb_sc_fetch_test} PROPERTIES LABELS "${gb_sc_labels}")

# --- Tests that run SameBoy: native GCC and Clang jobs ---------------------------

set(gb_sc_tests
  sameboy_vs_sameboy
  sameboy_compare_empty_core
  sameboy_post_boot_dmg_checksum_zero
  sameboy_post_boot_dmg_checksum_nonzero
  sameboy_compare_cpu_instrs_until_ly
  sameboy_power_on_ram)

if(NOT GB_SAMEBOY_STATUS STREQUAL "OK")
  # Disabled by GB_SAMEBOY_COMPARE (MSVC, MinGW, cross builds): not even
  # listed. Enabled but not downloaded: listed and skipped.
  if(GB_SAMEBOY_STATUS STREQUAL "MISSING")
    foreach(test IN LISTS gb_sc_tests)
      add_test(NAME ${test} COMMAND "${CMAKE_COMMAND}" -E echo
               "skipped: SameBoy ${GB_SAMEBOY_COMMIT} was not downloaded")
      set_tests_properties(${test} PROPERTIES
        LABELS "${gb_sc_labels}" SKIP_REGULAR_EXPRESSION "skipped")
    endforeach()
  endif()
  return()
endif()

# The boot ROM (tests/roms/bootroms.cmake). Its path is passed even when it
# is missing: every test then reports skipped.
gb_rom_source_status(dmg-boot-rom gb_sc_boot_dir gb_sc_boot_status)
set(gb_sc_boot_rom "${gb_sc_boot_dir}/dmg_boot.bin")

# Two SameBoy instances, one with a register altered at instruction N.
add_executable(test_sameboy_vs_sameboy test_sameboy_vs_sameboy.c)
set_target_properties(test_sameboy_vs_sameboy PROPERTIES
  C_STANDARD 11 C_EXTENSIONS ON)
target_link_libraries(test_sameboy_vs_sameboy PRIVATE gbt gbsc_sameboy)
add_test(NAME sameboy_vs_sameboy
  COMMAND test_sameboy_vs_sameboy "${gb_sc_boot_rom}")

# SameBoy against gb-c's empty core: it never fetches an opcode, so the
# comparison stops at the first entry, not in a hang.
add_test(NAME sameboy_compare_empty_core
  COMMAND sameboy-compare-empty-core compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic checksum-zero)
set_tests_properties(sameboy_compare_empty_core PROPERTIES
  PASS_REGULAR_EXPRESSION "divergence at entry 0: missing")

# The committed post-boot dumps, regenerated and compared.
foreach(kind zero nonzero)
  set(test sameboy_post_boot_dmg_checksum_${kind})
  add_test(NAME ${test}
    COMMAND "${CMAKE_COMMAND}"
            "-DTOOL=$<TARGET_FILE:sameboy-compare>"
            "-DBOOT_ROM=${gb_sc_boot_rom}"
            "-DKIND=checksum-${kind}"
            "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-dmg-checksum-${kind}.txt"
            "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-dmg-checksum-${kind}.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
  set_tests_properties(${test} PROPERTIES SKIP_REGULAR_EXPRESSION "skipped")
endforeach()

# Phase 3 gate, criterion 3 (docs/research/phase-3.md, D9): gb-c and
# SameBoy agree on Blargg's combined cpu_instrs from the $0100 handoff
# until the first read of LY, where gb-c, with no PPU, reads $FF (D5). The
# only accepted divergence is A, right after an LDH A,($44): the entry
# before it in gb-c's history fetched F0 44. The full comparison is a
# phase 4 gate criterion. A missing ROM archive exits 77 (skipped).
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
add_test(NAME sameboy_compare_cpu_instrs_until_ly
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
          --max-instructions 100000000)
set_tests_properties(sameboy_compare_cpu_instrs_until_ly PROPERTIES
  PASS_REGULAR_EXPRESSION
  "divergence at entry [0-9]+: A\n.*PCMEM:F0,44,[0-9A-F,]+ CY:[0-9]+\nSameBoy, entry")
# gb-c's power-on WRAM, HRAM and OAM against SameBoy's, both drawn from the
# same seed (docs/research/phase-4.md, D6).
add_executable(test_power_on_ram test_power_on_ram.c)
target_link_libraries(test_power_on_ram PRIVATE gbt gbsc_sameboy gb::core)
add_test(NAME sameboy_power_on_ram
  COMMAND test_power_on_ram "${gb_sc_boot_rom}")

set_tests_properties(sameboy_vs_sameboy sameboy_compare_empty_core
  sameboy_compare_cpu_instrs_until_ly sameboy_power_on_ram
  PROPERTIES SKIP_RETURN_CODE 77)
set_tests_properties(${gb_sc_tests} PROPERTIES LABELS "${gb_sc_labels}")
set_tests_properties(sameboy_compare_cpu_instrs_until_ly PROPERTIES
  LABELS "phase3;sameboy-compare;gate")

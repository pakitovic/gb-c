# Downloaded test ROM suites and boot ROMs (docs/research/phase-1.md,
# "D3 refined for gate criterion 2").
#
# Sources are downloaded and verified at configure time, never committed
# (AGENTS.md, rule 10). A source that cannot be reached is reported missing
# and its tests report skipped; a wrong SHA-256, or a listed ROM missing
# from a verified source, stops the configure.
#
# The lists hold the gate and held-out tests of each phase as that phase is
# prepared.
# Tests of a phase later than GB_ACTIVE_PHASE are registered disabled.
# Tests of the active phase whose mechanism has not landed are pending
# (pending.cmake), and its held-out tests are disabled until the phase is
# closed with GB_RUN_HELD_OUT=ON (cmake/GbRomTest.cmake).

option(GB_RUN_HELD_OUT
  "Run the held-out ROM tests of the active phase (phase closing)" OFF)

foreach(list pending models long sources bootroms blargg mooneye gbmicrotest
             acid shootout ashiepaws mealybug age same-suite wilbertpol docboy
             little-things-gb rtc3test gambatte mbc3-tester turtle-tests
             nitro2k01 cgb gambatte-cgb docboy-cgb magen agb gbc-hw-tests
             vibe-gb-tests frontend state link dmg07 printer)
  include("${CMAKE_CURRENT_SOURCE_DIR}/${list}.cmake")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/${list}.cmake")
endforeach()
gb_rom_check_pending()
gb_rom_check_models()
gb_rom_check_long()
gb_rom_check_active_phase()
gb_rom_write_tests()

# --- Self-test of the download and check machinery (phase 1 gate) ----------
add_test(NAME gb_rom_source_verifies_sha256
  COMMAND "${CMAKE_COMMAND}"
          "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
          "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_rom_source_test"
          "-DGENERATOR=${CMAKE_GENERATOR}"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_rom_source.cmake")
# A source pinned by a commit is fetched with git (phase-15.md, D20).
find_package(Git QUIET)
if(GIT_FOUND)
  add_test(NAME gb_rom_source_pins_commit
    COMMAND "${CMAKE_COMMAND}"
            "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_rom_source_commit_test"
            "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_rom_source_commit.cmake")
  set_tests_properties(gb_rom_source_pins_commit PROPERTIES
    LABELS "phase15;romtest")
endif()
set_tests_properties(gb_rom_source_verifies_sha256 PROPERTIES
  LABELS "phase1;romtest")

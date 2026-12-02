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

foreach(list sources bootroms blargg mooneye gbmicrotest)
  include("${CMAKE_CURRENT_SOURCE_DIR}/${list}.cmake")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/${list}.cmake")
endforeach()

# --- Self-test of the download and check machinery (phase 1 gate) ----------
add_test(NAME gb_rom_source_verifies_sha256
  COMMAND "${CMAKE_COMMAND}"
          "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
          "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_rom_source_test"
          "-DGENERATOR=${CMAKE_GENERATOR}"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_rom_source.cmake")
set_tests_properties(gb_rom_source_verifies_sha256 PROPERTIES
  LABELS "phase1;romtest")

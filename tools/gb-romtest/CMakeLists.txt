# gb-romtest: runs one test ROM and prints its verdict
# (docs/research/phase-1.md, D1-D4). Registered as CTest tests with
# gb_rom_test() (cmake/GbRomTest.cmake).

# Detectors and PNG decoder: pure code, unit-tested on their own
# (tests/romtest/). The input script, SHA-256 and the hashes come from
# tools/common/. They need the API's types (detect.h includes gb/gb.h),
# not the core's code: gb-romtest chooses which core it links below.
# Linking gb::core here also put libgb_core.a twice on the link line of
# tests that link gb::core themselves, which Apple's linker reports as
# "ignoring duplicate libraries".
add_library(romtest STATIC detect.c png.c)
target_include_directories(romtest PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(romtest PUBLIC gb_compile_options gb::headers
  bench_common)
if(MSVC)
  # fopen(), vsnprintf() and friends are standard C; MSVC's C4996 would
  # reject them.
  target_compile_definitions(romtest PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

# Which core gb-romtest measures: the real one, gb::core, since phase 3.
# The empty core stays as gb-romtest-empty-core for the phase 1
# self-tests, which show that every detector reports fail or timeout when
# the core does nothing (tests/romtest/; docs/ROADMAP.md, phase 1 gate).
set(gb_empty_core_source "${CMAKE_CURRENT_SOURCE_DIR}/empty_core.c")
# tools/sameboy-compare builds the same two variants.
set(gb_empty_core_source "${gb_empty_core_source}" PARENT_SCOPE)

# The save-state round trip's scrambler (docs/research/phase-11.md, D22):
# a bench helper that knows the core's private layout, kept with the test
# harness and built here, since gb-romtest is built without the tests too.
add_library(core_scramble STATIC
  "${PROJECT_SOURCE_DIR}/tests/harness/scramble.c")
target_include_directories(core_scramble
  PUBLIC "${PROJECT_SOURCE_DIR}/tests/harness"
  PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
target_link_libraries(core_scramble PUBLIC gb_compile_options gb::headers)

add_executable(gb-romtest main.c)
target_link_libraries(gb-romtest PRIVATE romtest core_scramble gb::link
  gb::core gb::sgb)

# The empty core has no layout to scramble: --scramble is refused there.
add_executable(gb-romtest-empty-core main.c "${gb_empty_core_source}")
target_link_libraries(gb-romtest-empty-core PRIVATE romtest gb::link
  gb::sgb)
target_compile_definitions(gb-romtest-empty-core PRIVATE
  GB_ROMTEST_EMPTY_CORE=1)

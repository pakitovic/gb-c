# gb-romtest: runs one test ROM and prints its verdict
# (docs/research/phase-1.md, D1-D4). Registered as CTest tests with
# gb_rom_test() (cmake/GbRomTest.cmake).

# Detectors, PNG decoder and SHA-256: pure code, unit-tested on their own
# (tests/romtest/).
add_library(romtest STATIC detect.c png.c sha256.c)
target_include_directories(romtest PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(romtest PUBLIC gb_compile_options gb::core)
if(MSVC)
  # fopen(), vsnprintf() and friends are standard C; MSVC's C4996 would
  # reject them.
  target_compile_definitions(romtest PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

# Which core gb-romtest measures. Phase 1 has no emulation: gb-romtest is
# linked with the empty core and every ROM test must report fail or
# timeout. The phase that brings the core up links gb::core instead.
set(gb_romtest_core_source "${CMAKE_CURRENT_SOURCE_DIR}/empty_core.c")
# tools/sameboy-compare measures the same core.
set(gb_romtest_core_source "${gb_romtest_core_source}" PARENT_SCOPE)

add_executable(gb-romtest main.c "${gb_romtest_core_source}")
target_link_libraries(gb-romtest PRIVATE romtest)

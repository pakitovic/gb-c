# Code shared by the test benches (docs/research/phase-9.md, D15):
# gb-romtest, tools/sameboy-compare and, from phase 9's fifth step, the
# SDL3 frontend's headless mode. The input script, the model names, SHA-256,
# the frame and audio hashes and the link port's bytes (serial_bits.c;
# docs/research/phase-14.md, D5) are pure code, unit-tested on their own (tests/romtest/).
# None of their headers includes gb/gb.h, whose names clash with SameBoy's
# in tools/sameboy-compare. Bench code only: the SDL3 player does not link
# it, but for SHA-256, a library of its own, with which it checks the boot
# ROM it is given (docs/research/phase-9.md, D13).
add_library(gb_sha256 STATIC sha256.c)
target_include_directories(gb_sha256 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gb_sha256 PRIVATE gb_compile_options)

# model.c maps the benches' model names to the core's gb_model, so it alone
# includes gb/gb.h, privately (docs/research/phase-12.md, D7).
add_library(bench_common STATIC hashes.c model.c script.c serial_bits.c)
target_include_directories(bench_common PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bench_common PUBLIC gb_compile_options gb_sha256
  PRIVATE gb::headers)
if(MSVC)
  # script.c's sscanf() is standard C; MSVC's C4996 would reject it.
  target_compile_definitions(bench_common PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

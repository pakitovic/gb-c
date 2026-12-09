# Code shared by the test benches (docs/research/phase-9.md, D15):
# gb-romtest, tools/sameboy-compare and, from phase 9's fifth step, the
# SDL3 frontend's headless mode. The input script, SHA-256 and the frame
# and audio hashes are pure code, unit-tested on their own (tests/romtest/).
# None of their headers includes gb/gb.h, whose names clash with SameBoy's
# in tools/sameboy-compare. Bench code only: the SDL3 player does not link
# it.
add_library(bench_common STATIC hashes.c script.c sha256.c)
target_include_directories(bench_common PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(bench_common PUBLIC gb_compile_options)

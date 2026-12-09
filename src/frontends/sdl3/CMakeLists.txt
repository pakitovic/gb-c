# The SDL3 frontend (docs/research/phase-9.md, D12, D15). Two parts:
#
#   loop/       the loop with no SDL: pacing, rewind, the picture tables and
#               the rumble average; C17 under the core's rules, built and
#               tested on every CI target
#   headless.c  the loop with no window and no audio device, printing the
#               frame and audio hashes gb-romtest --hashes prints (D20);
#               bench code links it: the input script and the hashes
#
# The SDL3 layer itself comes with phase 9's sixth step.
add_library(gb_frontend_loop STATIC loop/loop.c loop/picture.c loop/rewind.c)
target_include_directories(gb_frontend_loop PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gb_frontend_loop
  PUBLIC gb::core gb::audio
  PRIVATE gb_compile_options)
if(NOT MSVC)
  target_link_libraries(gb_frontend_loop PUBLIC m) # picture.c: pow()
endif()

add_executable(gb-headless headless.c)
target_link_libraries(gb-headless PRIVATE
  gb_frontend_loop bench_common gb::persist gb_compile_options)
if(MSVC)
  target_compile_definitions(gb-headless PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

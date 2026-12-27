# The Four Player Adapter library (include/gb/gb_dmg07.h;
# docs/research/phase-17.md, D7, "Step 2 as built").

# The library over a fake core, which stands in for gb::core at link time
# (fake_core.h): not gb_add_test(), which links the real one.
add_library(dmg07_fake_core STATIC fake_core.c)
target_include_directories(dmg07_fake_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dmg07_fake_core
  PUBLIC gb_headers
  PRIVATE gb_compile_options)

add_executable(test_dmg07 test_dmg07.c)
target_link_libraries(test_dmg07 PRIVATE gbt gb::dmg07 dmg07_fake_core)
add_test(NAME test_dmg07 COMMAND test_dmg07)
set_tests_properties(test_dmg07 PROPERTIES LABELS "phase17;dmg07")

# And over real ones.
gb_add_test(test_dmg07_core test_dmg07_core.c)
target_link_libraries(test_dmg07_core PRIVATE gb::dmg07)
set_tests_properties(test_dmg07_core PROPERTIES LABELS "phase17;dmg07")

# Whole programs on one to four real consoles (bench.h; phase-17.md, "Step 3
# as built"): the synthetic ROM, whose header gbsc writes.
gb_add_test(test_dmg07_session test_dmg07_session.c adapter_rom.c bench.c)
target_link_libraries(test_dmg07_session PRIVATE gb::dmg07 core_scramble gbsc)
set_tests_properties(test_dmg07_session PROPERTIES LABELS "phase17;dmg07")

# And Den of Snakes; tests/roms/dmg07.cmake has the games.
add_executable(dmg07-snakes snakes.c bench.c)
target_link_libraries(dmg07-snakes PRIVATE gb::dmg07 gb::core core_scramble
  bench_common gb_compile_options)
if(MSVC)
  target_compile_definitions(dmg07-snakes PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# And a session cut by states, whose ROMs the headless mode then runs;
# tests/roms/dmg07.cmake has the sessions.
add_executable(dmg07-session session.c adapter_rom.c bench.c)
target_link_libraries(dmg07-session PRIVATE gb::dmg07 gb::core core_scramble
  gbsc bench_common gb_compile_options)
if(MSVC)
  target_compile_definitions(dmg07-session PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# And a commercial game, from a plan of what its players press;
# tests/roms/dmg07.cmake has the games.
add_executable(dmg07-game game.c bench.c)
target_link_libraries(dmg07-game PRIVATE gb::dmg07 gb::core core_scramble
  bench_common gb_compile_options)
if(MSVC)
  target_compile_definitions(dmg07-game PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The synthetic ROMs that check that bench (tests/cmake/adapter_game.cmake).
add_executable(dmg07-game-rom game_rom.c adapter_rom.c)
target_link_libraries(dmg07-game-rom PRIVATE gbsc gb_compile_options)
if(MSVC)
  target_compile_definitions(dmg07-game-rom PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Replays a capture of a real adapter; tests/roms/dmg07.cmake has the four.
add_executable(dmg07-replay replay.c)
target_link_libraries(dmg07-replay PRIVATE gb::dmg07 dmg07_fake_core
  gb_compile_options)
if(MSVC)
  # fopen() is standard C; MSVC's C4996 would reject it.
  target_compile_definitions(dmg07-replay PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

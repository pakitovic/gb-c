# The Game Boy Printer library (include/gb/gb_printer.h;
# docs/research/phase-18.md, D7, "Step 1 as built").

# It needs no core, so not gb_add_test(), which links it.
add_executable(test_printer test_printer.c)
target_link_libraries(test_printer PRIVATE gbt gb::printer gb_compile_options)
add_test(NAME test_printer COMMAND test_printer)
# The same rules, on a printer cut by save states (phase-18.md, D8).
add_test(NAME test_printer_cut COMMAND test_printer --cut)
set_tests_properties(test_printer test_printer_cut PROPERTIES
  LABELS "phase18;printer")

# And over a real core, which runs the synthetic ROM whose header gbsc writes
# (printer_rom.h; phase-18.md, "Step 2 as built").
gb_add_test(test_printer_core test_printer_core.c printer_rom.c)
target_link_libraries(test_printer_core PRIVATE gb::printer gbsc)
set_tests_properties(test_printer_core PROPERTIES LABELS "phase18;printer")

# The save state (phase-18.md, "Step 4 as built").
gb_add_test(test_printer_state test_printer_state.c printer_rom.c)
target_link_libraries(test_printer_state PRIVATE gb::printer gb::persist gbsc)
set_tests_properties(test_printer_state PROPERTIES LABELS "phase18;printer")

# Replays a recording of a real printer; tests/roms/printer.cmake has them.
add_executable(printer-replay replay.c paper.c)
target_link_libraries(printer-replay PRIVATE gb_frontend_loop gb_sha256
  gb_compile_options)
if(MSVC)
  # fopen() is standard C; MSVC's C4996 would reject it.
  target_compile_definitions(printer-replay PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# What the ROM gbprinter must print; tests/roms/printer.cmake runs it.
add_executable(gbprinter gbprinter.c)
target_link_libraries(gbprinter PRIVATE gb_compile_options)
if(MSVC)
  target_compile_definitions(gbprinter PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# A commercial game that prints, from a plan of what its player does;
# tests/roms/printer.cmake has the games.
add_executable(printer-game game.c paper.c)
target_link_libraries(printer-game PRIVATE gb::printer gb::core bench_common
  gb_compile_options)
if(MSVC)
  target_compile_definitions(printer-game PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The synthetic ROM that checks that bench (tests/cmake/printer_game.cmake).
add_executable(printer-game-rom game_rom.c printer_rom.c)
target_link_libraries(printer-game-rom PRIVATE gbsc gb_compile_options)
if(MSVC)
  target_compile_definitions(printer-game-rom PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Unit tests of the SDL3 frontend's loop with no SDL (docs/research/
# phase-9.md, D18, D19, D24, D25): the rewind buffer, the picture tables,
# the loop on the real core, and the models the player offers
# (docs/research/phase-12.md, D23). The hash comparisons with gb-romtest are
# ROM tests (tests/roms/frontend.cmake).
# Not gb_add_test(): it links gb::core ahead of gb_frontend_loop, which
# links it again after itself, and Apple's linker warns about the repeated
# static library. gb_frontend_loop brings the core.
foreach(test rewind picture loop settings battery_policy menu model grid)
  add_executable(test_frontend_${test} test_${test}.c)
  target_link_libraries(test_frontend_${test} PRIVATE gbt gb_frontend_loop)
  add_test(NAME test_frontend_${test} COMMAND test_frontend_${test})
  set_tests_properties(test_frontend_${test} PROPERTIES
    LABELS "phase9;frontend")
endforeach()
# The loop's test reads the hidden-layer masks a restore must set again,
# which live inside gb_core_t (D16).
target_include_directories(test_frontend_loop PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")

# The colour correction (docs/research/phase-15.md, the addendum of D16).
add_executable(test_frontend_colour test_colour.c)
target_link_libraries(test_frontend_colour PRIVATE gbt gb_frontend_loop)
add_test(NAME test_frontend_colour COMMAND test_frontend_colour)
set_tests_properties(test_frontend_colour PROPERTIES
  LABELS "phase15;frontend")

# The borrowed border (docs/research/phase-13.md, D25), on the synthetic
# SGB ROMs of tools/sameboy-compare (gbsc, which needs no SameBoy).
add_executable(test_frontend_border test_border.c)
target_link_libraries(test_frontend_border PRIVATE gbt gb_frontend_loop gbsc)
add_test(NAME test_frontend_border COMMAND test_frontend_border)
set_tests_properties(test_frontend_border PROPERTIES
  LABELS "phase13;frontend")
# The .sav policy writes into a scratch folder of the build tree.
set(gb_battery_test_dir "${CMAKE_CURRENT_BINARY_DIR}/battery-scratch")
file(MAKE_DIRECTORY "${gb_battery_test_dir}/saves")
target_compile_definitions(test_frontend_battery_policy PRIVATE
  GB_BATTERY_TEST_DIR="${gb_battery_test_dir}")

# The printer's roll of paper (docs/research/phase-18.md, its addendum).
add_executable(test_frontend_paper test_paper.c)
target_link_libraries(test_frontend_paper PRIVATE gbt gb_frontend_loop)
add_test(NAME test_frontend_paper COMMAND test_frontend_paper)
set_tests_properties(test_frontend_paper PROPERTIES
  LABELS "phase18;frontend;printer")

# The printer on the loop's port (docs/research/phase-18.md, "Step 3 as
# built"), with the ROM that prints of tests/printer.
add_executable(test_frontend_printer test_printer.c
  "${PROJECT_SOURCE_DIR}/tests/printer/printer_rom.c")
target_include_directories(test_frontend_printer PRIVATE
  "${PROJECT_SOURCE_DIR}/tests/printer")
target_link_libraries(test_frontend_printer PRIVATE gbt gb_frontend_loop gbsc)
add_test(NAME test_frontend_printer COMMAND test_frontend_printer)
set_tests_properties(test_frontend_printer PROPERTIES
  LABELS "phase18;frontend;printer")

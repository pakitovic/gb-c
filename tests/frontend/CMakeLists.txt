# Unit tests of the SDL3 frontend's loop with no SDL (docs/research/
# phase-9.md, D18, D19, D24, D25): the rewind buffer, the picture tables,
# and the loop on the real core. The hash comparisons with gb-romtest are
# ROM tests (tests/roms/frontend.cmake).
foreach(test rewind picture loop settings battery_policy menu)
  gb_add_test(test_frontend_${test} test_${test}.c)
  target_link_libraries(test_frontend_${test} PRIVATE gb_frontend_loop)
  set_tests_properties(test_frontend_${test} PROPERTIES
    LABELS "phase9;frontend")
endforeach()
# The loop's test reads the hidden-layer masks a restore must set again,
# which live inside gb_core_t (D16).
target_include_directories(test_frontend_loop PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
# The .sav policy writes into a scratch folder of the build tree.
set(gb_battery_test_dir "${CMAKE_CURRENT_BINARY_DIR}/battery-scratch")
file(MAKE_DIRECTORY "${gb_battery_test_dir}/saves")
target_compile_definitions(test_frontend_battery_policy PRIVATE
  GB_BATTERY_TEST_DIR="${gb_battery_test_dir}")

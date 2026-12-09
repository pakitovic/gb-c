# Unit tests of the SDL3 frontend's loop with no SDL (docs/research/
# phase-9.md, D18, D19, D24, D25): the rewind buffer, the picture tables,
# and the loop on the real core. The hash comparisons with gb-romtest are
# ROM tests (tests/roms/frontend.cmake).
foreach(test rewind picture loop)
  gb_add_test(test_frontend_${test} test_${test}.c)
  target_link_libraries(test_frontend_${test} PRIVATE gb_frontend_loop)
  set_tests_properties(test_frontend_${test} PROPERTIES
    LABELS "phase9;frontend")
endforeach()

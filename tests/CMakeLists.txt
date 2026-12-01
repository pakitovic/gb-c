# Minimal in-house harness: no external dependencies.
add_library(gbt STATIC harness/gbt.c)
target_include_directories(gbt PUBLIC harness)
target_link_libraries(gbt PUBLIC gb_compile_options)

# gb_add_test(<name> <source>...): one executable per test file, run by CTest.
function(gb_add_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE gbt gb::core)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

# --- Unit tests -----------------------------------------------------------
gb_add_test(test_empty unit/test_empty.c)

if(GB_C_STANDARD STREQUAL "17")
  set(gb_expected_stdc_version 201710L)
else()
  set(gb_expected_stdc_version 201112L)
endif()
gb_add_test(test_build_mode unit/test_build_mode.c)
target_compile_definitions(test_build_mode PRIVATE
  GB_EXPECTED_STDC_VERSION=${gb_expected_stdc_version})

# --- Harness self-tests ---------------------------------------------------
# A harness that cannot fail proves nothing: this test contains a false check
# and must make the process exit non-zero.
gb_add_test(selftest_failing_check selftest/failing_check.c)
set_tests_properties(selftest_failing_check PROPERTIES WILL_FAIL TRUE)

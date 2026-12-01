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

# Byte-order canary: only when the build states which byte order it expects
# (CI does). Proves the tests really run on the intended machine, e.g. that
# the s390x job executes big-endian code under QEMU.
if(GB_EXPECTED_BYTE_ORDER)
  if(GB_EXPECTED_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    set(gb_expect_big_endian 1)
  elseif(GB_EXPECTED_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    set(gb_expect_big_endian 0)
  else()
    message(FATAL_ERROR "GB_EXPECTED_BYTE_ORDER must be BIG_ENDIAN or "
                        "LITTLE_ENDIAN, got '${GB_EXPECTED_BYTE_ORDER}'")
  endif()
  gb_add_test(test_byte_order unit/test_byte_order.c)
  target_compile_definitions(test_byte_order PRIVATE
    GB_EXPECT_BIG_ENDIAN=${gb_expect_big_endian})
endif()

# --- Harness self-tests ---------------------------------------------------
# A harness that cannot fail proves nothing: this test contains a false check
# and must make the process exit non-zero.
gb_add_test(selftest_failing_check selftest/failing_check.c)
set_tests_properties(selftest_failing_check PROPERTIES WILL_FAIL TRUE)

# Sanitizer canaries: when a sanitizer is enabled, prove it is really active
# by triggering exactly the bug class it must catch and matching its report.
if("undefined" IN_LIST GB_SANITIZE)
  gb_add_test(selftest_ubsan_canary selftest/ubsan_canary.c)
  set_tests_properties(selftest_ubsan_canary PROPERTIES
    PASS_REGULAR_EXPRESSION "runtime error")
endif()
if("address" IN_LIST GB_SANITIZE)
  gb_add_test(selftest_asan_canary selftest/asan_canary.c)
  set_tests_properties(selftest_asan_canary PROPERTIES
    PASS_REGULAR_EXPRESSION "AddressSanitizer")
endif()

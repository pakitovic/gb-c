# SingleStepTests SM83 runner (docs/research/phase-1.md, D6).
#
# The runner is built in phase 1 so that phase 2 starts with its measuring
# stick ready. Until the CPU exists it is linked with an empty CPU and every
# downloaded case must fail; phase 2 links src/core/cpu.c instead and drops
# --expect-fail.

# Which CPU the runner measures, and what it must report.
set(gb_sst_cpu_source "${CMAKE_CURRENT_SOURCE_DIR}/empty_cpu.c")
set(gb_sst_expect --expect-fail)

# Parser, case model and fake machine, shared by every runner build.
add_library(sst STATIC sst.c sst_json.c)
target_include_directories(sst PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/src/core")
target_link_libraries(sst PUBLIC gb_compile_options)
if(MSVC)
  # fopen() and friends are standard C; MSVC's C4996 would reject them.
  target_compile_definitions(sst PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

# gb_sst_runner(<name> <cpu source>): the runner linked with one CPU. The
# CPU and the fake machine meet at link time (src/core/cpu.h).
function(gb_sst_runner name cpu_source)
  add_executable(${name} sst_main.c "${cpu_source}")
  target_link_libraries(${name} PRIVATE sst)
endfunction()

gb_sst_runner(sst_runner "${gb_sst_cpu_source}")
gb_sst_runner(sst_runner_nop nop_cpu.c)

# --- Runner self-tests (phase 1 gate) -----------------------------------------

gb_add_test(test_sst_json test_sst_json.c)
target_link_libraries(test_sst_json PRIVATE sst)

set(gb_synthetic "${CMAKE_CURRENT_SOURCE_DIR}/synthetic")

# A CPU whose state and bus activity match: every case passes.
add_test(NAME sst_synthetic_pass
  COMMAND sst_runner_nop "${gb_synthetic}/pass.json")

# Each case differs from a passing one in exactly one register, flag, RAM
# byte or M-cycle: every case must fail, so every comparison is wired.
add_test(NAME sst_synthetic_fail
  COMMAND sst_runner_nop --expect-fail --reports 100
          "${gb_synthetic}/fail.json")

# --expect-fail must itself fail when a case passes, or the phase 1 tests
# below could never turn red.
add_test(NAME sst_synthetic_expect_fail_rejects_a_pass
  COMMAND sst_runner_nop --expect-fail "${gb_synthetic}/pass.json")
set_tests_properties(sst_synthetic_expect_fail_rejects_a_pass PROPERTIES
  PASS_REGULAR_EXPRESSION "expected every case to fail")

# The empty CPU fails even the cases the NOP double passes.
add_test(NAME sst_empty_cpu_fails_synthetic
  COMMAND sst_runner --expect-fail "${gb_synthetic}/pass.json")

set_tests_properties(
  test_sst_json
  sst_synthetic_pass
  sst_synthetic_fail
  sst_synthetic_expect_fail_rejects_a_pass
  sst_empty_cpu_fails_synthetic
  PROPERTIES LABELS "phase1;sst")

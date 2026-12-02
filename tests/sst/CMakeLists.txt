# SingleStepTests SM83 runner (docs/research/phase-1.md, D6).
#
# The runner is built in phase 1 so that phase 2 starts with its measuring
# stick ready. Until the CPU exists it is linked with an empty CPU and every
# downloaded case must fail; phase 2 links src/core/cpu.c instead and drops
# --expect-fail.

include(GbFetch)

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

add_test(NAME gb_fetch_verifies_sha256
  COMMAND "${CMAKE_COMMAND}"
          "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
          "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_fetch_test"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_fetch.cmake")

set_tests_properties(
  test_sst_json
  sst_synthetic_pass
  sst_synthetic_fail
  sst_synthetic_expect_fail_rejects_a_pass
  sst_empty_cpu_fails_synthetic
  gb_fetch_verifies_sha256
  PROPERTIES LABELS "phase1;sst")

# --- Downloaded cases: one test per opcode file -------------------------------

option(GB_DOWNLOAD_ASSETS
  "Download test assets (SingleStepTests...) at configure time" ON)

if(DEFINED ENV{GB_ASSET_CACHE_DIR})
  file(TO_CMAKE_PATH "$ENV{GB_ASSET_CACHE_DIR}" gb_default_asset_dir)
else()
  set(gb_default_asset_dir "${PROJECT_BINARY_DIR}/assets")
endif()
set(GB_ASSET_CACHE_DIR "${gb_default_asset_dir}" CACHE PATH
  "Where downloaded test assets are kept; share it between build trees")

include("${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake")

set(gb_sst_dir "${GB_ASSET_CACHE_DIR}/sst-sm83-${GB_SST_COMMIT}")
file(MAKE_DIRECTORY "${gb_sst_dir}")

set(gb_sst_reachable ${GB_DOWNLOAD_ASSETS})
set(gb_sst_missing 0)
list(LENGTH GB_SST_FILES gb_sst_len)
math(EXPR gb_sst_last "${gb_sst_len} - 1")
foreach(i RANGE 0 ${gb_sst_last} 2)
  math(EXPR j "${i} + 1")
  list(GET GB_SST_FILES ${i} file)
  list(GET GB_SST_FILES ${j} sha256)
  set(dest "${gb_sst_dir}/${file}")

  if(gb_sst_reachable OR EXISTS "${dest}")
    string(REPLACE " " "%20" url_file "${file}")
    gb_fetch("${GB_SST_URL}/${url_file}" "${dest}" "${sha256}" result)
    if(result STREQUAL "BAD_HASH")
      message(FATAL_ERROR
        "SingleStepTests ${file} does not match its pinned SHA-256 "
        "(tests/sst/sources.cmake): refusing to use it.")
    elseif(result STREQUAL "UNREACHABLE")
      # One failure is enough: do not wait for 500 timeouts offline.
      set(gb_sst_reachable OFF)
    endif()
  endif()
  if(NOT EXISTS "${dest}")
    math(EXPR gb_sst_missing "${gb_sst_missing} + 1")
  endif()

  # "cb 4f.json" -> sst-cb-4f
  string(REGEX REPLACE "\\.json$" "" opcode "${file}")
  string(REPLACE " " "-" opcode "${opcode}")
  add_test(NAME sst-${opcode}
    COMMAND sst_runner ${gb_sst_expect} --reports 1 "${dest}")
  set_tests_properties(sst-${opcode} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "phase2;sst")
endforeach()

# The NOP test double must pass every real NOP case: proof on upstream
# data, not only on hand-written cases, that the runner loads and compares
# exactly what the files describe.
add_test(NAME sst_nop_double_passes_real_nop
  COMMAND sst_runner_nop "${gb_sst_dir}/00.json")
set_tests_properties(sst_nop_double_passes_real_nop PROPERTIES
  SKIP_RETURN_CODE 77
  LABELS "phase1;sst")

if(gb_sst_missing GREATER 0)
  message(WARNING
    "${gb_sst_missing} SingleStepTests files are missing from "
    "${gb_sst_dir}; their tests will report skipped.")
endif()

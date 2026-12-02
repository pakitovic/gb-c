# SingleStepTests SM83 runner (docs/research/phase-1.md, D6).
#
# The runner is built in phase 1 so that phase 2 starts with its measuring
# stick ready. Phase 2 implements the CPU one instruction family at a time
# (docs/research/phase-2.md, D10): the opcode files of families not yet
# implemented are listed as pending below, and each change that implements
# a family removes its block from the list.

include(GbFetch)

# Which CPU the runner measures: the real one.
set(gb_sst_cpu_source "${PROJECT_SOURCE_DIR}/src/core/cpu.c")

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
gb_sst_runner(sst_runner_empty empty_cpu.c)

# --- Runner self-tests (phase 1 gate) -----------------------------------------

gb_add_test(test_sst_json test_sst_json.c)
target_link_libraries(test_sst_json PRIVATE sst)

# The fake machine's side of the CPU contract (docs/research/phase-2.md,
# D3, D4, D8). Linked with the empty CPU: sst_run_case() needs a
# gb_cpu_run(), and the test only looks at what the machine loads.
gb_add_test(test_sst_machine test_sst_machine.c empty_cpu.c)
target_link_libraries(test_sst_machine PRIVATE sst)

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

# Each exception masks only its own field: with both applied, cases
# that differ only in those fields pass, and every other difference, and an
# "ei" difference with IME clear, still fails.
set(gb_sst_all_exceptions --except ei-with-ime-set --except cycles)
add_test(NAME sst_synthetic_exceptions_mask
  COMMAND sst_runner_nop ${gb_sst_all_exceptions}
          "${gb_synthetic}/except_pass.json")
add_test(NAME sst_synthetic_exceptions_keep_the_rest
  COMMAND sst_runner_nop --expect-fail --reports 100 ${gb_sst_all_exceptions}
          "${gb_synthetic}/except_fail.json")

# --max-cases stops after N cases: here the first two of fail.json.
add_test(NAME sst_synthetic_max_cases
  COMMAND sst_runner_nop --expect-fail --max-cases 2 "${gb_synthetic}/fail.json")
set_tests_properties(sst_synthetic_max_cases PROPERTIES
  PASS_REGULAR_EXPRESSION ": 0/2 cases passed")

# The empty CPU fails even the cases the NOP double passes.
add_test(NAME sst_empty_cpu_fails_synthetic
  COMMAND sst_runner_empty --expect-fail "${gb_synthetic}/pass.json")

add_test(NAME gb_fetch_verifies_sha256
  COMMAND "${CMAKE_COMMAND}"
          "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
          "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_fetch_test"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_fetch.cmake")

set_tests_properties(test_sst_machine PROPERTIES LABELS "phase2;sst")

set_tests_properties(
  test_sst_json
  sst_synthetic_pass
  sst_synthetic_fail
  sst_synthetic_expect_fail_rejects_a_pass
  sst_synthetic_exceptions_mask
  sst_synthetic_exceptions_keep_the_rest
  sst_synthetic_max_cases
  sst_empty_cpu_fails_synthetic
  gb_fetch_verifies_sha256
  PROPERTIES LABELS "phase1;sst")

# --- Downloaded cases: one test per opcode file -------------------------------

# Cases run per opcode file, 0 for all 1,000. The presets that run
# sanitizers under QEMU lower it: there each case costs about 1 ms, and every
# opcode's code is still exercised with fewer cases. The same jobs run all
# cases in their presets without sanitizers.
set(GB_SST_MAX_CASES 0 CACHE STRING
  "SingleStepTests cases run per opcode file (0: all)")
set(gb_sst_limit "")
if(GB_SST_MAX_CASES GREATER 0)
  set(gb_sst_limit --max-cases ${GB_SST_MAX_CASES})
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake")

set(gb_sst_dir "${GB_ASSET_CACHE_DIR}/sst-sm83-${GB_SST_COMMIT}")
file(MAKE_DIRECTORY "${gb_sst_dir}")

# Documented exceptions: the closed list of fields SingleStepTests records
# as Ares models them, without support from GBCTR, Pan Docs or SameBoy
# (docs/research/phase-1.md, D6). Everything else in those files is still
# compared. Phase 2 settles each one against those sources and with ROM
# tests in phase 3; nothing is added here without an entry in D6.
#
#   fb (EI)    Ares sets "ei" even when IME is already 1; SameBoy sets
#              ime_toggle only when IME is clear. Unobservable with IME set.
#   76 (HALT)  Ares loops on idle() while halted and the generator cut the
#              loop after two: 3 M-cycles whatever IME and IF hold. SameBoy
#              reads [PC] without time on entry; Pan Docs has the HALT bug.
#
# 10 (STOP) is not run at all. Ares reads no operand (1 byte, 3 M-cycles),
# while Pan Docs and SameBoy give 2 bytes when no interrupt is pending; with
# its PC and M-cycles excluded nothing of STOP would be left to check, and
# an empty CPU would pass all 1,000 cases. The file is still downloaded and
# verified. STOP is tested against Pan Docs and SameBoy instead.
set(gb_sst_except_fb ei-with-ime-set)
set(gb_sst_except_76 cycles)
set(gb_sst_not_run "10.json")

# Held-out (docs/research/phase-2.md, D9): DAA, ADD SP,e and LD HL,SP+e are
# implemented from GBCTR and Pan Docs alone and their cases are not looked
# at until phase 2 closes. They still count for the gate; the label only
# marks them (ctest -L held-out), as the discipline in AGENTS.md asks.
set(gb_sst_held_out "27.json" "e8.json" "f8.json")

# Pending families (docs/research/phase-2.md, D10): opcode files whose
# instructions are not implemented yet. Their tests pass only while at least
# one case still fails (WILL_FAIL), so a family that starts passing by
# accident is noticed, and removing a block turns its tests red until the
# family is implemented. The list is empty when phase 2 closes. Blocks
# follow the order of the phase 2 changes.
set(gb_sst_pending_ops
  # 16-bit loads and the stack: LD rr,nn, LD (nn),SP, LD SP,HL, POP, PUSH.
  01 11 21 31 08 f9 c1 d1 e1 f1 c5 d5 e5 f5
  # 8-bit ALU: ALU A,r and ALU A,n, INC r, DEC r, rotates on A, DAA, CPL,
  # SCF, CCF.
  80 81 82 83 84 85 86 87 88 89 8a 8b 8c 8d 8e 8f
  90 91 92 93 94 95 96 97 98 99 9a 9b 9c 9d 9e 9f
  a0 a1 a2 a3 a4 a5 a6 a7 a8 a9 aa ab ac ad ae af
  b0 b1 b2 b3 b4 b5 b6 b7 b8 b9 ba bb bc bd be bf
  c6 ce d6 de e6 ee f6 fe
  04 0c 14 1c 24 2c 34 3c 05 0d 15 1d 25 2d 35 3d
  07 0f 17 1f 27 2f 37 3f
  # 16-bit ALU: INC rr, DEC rr, ADD HL,rr, ADD SP,e, LD HL,SP+e.
  03 13 23 33 0b 1b 2b 3b 09 19 29 39 e8 f8
  # Jumps, calls and returns: JP, JR, CALL, RET, RETI, RST.
  c3 c2 ca d2 da e9 18 20 28 30 38 cd c4 cc d4 dc
  c9 c0 c8 d0 d8 d9 c7 cf d7 df e7 ef f7 ff
  # CPU control: DI, EI, HALT.
  f3 fb 76)
# The CB-prefixed instructions: all 256.
set(gb_sst_pending_cb ON)

set(gb_sst_pending "")
foreach(op IN LISTS gb_sst_pending_ops)
  list(APPEND gb_sst_pending "${op}.json")
endforeach()
if(gb_sst_pending_cb)
  foreach(n RANGE 0 255)
    math(EXPR op "${n}" OUTPUT_FORMAT HEXADECIMAL)
    string(REGEX REPLACE "^0x" "" op "${op}")
    string(LENGTH "${op}" len)
    if(len EQUAL 1)
      set(op "0${op}")
    endif()
    list(APPEND gb_sst_pending "cb ${op}.json")
  endforeach()
endif()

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

  if(file IN_LIST gb_sst_not_run)
    continue()
  endif()

  # "cb 4f.json" -> sst-cb-4f
  string(REGEX REPLACE "\\.json$" "" opcode "${file}")
  string(REPLACE " " "-" opcode "${opcode}")
  set(except_args "")
  string(REPLACE "-" "_" key "${opcode}")
  # A pending file runs without its exceptions: they mask fields of a
  # finished instruction, and with them HALT's file would already pass
  # with an opcode that only fetches.
  if(NOT file IN_LIST gb_sst_pending)
    foreach(name IN LISTS gb_sst_except_${key})
      list(APPEND except_args --except ${name})
    endforeach()
  endif()
  add_test(NAME sst-${opcode}
    COMMAND sst_runner --reports 1 ${gb_sst_limit}
            ${except_args} "${dest}")
  set(labels "phase2;sst")
  if(file IN_LIST gb_sst_held_out)
    list(APPEND labels held-out)
  endif()
  set(will_fail FALSE)
  if(file IN_LIST gb_sst_pending)
    set(will_fail TRUE)
    list(APPEND labels pending)
  endif()
  set_tests_properties(sst-${opcode} PROPERTIES
    SKIP_RETURN_CODE 77
    WILL_FAIL ${will_fail}
    LABELS "${labels}")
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

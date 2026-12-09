# Runs one ROM through gb-romtest --hashes and through the SDL3 frontend's
# headless mode, and fails unless both print the same frames and audio
# digests (cmake/GbHeadlessTest.cmake; docs/research/phase-9.md, D20).
#
#   cmake -DROMTEST=<gb-romtest> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DRUN_ARGS=<args, | for ;>
#         -DHEADLESS_ARGS=<the headless mode's own args, | for ;>
#         -P compare_hashes.cmake
#
# A missing ROM or boot ROM prints "skipped: " (the test's
# SKIP_REGULAR_EXPRESSION) and stops.

foreach(var ROMTEST HEADLESS)
  if(NOT ${var})
    message(FATAL_ERROR "compare_hashes.cmake: ${var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" emulator "${EMULATOR}")
string(REPLACE "|" ";" run_args "${RUN_ARGS}")
string(REPLACE "|" ";" headless_args "${HEADLESS_ARGS}")

# The two digest lines of a run's output.
function(_hashes out program_name output)
  string(REGEX MATCH "frames-sha256: [0-9a-f]+ \\([0-9]+ frames\\)"
         frames "${output}")
  string(REGEX MATCH "audio-sha256: [0-9a-f]+ \\([0-9]+ changes\\)"
         audio "${output}")
  if(NOT frames OR NOT audio)
    message(FATAL_ERROR "${program_name} printed no hashes:\n${output}")
  endif()
  set(${out} "${frames}\n${audio}" PARENT_SCOPE)
endfunction()

# gb-romtest's verdict is not read: --stop frame makes it run the whole
# budget, as the headless mode does, and the ROM's own test judges it.
execute_process(
  COMMAND ${emulator} "${ROMTEST}" ${run_args}
          --detector mooneye-registers --stop frame --hashes
  OUTPUT_VARIABLE romtest_output ERROR_VARIABLE romtest_error)
if(romtest_output MATCHES "skipped: ")
  message("${romtest_output}")
  return()
endif()
_hashes(romtest gb-romtest "${romtest_output}${romtest_error}")

execute_process(
  COMMAND ${emulator} "${HEADLESS}" ${run_args} ${headless_args}
  OUTPUT_VARIABLE headless_output ERROR_VARIABLE headless_error
  RESULT_VARIABLE headless_status)
if(NOT headless_status EQUAL 0)
  message(FATAL_ERROR "gb-headless exited with ${headless_status}:\n"
                      "${headless_output}${headless_error}")
endif()
_hashes(headless gb-headless "${headless_output}")

message("gb-romtest:\n${romtest}\ngb-headless:\n${headless_output}")
if(NOT romtest STREQUAL headless)
  message(FATAL_ERROR "the headless mode's hashes differ from gb-romtest's")
endif()

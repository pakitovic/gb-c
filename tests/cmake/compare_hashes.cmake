# Runs one ROM through gb-romtest --hashes and twice through the SDL3
# frontend's headless mode, straight and rewound, and fails unless all
# three print the same frames and audio digests
# (cmake/GbHeadlessTest.cmake; docs/research/phase-9.md, D8, D20).
#
#   cmake -DROMTEST=<gb-romtest> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DRUN_ARGS=<args, | for ;>
#         -DREWIND_ARGS=<the headless mode's rewind args, | for ;>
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
string(REPLACE "|" ";" rewind_args "${REWIND_ARGS}")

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

# A headless run's digests; label names it in the log.
function(_headless out label)
  execute_process(
    COMMAND ${emulator} "${HEADLESS}" ${run_args} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error
    RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "gb-headless (${label}) exited with ${status}:\n"
                        "${output}${error}")
  endif()
  message("gb-headless, ${label}:\n${output}")
  _hashes(hashes "gb-headless (${label})" "${output}")
  set(${out} "${hashes}" PARENT_SCOPE)
endfunction()

message("gb-romtest:\n${romtest}")
_headless(straight straight)
_headless(rewound rewound ${rewind_args})
if(NOT romtest STREQUAL straight)
  message(FATAL_ERROR "the headless mode's hashes differ from gb-romtest's "
                      "(gate, first criterion)")
endif()
if(NOT romtest STREQUAL rewound)
  message(FATAL_ERROR "the rewound run's hashes differ from gb-romtest's "
                      "(gate, second criterion)")
endif()

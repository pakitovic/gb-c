# Runs one ROM through gb-romtest uncut and cut by save states, or through
# the SDL3 frontend's headless mode across two processes, and fails unless
# the runs print the same frames and audio digests (cmake/GbStateTest.cmake;
# docs/research/phase-11.md, D22).
#
#   cmake -DEMULATOR=<cross emulator, | for ;> -DRUN_ARGS=<args, | for ;>
#         -DROMTEST=<gb-romtest> -DSTATE_EVERY=<n> [-DSTATE_SHA256=<hex>]
#      or -DHEADLESS=<gb-headless> -DHEADLESS_AT=<frame> -DSTATE_FILE=<path>
#         -P compare_state.cmake
#
# With STATE_SHA256, the uncut run's state where it ends must have that
# SHA-256 (gb-romtest --state-sha256): the same bytes on every CI target
# (docs/research/phase-11.md, M3).
#
# A missing ROM or boot ROM prints "skipped: " (the test's
# SKIP_REGULAR_EXPRESSION) and stops.

if(NOT ROMTEST AND NOT HEADLESS)
  message(FATAL_ERROR "compare_state.cmake: set ROMTEST or HEADLESS")
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")
string(REPLACE "|" ";" run_args "${RUN_ARGS}")

# The two digest lines of a run's output, those after prefix.
function(_hashes out program_name prefix output)
  string(REGEX MATCH "${prefix}frames-sha256: [0-9a-f]+ \\([0-9]+ frames\\)"
         frames "${output}")
  string(REGEX MATCH "${prefix}audio-sha256: [0-9a-f]+ \\([0-9]+ changes\\)"
         audio "${output}")
  if(NOT frames OR NOT audio)
    message(FATAL_ERROR "${program_name} printed no ${prefix}hashes:\n"
                        "${output}")
  endif()
  if(NOT prefix STREQUAL "")
    string(REGEX REPLACE "^${prefix}" "" frames "${frames}")
    string(REGEX REPLACE "^${prefix}" "" audio "${audio}")
  endif()
  set(${out} "${frames}\n${audio}" PARENT_SCOPE)
endfunction()

# A gb-romtest run's digests; label names it in the log. Its verdict is
# not read: --stop frame makes it run the whole budget.
function(_romtest out label)
  execute_process(
    COMMAND ${emulator} "${ROMTEST}" ${run_args}
            --detector mooneye-registers --stop frame --hashes ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error)
  if(output MATCHES "skipped: ")
    message("${output}")
    set(${out} "skipped" PARENT_SCOPE)
    return()
  endif()
  message("gb-romtest, ${label}:\n${output}${error}")
  _hashes(hashes "gb-romtest (${label})" "" "${output}${error}")
  set(${out} "${hashes}" PARENT_SCOPE)
  set(last_output "${output}" PARENT_SCOPE)
endfunction()

if(ROMTEST)
  _romtest(uncut uncut --state-sha256)
  if(uncut STREQUAL "skipped")
    return()
  endif()
  string(REGEX MATCH "state-sha256: ([0-9a-f]+)" state "${last_output}")
  if(NOT state)
    message(FATAL_ERROR "gb-romtest printed no state-sha256")
  endif()
  if(STATE_SHA256 AND NOT CMAKE_MATCH_1 STREQUAL STATE_SHA256)
    message(FATAL_ERROR "the state where the run ends has SHA-256 "
                        "${CMAKE_MATCH_1}, not ${STATE_SHA256}")
  endif()
  # One cut run, the four patterns in turn (D22, amended): $A5 and $5A
  # flip every bit both ways, $00 and $FF catch a forgotten flag read as
  # zero or not zero, which neither of the first two does.
  _romtest(cut "cut every ${STATE_EVERY} instructions"
           --state-every ${STATE_EVERY} --scramble 0xA5,0x00,0x5A,0xFF)
  if(NOT cut STREQUAL uncut)
    message(FATAL_ERROR "the run cut by save states into a scrambled core "
                        "differs from the uncut run")
  endif()
  return()
endif()

# A headless run; label names it in the log.
function(_headless out_var label)
  execute_process(
    COMMAND ${emulator} "${HEADLESS}" ${run_args} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error
    RESULT_VARIABLE status)
  if(output MATCHES "skipped: ")
    message("${output}")
    set(${out_var} "skipped" PARENT_SCOPE)
    return()
  endif()
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "gb-headless (${label}) exited with ${status}:\n"
                        "${output}${error}")
  endif()
  message("gb-headless, ${label}:\n${output}")
  set(${out_var} "${output}" PARENT_SCOPE)
endfunction()

get_filename_component(state_dir "${STATE_FILE}" DIRECTORY)
file(MAKE_DIRECTORY "${state_dir}")
file(REMOVE "${STATE_FILE}")
_headless(saving "saving a state at frame ${HEADLESS_AT}"
          --save-state-at ${HEADLESS_AT} "${STATE_FILE}")
if(saving STREQUAL "skipped")
  return()
endif()
_hashes(after_save "gb-headless (saving)" "state-" "${saving}")
_headless(loading "starting from the state" --state "${STATE_FILE}")
_hashes(from_state "gb-headless (loading)" "" "${loading}")
if(NOT from_state STREQUAL after_save)
  message(FATAL_ERROR "the run started from the state file differs from "
                      "the frames that followed the save")
endif()

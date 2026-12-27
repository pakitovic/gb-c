# The state of a session on a Four Player Adapter and the headless mode
# with one (docs/research/phase-17.md, D8, "Step 4 as built"), on the
# synthetic ROM. Four runs:
#
#   dmg07-session (tests/dmg07/session.c): writes the ROMs, runs the
#     session whole and cut by states, which must end in one state, with
#     cuts in every phase and with a byte in flight;
#   gb-headless --adapter: the same clocks and the same state;
#   gb-headless saving the session's file once the first console has run
#     AT frames, with a byte in flight, and printing each console's
#     digests of what follows;
#   gb-headless, a new process, started from the file: its digests are
#     those, and it ends in the same state.
#
# INPUTS, for the headless mode alone, needs HOST. At the end, a boot ROM
# of HALTs for the last console must change a short session: the option
# reaches that console.
#
# The state must have the SHA-256 committed, STATE_SHA256. With HOST, for
# a session with an SGB2, dmg07-session only writes the ROMs, since it
# has no host for it, and the states are compared without the host's block
# (tests/cmake/linked_session.cmake says why).
#
#   cmake -DSESSION=<dmg07-session> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -DMODELS=<a model or - for each port, | for ;> [-DHOST=1]
#         [-DINPUTS=<port>/<WHEN:BUTTON:ACTION>, | for ;>]
#         -DFRAMES=<n> -DEVERY=<n> -DAT=<frame> -DSTATE_SHA256=<hex>
#         -P adapter_session.cmake

foreach(var SESSION HEADLESS DIR MODELS FRAMES EVERY AT STATE_SHA256)
  if(NOT DEFINED ${var} OR "${${var}}" STREQUAL "")
    message(FATAL_ERROR "adapter_session.cmake: ${var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" emulator "${EMULATOR}")
string(REPLACE "|" ";" models "${MODELS}")
string(REPLACE "|" ";" inputs "${INPUTS}")
if(inputs AND NOT HOST)
  message(FATAL_ERROR "adapter_session.cmake: INPUTS needs HOST")
endif()
file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")

function(_run out label)
  execute_process(COMMAND ${emulator} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
  message("${label}:\n${output}${error}")
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "${label} exited with ${status}")
  endif()
  set(${out} "${output}" PARENT_SCOPE)
endfunction()

# The lines of output that match pattern, count of them, sorted: the two
# programs print the consoles in another order.
function(_lines out label pattern count output)
  string(REGEX REPLACE "rom: [^\n]*\n" "" output "${output}")
  string(REGEX MATCHALL "${pattern}" lines "${output}")
  list(SORT lines)
  list(LENGTH lines found)
  if(NOT found EQUAL count)
    message(FATAL_ERROR "${label} printed ${found} lines of ${pattern}, not "
                        "${count}")
  endif()
  set(${out} "${lines}" PARENT_SCOPE)
endfunction()

function(_same what a b)
  if(NOT a STREQUAL b)
    message(FATAL_ERROR "${what}:\n${a}\n${b}")
  endif()
endfunction()

# The headless mode's options for the consoles.
set(consoles)
set(count 0)
set(port 0)
foreach(model IN LISTS models)
  math(EXPR port "${port} + 1")
  if(NOT model STREQUAL "-")
    math(EXPR count "${count} + 1")
    if(port EQUAL 1)
      list(APPEND consoles --rom)
    else()
      list(APPEND consoles --rom${port})
    endif()
    list(APPEND consoles "${DIR}/console-${port}.gb" --model ${model})
    foreach(input IN LISTS inputs)
      if(input MATCHES "^${port}/(.*)$")
        list(APPEND consoles --input ${CMAKE_MATCH_1})
      endif()
    endforeach()
  endif()
endforeach()
set(headless "${HEADLESS}" --adapter --budget-frames ${FRAMES} ${consoles})
set(clocks "console [1-4]\nran [0-9]+ clocks")
set(digest "[0-9a-f]+ \\([0-9]+ [a-z]+\\)")
set(state "state-sha256: ${digest}")

if(HOST)
  # No SGB2 without its host: the ROMs do not depend on the model.
  string(REPLACE "sgb2" "mgb" written "${models}")
  _run(whole "dmg07-session, for its ROMs" "${SESSION}" "${DIR}" 90 9973
       ${written})
  set(state "cores-sha256: ${digest}")
else()
  _run(whole "dmg07-session" "${SESSION}" "${DIR}" ${FRAMES} ${EVERY} ${models})
  _lines(whole_clocks "dmg07-session" "${clocks}" ${count} "${whole}")
  _lines(whole_state "dmg07-session" "${state}" 1 "${whole}")
endif()

_run(straight "gb-headless" ${headless})
_lines(straight_clocks "gb-headless" "${clocks}" ${count} "${straight}")
_lines(straight_state "gb-headless" "${state}" 1 "${straight}")
if(NOT HOST)
  _same("gb-headless ran other clocks" "${whole_clocks}" "${straight_clocks}")
  _same("gb-headless ended in another state" "${whole_state}"
        "${straight_state}")
endif()
if(NOT straight_state MATCHES "sha256: ${STATE_SHA256} ")
  message(FATAL_ERROR "the session's state where the run ends is not the "
                      "committed one, ${STATE_SHA256}:\n${straight_state}")
endif()

set(file "${DIR}/session.state")
_run(saving "gb-headless, saving at frame ${AT}" ${headless}
     --save-state-at ${AT} "${file}")
# The adapter's block follows the session's 28 bytes; its fifth byte is
# the bit in progress (src/dmg07/state.c).
file(READ "${file}" bit OFFSET 32 LIMIT 1 HEX)
if(bit STREQUAL "00")
  message(FATAL_ERROR "the session was not saved with a byte in flight")
endif()
_run(loading "gb-headless, from the file" ${headless} --state "${file}")
_lines(loading_state "gb-headless (loading)" "${state}" 1 "${loading}")
_same("the session started from the file ends in another state"
      "${straight_state}" "${loading_state}")
math(EXPR lines "2 * ${count}")
_lines(after_save "gb-headless (saving)"
       "console-[1-4]-state-(frames|audio)-sha256: ${digest}" ${lines}
       "${saving}")
string(REPLACE "-state-" "-" after_save "${after_save}")
_lines(from_file "gb-headless (loading)"
       "console-[1-4]-(frames|audio)-sha256: ${digest}" ${lines} "${loading}")
_same("the session started from the file differs from what followed the save"
      "${after_save}" "${from_file}")

# A boot ROM of HALTs, and what it must change: ten frames.
set(size 256)
if(models MATCHES "[ac]gb[^;]*$")
  set(size 2304)
endif()
string(REPEAT "v" ${size} halts) # HALT is $76
file(WRITE "${DIR}/boot.bin" "${halts}")
set(short "${HEADLESS}" --adapter --budget-frames 10 ${consoles})
_run(plain "gb-headless, ten frames" ${short})
_run(halted "gb-headless, ten frames with a boot ROM" ${short}
     --boot-rom "${DIR}/boot.bin")
_lines(plain_state "gb-headless" "${state}" 1 "${plain}")
_lines(halted_state "gb-headless" "${state}" 1 "${halted}")
if(plain_state STREQUAL halted_state)
  message(FATAL_ERROR "the last console did not run its boot ROM")
endif()

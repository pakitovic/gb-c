# The state round trip of a linked session and the headless mode with two
# consoles (docs/research/phase-14.md, D9, "Step 4 as built";
# docs/ROADMAP.md, phase 14's gate), on one pair of ROMs. Five runs:
#
#   gb-romtest --rom2, the session that is never cut: each console's
#     frames and audio digests, and the SHA-256 of the session's state
#     where it ends, both cores' and then the cable's block, which must
#     be the committed one, so that every CI target checks the three hold
#     the same bytes;
#   gb-romtest cut after every EVERY-th instruction of the session, the
#     three saved, the two cores and the link scrambled, the three loaded
#     back: it must print the same digests and the same state, and at
#     least one cut must fall with a byte in flight;
#   gb-headless --rom2: the same digests and the same state as the first;
#   gb-headless saving the session's file once the first console has run
#     HEADLESS_AT frames, with a byte in flight if FLIGHT is set, and
#     printing each console's digests of what follows;
#   gb-headless, a new process, started from the file: its digests are
#     those, and it ends in the same state as the first run.
#
# HOST is set for a pair with an SGB2, which both programs give its host
# (docs/research/phase-14.md, "Step 4b as built"): the host's state then
# follows its core's, and it holds the phases of its start's jingle,
# which move with each sample rendered (gb_sgb_jingle()). gb-headless
# renders them and gb-romtest plays no sound, and a run started from a
# file renders them from another point of its resampler, so the three
# programs' states differ there alone. Both programs then print one more
# line, "cores-sha256: ", the digest of the two cores' states and the
# cable's block without the host's, and the two comparisons of
# gb-headless's state with gb-romtest's read that line instead (the
# review of PR #244, S1). The digests of every frame, the host's picture
# with it, and gb-romtest's own whole states are compared as for any
# pair.
#
#   cmake -DROMTEST=<gb-romtest> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -DPAIR=<pair> -DMAKE_ROM=<gbsc-make-rom>
#           | -DROM1=<file> -DROM2=<file>
#         -DFRAMES=<n> -DEVERY=<n> -DHEADLESS_AT=<frame> [-DFLIGHT=1]
#         [-DHOST=1]
#         [-DARGS1=<the first console's options, | for ;>]
#         [-DARGS2=<the second's>] -DSTATE_SHA256=<hex>
#         -P linked_session.cmake
#
# PAIR names one of sameboy-compare's synthetic pairs (tools/sameboy-
# compare/link_rom.c), written here by gbsc-make-rom as link-<pair>-1 and
# -2. A missing ROM prints "skipped: " (the test's
# SKIP_REGULAR_EXPRESSION) and stops.

foreach(var ROMTEST HEADLESS DIR FRAMES EVERY HEADLESS_AT STATE_SHA256)
  if(NOT ${var})
    message(FATAL_ERROR "linked_session.cmake: ${var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" emulator "${EMULATOR}")
string(REPLACE "|" ";" args1 "${ARGS1}")
string(REPLACE "|" ";" args2 "${ARGS2}")
file(MAKE_DIRECTORY "${DIR}")

if(PAIR)
  foreach(n 1 2)
    set(ROM${n} "${DIR}/link-${PAIR}-${n}.gb")
    execute_process(
      COMMAND ${emulator} "${MAKE_ROM}" link-${PAIR}-${n} "${ROM${n}}"
      RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
      message(FATAL_ERROR "gbsc-make-rom link-${PAIR}-${n} exited with "
                          "${status}")
    endif()
  endforeach()
endif()

# Runs a program on the pair; label names the run in the log. The verdict
# of gb-romtest is not read: --stop frame makes it run the whole budget.
function(_run out program label)
  if(program STREQUAL ROMTEST)
    set(judge --detector mooneye-registers --stop frame)
  else()
    set(judge)
  endif()
  execute_process(
    COMMAND ${emulator} "${program}" --rom "${ROM1}" ${args1} ${judge}
            --budget-frames ${FRAMES} --rom2 "${ROM2}" ${args2} ${judge}
            ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
  if(output MATCHES "skipped: ")
    message("${output}")
    set(${out} "skipped" PARENT_SCOPE)
    return()
  endif()
  message("${label}:\n${output}${error}")
  if(program STREQUAL HEADLESS AND NOT status EQUAL 0)
    message(FATAL_ERROR "gb-headless (${label}) exited with ${status}")
  endif()
  set(${out} "${output}" PARENT_SCOPE)
endfunction()

# What a run printed for both consoles after prefix-N-: four lines.
function(_digests out label prefix output)
  set(all)
  foreach(n 1 2)
    foreach(pattern "frames-sha256: [0-9a-f]+ \\([0-9]+ frames\\)"
                    "audio-sha256: [0-9a-f]+ \\([0-9]+ changes\\)")
      string(REGEX MATCH "console-${n}-${prefix}${pattern}" line "${output}")
      if(NOT line)
        message(FATAL_ERROR "${label} printed no console-${n}-${prefix} "
                            "digests")
      endif()
      string(REPLACE "console-${n}-${prefix}" "console-${n}-" line "${line}")
      string(APPEND all "${line}\n")
    endforeach()
  endforeach()
  set(${out} "${all}" PARENT_SCOPE)
endfunction()

# The line with the SHA-256 of the session's state where a run ended. The
# pattern does not match the "console-N-state-" lines, which have no
# "state-sha256".
function(_state out label output)
  string(REGEX MATCH "state-sha256: [0-9a-f]+ \\([0-9]+ bytes\\)" line
         "${output}")
  if(NOT line)
    message(FATAL_ERROR "${label} printed no state-sha256")
  endif()
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

# The same for the line with the cores' states and the cable's block
# alone, which a pair with a host prints.
function(_cores out label output)
  string(REGEX MATCH "cores-sha256: [0-9a-f]+ \\([0-9]+ bytes\\)" line
         "${output}")
  if(NOT line)
    message(FATAL_ERROR "${label} printed no cores-sha256")
  endif()
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

function(_same what a b)
  if(NOT a STREQUAL b)
    message(FATAL_ERROR "${what}:\n${a}\n${b}")
  endif()
endfunction()

_run(uncut "${ROMTEST}" "gb-romtest, uncut" --hashes --state-sha256)
if(uncut STREQUAL "skipped")
  return()
endif()
_digests(uncut_digests "gb-romtest (uncut)" "" "${uncut}")
_state(uncut_state "gb-romtest (uncut)" "${uncut}")
if(NOT uncut_state MATCHES "state-sha256: ${STATE_SHA256} ")
  message(FATAL_ERROR "the session's state where the run ends is not the "
                      "committed one, ${STATE_SHA256}:\n${uncut_state}")
endif()

_run(cut "${ROMTEST}" "gb-romtest, cut every ${EVERY} turns"
     --hashes --state-sha256 --state-every ${EVERY}
     --scramble 0xA5,0x00,0x5A,0xFF)
_digests(cut_digests "gb-romtest (cut)" "" "${cut}")
_state(cut_state "gb-romtest (cut)" "${cut}")
_same("the session cut by save states differs from the uncut one"
      "${uncut_digests}" "${cut_digests}")
_same("the session cut by save states ends in another state"
      "${uncut_state}" "${cut_state}")
if(NOT cut MATCHES ", ([0-9]+) with a byte in flight" OR CMAKE_MATCH_1 EQUAL 0)
  message(FATAL_ERROR "no cut fell with a byte in flight")
endif()

_run(straight "${HEADLESS}" "gb-headless")
_digests(straight_digests "gb-headless" "" "${straight}")
_state(straight_state "gb-headless" "${straight}")
_same("gb-headless and gb-romtest differ" "${uncut_digests}"
      "${straight_digests}")
if(HOST)
  _cores(uncut_state "gb-romtest (uncut)" "${uncut}")
  _cores(straight_state "gb-headless" "${straight}")
endif()
_same("gb-headless and gb-romtest end in different states" "${uncut_state}"
      "${straight_state}")

set(file "${DIR}/session.state")
file(REMOVE "${file}")
_run(saving "${HEADLESS}" "gb-headless, saving at frame ${HEADLESS_AT}"
     --save-state-at ${HEADLESS_AT} "${file}")
_digests(after_save "gb-headless (saving)" "state-" "${saving}")
if(FLIGHT AND NOT saving MATCHES "saved the session[^\n]*with a byte in flight")
  message(FATAL_ERROR "the session was not saved with a byte in flight")
endif()
_run(loading "${HEADLESS}" "gb-headless, from the file" --state "${file}")
_digests(from_file "gb-headless (loading)" "" "${loading}")
_state(loading_state "gb-headless (loading)" "${loading}")
_same("the session started from the file differs from what followed the save"
      "${after_save}" "${from_file}")
if(HOST)
  _cores(loading_state "gb-headless (loading)" "${loading}")
endif()
_same("the session started from the file ends in another state"
      "${uncut_state}" "${loading_state}")

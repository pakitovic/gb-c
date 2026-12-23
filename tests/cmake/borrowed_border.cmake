# The borrowed Super Game Boy border in the headless mode
# (docs/research/phase-13.md, D25; docs/ROADMAP.md, phase 13's gate), on
# D13's border ROM, written by gbsc-make-rom, on a DMG-B and, with the CGB
# flag, on a CGB-E (docs/research/phase-15.md, the addendum of D16, P5):
#
#   MODEL with --border prints the border the player would borrow,
#   whose digest is the committed one: the border SameBoy borrows for the
#   ROM, which sameboy_border_<ROM> compares pixel by pixel where
#   SameBoy is built (tests/sameboy-compare/sgb.cmake), held here on
#   every CI target;
#   MODEL without --border prints the same frames and audio digests
#   as with it: the running core is not touched, and the picture inside
#   the border is its own;
#   a ROM that asks for no SGB functions has none to borrow.
#
#   cmake -DMAKE_ROM=<gbsc-make-rom> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -DMODEL=<model> -DROM=<synthetic ROM> -DSHA256=<digest>
#         -P borrowed_border.cmake

foreach(var MAKE_ROM HEADLESS DIR MODEL ROM SHA256)
  if(NOT ${var})
    message(FATAL_ERROR "borrowed_border.cmake: ${var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" emulator "${EMULATOR}")
file(MAKE_DIRECTORY "${DIR}")

function(_rom name)
  execute_process(
    COMMAND ${emulator} "${MAKE_ROM}" ${name} "${DIR}/${name}.gb"
    RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "gbsc-make-rom ${name} exited with ${status}")
  endif()
endfunction()

function(_run out rom)
  execute_process(
    COMMAND ${emulator} "${HEADLESS}" --rom "${DIR}/${rom}.gb" ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "gb-headless ${ARGN} exited with ${status}:\n"
                        "${output}${error}")
  endif()
  message("gb-headless ${rom} ${ARGN}:\n${output}")
  set(${out} "${output}" PARENT_SCOPE)
endfunction()

function(_line out pattern output)
  string(REGEX MATCH "${pattern}" line "${output}")
  if(NOT line)
    message(FATAL_ERROR "no line matches ${pattern}:\n${output}")
  endif()
  set(${out} "${line}" PARENT_SCOPE)
endfunction()

_rom(${ROM})
_rom(sgb-title-zelda)

_run(plain ${ROM} --model ${MODEL} --budget-frames 300)
_run(borrowed ${ROM} --model ${MODEL} --budget-frames 300 --border)
_run(none sgb-title-zelda --model ${MODEL} --budget-frames 10 --border)

if(plain MATCHES "border-sha256|border: ")
  message(FATAL_ERROR "a run without --border printed a border")
endif()
foreach(pattern "frames-sha256: [0-9a-f]+ \\([0-9]+ frames\\)"
                "audio-sha256: [0-9a-f]+ \\([0-9]+ changes\\)")
  _line(a "${pattern}" "${plain}")
  _line(b "${pattern}" "${borrowed}")
  if(NOT a STREQUAL b)
    message(FATAL_ERROR "the run with the borrowed border differs from the "
                        "run without it:\n${a}\n${b}")
  endif()
endforeach()
_line(a "border-sha256: [0-9a-f]+" "${borrowed}")
if(NOT a STREQUAL "border-sha256: ${SHA256}")
  message(FATAL_ERROR "the border borrowed is not the committed one, "
                      "${SHA256}:\n${a}")
endif()
if(NOT none MATCHES "border: none")
  message(FATAL_ERROR "a ROM with no SGB functions lent a border")
endif()

# What gbprinter prints, through the headless mode with a printer
# (docs/research/phase-18.md, D7.4, "Step 3 as built"): the text is typed
# on the ROM's keyboard, gb-headless writes the paper to a file, and
# tests/printer/gbprinter.c compares it dot by dot.
#
#   cmake -DGBPRINTER=<gbprinter> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -DROM=<print.gb> -DMODEL=<model> -DFRAMES=<budget> -DTEXT=<text>
#         -P printed_paper.cmake

foreach(var GBPRINTER HEADLESS DIR ROM MODEL FRAMES TEXT)
  if(NOT ${var})
    message(FATAL_ERROR "printed_paper.cmake: ${var} is not set")
  endif()
endforeach()
if(NOT EXISTS "${ROM}")
  message("skipped: ROM ${ROM} is missing")
  return()
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")
file(MAKE_DIRECTORY "${DIR}")
set(paper "${DIR}/paper.pgm")
file(REMOVE "${paper}") # an earlier run's proves nothing

function(_run out)
  execute_process(COMMAND ${emulator} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "exited with ${status}:\n${output}${error}")
  endif()
  set(${out} "${output}" PARENT_SCOPE)
endfunction()

_run(keys "${GBPRINTER}" keys "${TEXT}")
string(STRIP "${keys}" keys)
string(REGEX REPLACE "\r?\n" ";" keys "${keys}")
_run(output "${HEADLESS}" --rom "${ROM}" --model ${MODEL}
  --budget-frames ${FRAMES} --printer "${paper}" ${keys})
message("${output}")
if(output MATCHES "still printing")
  message(FATAL_ERROR "the budget ended before the paper did")
endif()
_run(output "${GBPRINTER}" check "${paper}" "${ROM}" "${TEXT}")
message("${output}")

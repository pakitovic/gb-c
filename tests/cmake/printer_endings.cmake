# How a run of gb-headless --printer may end but with all its paper out
# (docs/research/phase-18.md, "Step 3 as built"), with the ROM gbprinter:
#
#   the budget ends in the job: the paper so far, and "still printing";
#   nothing is printed: "none", and no file, not even an earlier run's;
#   the file cannot be written: an error;
#   an SGB has no port: refused.
#
#   cmake -DGBPRINTER=<gbprinter> -DHEADLESS=<gb-headless>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -DROM=<print.gb> -P printer_endings.cmake

foreach(var GBPRINTER HEADLESS DIR ROM)
  if(NOT ${var})
    message(FATAL_ERROR "printer_endings.cmake: ${var} is not set")
  endif()
endforeach()
if(NOT EXISTS "${ROM}")
  message("skipped: ROM ${ROM} is missing")
  return()
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")
file(MAKE_DIRECTORY "${DIR}")
set(paper "${DIR}/paper.pgm")

# Runs the ROM and wants this exit status and this in the output.
function(_run wanted_status wanted)
  execute_process(
    COMMAND ${emulator} "${HEADLESS}" --rom "${ROM}" --printer "${paper}"
            ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE status)
  if(NOT status EQUAL wanted_status OR NOT output MATCHES "${wanted}")
    message(SEND_ERROR "exited with ${status}, not with ${wanted_status} and "
                       "\"${wanted}\":\n${output}")
  endif()
endfunction()

execute_process(COMMAND ${emulator} "${GBPRINTER}" keys PAT
  OUTPUT_VARIABLE keys RESULT_VARIABLE status)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "gbprinter keys exited with ${status}")
endif()
string(STRIP "${keys}" keys)
string(REGEX REPLACE "\r?\n" ";" keys "${keys}")

file(REMOVE "${paper}")
_run(0 "paper: [0-9]+ rows, still printing" --budget-frames 800 ${keys})
if(NOT EXISTS "${paper}")
  message(SEND_ERROR "the paper that came out was not saved")
endif()
# The first run's paper is still there.
_run(0 "paper: none\r?\n" --budget-frames 30)
if(EXISTS "${paper}")
  message(SEND_ERROR "a file of no paper was written")
endif()
_run(2 "no port for a printer" --budget-frames 30 --model sgb)
set(paper "${DIR}/no-such-folder/paper.pgm")
_run(2 "the paper was not saved" --budget-frames 800 ${keys})

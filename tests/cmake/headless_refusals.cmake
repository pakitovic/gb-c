# What gb-headless refuses in a session of several consoles and with a
# printer, from its arguments alone (docs/research/phase-17.md, "Step 4 as
# built"; docs/research/phase-18.md, "Step 3 as built"): each
# command must exit with 2 and say why. No ROM is read.
#
#   cmake -DHEADLESS=<gb-headless> -DEMULATOR=<cross emulator, | for ;>
#         -P headless_refusals.cmake

if(NOT HEADLESS)
  message(FATAL_ERROR "headless_refusals.cmake: HEADLESS is not set")
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")

function(_refused why)
  execute_process(COMMAND ${emulator} "${HEADLESS}" --budget-frames 9
                          --rom none.gb ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE status)
  if(NOT status EQUAL 2 OR NOT output MATCHES "${why}")
    message(SEND_ERROR "gb-headless ${ARGN}: exited with ${status}, not with "
                       "2 and \"${why}\":\n${output}")
  endif()
endfunction()

_refused("need --adapter" --rom3 none.gb)
_refused("need --adapter" --rom4 none.gb)
foreach(session "--adapter" "--rom2;none.gb")
  _refused("take one console" ${session} --rewind-at 5 --rewind-frames 1)
  _refused("take one console" ${session} --border)
endforeach()
# A state tells neither the opcodes a script waits for nor the clock of
# the boot ROM's handoff, on any console.
foreach(rom --rom2 --rom3 --rom4)
  _refused("clock inputs only" --adapter --state none.state ${rom} none.gb
           --input ld-b-b:a:press)
  _refused("clock inputs only" --adapter --state none.state ${rom} none.gb
           --boot-rom none.bin --input 5:a:press)
endforeach()
# The printer takes the port, and is in no snapshot and no state yet.
foreach(other "--adapter" "--rom2;none.gb" "--rewind-at;5;--rewind-frames;1"
              "--save-state-at;5;none.state" "--state;none.state")
  _refused("--printer takes one console" --printer none.pgm ${other})
endforeach()

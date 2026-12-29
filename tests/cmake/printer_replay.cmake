# What printer-replay must refuse, on one recording: its tests in
# tests/roms/printer.cmake are all of prints that are there, so none of them
# would see it stop looking (tests/printer/replay.c; docs/research/
# phase-18.md, "Step 5 as built").
#
#   cmake -DREPLAY=<printer-replay> -DEMULATOR=<cross emulator, | for ;>
#         -DDIR=<the recording links-awakening-dx> -P printer_replay.cmake

if(NOT REPLAY)
  message(FATAL_ERROR "printer_replay.cmake: REPLAY is not set")
endif()
if(NOT EXISTS "${DIR}/digital-0.bin")
  message("skipped: the recording is missing")
  return()
endif()
string(REPLACE "|" ";" emulator "${EMULATOR}")

function(_replay status why)
  execute_process(COMMAND ${emulator} "${REPLAY}" "${DIR}" 1117400 22052 476
                          edge=1 pictures=${pictures} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE got)
  if(NOT got EQUAL status OR NOT output MATCHES "${why}")
    message(SEND_ERROR "${ARGN}: exited with ${got}, not with ${status} and "
                       "\"${why}\":\n${output}")
  endif()
endfunction()

set(pictures 3)
# The first sheet of any print here is a feed: a byte $FF (paper.h).
set(digest a8100ae6aa1940d0b663bb31cd466142ebbdbd5187131b92d93818987832eb89)
_replay(0 "sheets 0 to 0 of" late=8 paper=0+1:${digest})
string(REPLACE "a8" "a9" wrong ${digest})
_replay(1 "not the paper given" late=8 paper=0+1:${wrong})
_replay(1 "not the paper given" late=8 paper=9999+1:${digest})
# The last sheet, a feed too, and one more that is not there. The replay
# also runs a copy of the printer ahead, whose sheets must not count.
_replay(0 "sheets 38 to 38 of 39:" late=8 paper=38+1:${digest})
_replay(1 "not the paper given" late=8 paper=38+2:${digest})
_replay(1 "not the counts given" late=1)
set(pictures 2)
_replay(1 "not the counts given" late=8)
set(pictures 3)
_replay(2 "does not know" late=8 papr=0+1:${digest})
_replay(2 "does not know" lat=1)
_replay(2 "paper= is not" late=8 paper=0:${digest})

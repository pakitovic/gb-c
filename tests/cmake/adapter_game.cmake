# The bench of the commercial games on a Four Player Adapter
# (tests/dmg07/game.c; docs/research/phase-17.md, "Step 5 as built"),
# checked on synthetic ROMs, which CI has. It must accept a session in
# which the four stay in the transmission and listen, and say why it
# refuses the others: one that returns to the ping, and one with a console
# that hangs, which the adapter does not notice.
#
#   cmake -DGAME=<dmg07-game> -DROM=<dmg07-game-rom> -DPLAN=<a plan>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -P adapter_game.cmake

foreach(var GAME ROM PLAN DIR)
  if(NOT ${var})
    message(FATAL_ERROR "adapter_game.cmake: ${var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" emulator "${EMULATOR}")
file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")
set(frames 100)

function(_rom name back hang)
  execute_process(COMMAND ${emulator} "${ROM}" "${DIR}/${name}.gb"
                          ${back} ${hang}
    RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "dmg07-game-rom exited with ${status}")
  endif()
endfunction()

# dmg07-game on a ROM: it must exit with status and print why.
function(_game name status why)
  file(SHA256 "${DIR}/${name}.gb" sha256)
  execute_process(COMMAND ${emulator} "${GAME}" "${DIR}/${name}.gb"
                          ${sha256} "${PLAN}" ${frames} ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE got)
  if(NOT got EQUAL status OR NOT output MATCHES "${why}")
    message(SEND_ERROR "${name} ${ARGN}: exited with ${got}, not with "
                       "${status} and \"${why}\":\n${output}")
  endif()
endfunction()

_rom(stays 0 -)
_rom(returns 2 -)
_rom(one-hangs 0 3)
_rom(four-hang 0 0)

# The ROM draws nothing: the digest is that of white frames.
set(result "rate 28, size 4, 60 packets, \
6b21fb538acf93aa3265b4e46bc9bba5cd35ae5085a18bf7ffc8ae038d6fb035")
_game(stays 0 "${result}" "${result}")
_game(stays 1 "expected:" "another result")
_game(returns 1 "not in one transmission" "${result}")
_game(one-hangs 1 "console 3 no longer listens" "${result}")
_game(one-hangs 0 "console 3" "console 3 no longer listens to the adapter")
_game(four-hang 1 "console 1 no longer listens" "${result}")

# The sheet: a row of four pictures for each frame, in order and within
# the run.
_game(stays 0 "${result}" --show "${DIR}/sheet.pgm" 50 ${frames})
_game(one-hangs 1 "console 3" --show "${DIR}/hangs.pgm" 50)
file(SIZE "${DIR}/sheet.pgm" size)
math(EXPR expected "15 + 2 * 4 * 160 * 144") # "P5 640 288 255\n"
if(NOT size EQUAL expected)
  message(SEND_ERROR "the sheet has ${size} bytes, not ${expected}")
endif()
foreach(shown "101" "50;40" "50;50" "0" "40;90;50")
  _game(stays 2 "usage:" --show "${DIR}/refused.pgm" ${shown})
endforeach()

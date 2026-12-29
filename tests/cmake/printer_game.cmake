# The bench of the commercial games that print (tests/printer/game.c;
# docs/research/phase-18.md, "Step 5 as built"), checked on a synthetic ROM,
# which CI has. The ROM prints once the plan gives it a byte of battery RAM
# and presses A.
#
#   cmake -DGAME=<printer-game> -DROM=<printer-game-rom>
#         -DEMULATOR=<cross emulator, | for ;> -DDIR=<scratch folder>
#         -P printer_game.cmake

foreach(var GAME ROM DIR)
  if(NOT ${var})
    message(FATAL_ERROR "printer_game.cmake: ${var} is not set")
  endif()
endforeach()
string(REPLACE "|" ";" emulator "${EMULATOR}")
file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")

execute_process(COMMAND ${emulator} "${ROM}" "${DIR}/prints.gb"
  RESULT_VARIABLE status)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "printer-game-rom exited with ${status}")
endif()
file(SHA256 "${DIR}/prints.gb" sha256)

# printer-game with a plan of these lines: it must exit with status and
# print why.
set(plan "${DIR}/plan.txt")
function(_game lines status why)
  file(WRITE "${plan}" "${lines}")
  execute_process(COMMAND ${emulator} "${GAME}" ${turn} "${DIR}/prints.gb"
                          ${sha256}
                          dmg-b "${plan}" ${ARGN}
    OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE got)
  if(NOT got EQUAL status OR NOT output MATCHES "${why}")
    message(SEND_ERROR "${ARGN}, with the plan\n${lines}exited with ${got}, "
                       "not with ${status} and \"${why}\":\n${output}")
  endif()
endfunction()

set(ram "ram 0122 FF 5A\n")
set(press "20 20 1 a 5\n")
set(result "2 bands, 2 feeds, \
9f04dc47b38dffea5a5d3d9c9edfedd94e9f6239deeea388b55a770403df2b45")

# A turn is 68 frames, and there are four.
_game("# A comment.\n\n${ram}${press}" 0 "${result}" 400 "${result}")
_game("${ram}${press}" 1 "expected:" 400 "another result")
_game("${ram}${press}" 1 "still printing" 200 "${result}")
# Fast, 200 are enough, and the paper is the same.
set(turn --turn 295960)
_game("${ram}${press}" 0 "${result}" 200 "${result}")
set(turn --turn 0)
_game("${ram}${press}" 2 "usage:" 400 "${result}")
unset(turn)
_game("${press}" 1 "no paper" 400 "${result}")
_game("ram 0122 5A FF\n${press}" 1 "no paper" 400 "${result}")
_game("${ram}" 1 "no paper" 400 "${result}")

foreach(line "ram" "ram 0122" "ram 0122 100" "ram 0122 5G" "ram 1FFFF 00 00"
             "ram 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0" "20 20 1 a"
             "20 20 1 z 5")
  _game("${ram}${line}\n" 2 "line 2 is not a plan's" 400 "${result}")
endforeach()
_game("ram 2000 00\n" 2 "no such battery RAM" 400 "${result}")

# Another ROM than the one the test was made with.
set(right ${sha256})
string(REPEAT "0" 64 sha256)
_game("${ram}${press}" 2 "is another ROM" 400 "${result}")
set(sha256 ${right})

# What a person looks at: a picture for each frame, white before A and black
# after it, and the strip, whose feeds are white.
set(sheet "${DIR}/sheet.ppm")
set(paper "${DIR}/paper.pgm")
_game("${ram}${press}" 0 "${result}" 400 --show "${sheet}" "${paper}" 10 400)
file(READ "${sheet}" bytes HEX)
string(REPEAT "ff" 69120 white) # 160 * 144 * 3
string(REPEAT "00" 69120 black)
if(NOT bytes STREQUAL "50362031363020323838203235350a${white}${black}")
  message(SEND_ERROR "the sheet is not a white picture and a black one")
endif()
file(READ "${paper}" bytes HEX)
string(LENGTH "${bytes}" length)
math(EXPR expected "2 * (14 + 4 * 16 * 160)") # "P5 160 64 255\n"
string(REPEAT "ff" 2560 feed)
string(FIND "${bytes}" "503520313630203634203235350a${feed}" head)
if(NOT length EQUAL expected OR NOT head EQUAL 0)
  message(SEND_ERROR "the strip is not a feed, two bands and a feed")
endif()
_game("${ram}" 1 "no paper" 400 --show "${sheet}" "${paper}" 50)
foreach(shown "401" "50;40" "50;50" "0")
  _game("${ram}${press}" 2 "usage:" 400 --show "${sheet}" "${paper}" ${shown})
endforeach()

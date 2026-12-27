# Builds Den of Snakes from its pinned source and plays a game of it on one
# adapter (tests/dmg07/snakes.c; docs/research/phase-17.md, D7.4).
#
# The game's ROM is on itch.io, with no address a script can pin, so it is
# built here with GBDK-2020, the toolkit it is written for, as its Makefile
# does: each picture of res/ turned into C with the options beside it, each
# C file of src/ compiled, and all linked in one order. The compiler is a
# program of the machine that builds gb-c, so a cross build plays the game
# too. The ROM must have the SHA-256 given, on every host: snakes.c reads
# the game's variables where this build puts them.
#
#   cmake -DGBDK=<GBDK's folder> -DSOURCE=<the game's repository>
#         -DDIR=<scratch folder> -DROM_SHA256=<hex>
#         -DSNAKES=<dmg07-snakes> -DEMULATOR=<cross emulator, | for ;>
#         -DARGS=<its arguments after the ROM, | for ;>
#         -DRESULT=<the end of its last line>
#         -P den_of_snakes.cmake
#
# Without GBDK or the source it prints "skipped: " (the test's
# SKIP_REGULAR_EXPRESSION) and stops.

foreach(var DIR ROM_SHA256 SNAKES ARGS RESULT)
  if(NOT ${var})
    message(FATAL_ERROR "den_of_snakes.cmake: ${var} is not set")
  endif()
endforeach()
if(NOT IS_DIRECTORY "${GBDK}/bin" OR NOT IS_DIRECTORY "${SOURCE}/src")
  message("skipped: there is no GBDK-2020 for this machine, or no source "
          "of Den of Snakes")
  return()
endif()

# lcc takes its toolchain from here before it looks beside itself.
unset(ENV{GBDKDIR})

function(_run)
  execute_process(COMMAND ${ARGN} WORKING_DIRECTORY "${DIR}"
    OUTPUT_VARIABLE output ERROR_VARIABLE output RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "${ARGN}\nexited with ${status}:\n${output}")
  endif()
endfunction()

file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")
set(lcc "${GBDK}/bin/lcc" -msm83:gb)
set(objects)
file(GLOB pictures "${SOURCE}/res/*.png")
foreach(picture IN LISTS pictures)
  get_filename_component(name "${picture}" NAME_WE)
  file(READ "${picture}.meta" options)
  separate_arguments(options UNIX_COMMAND "${options}")
  _run("${GBDK}/bin/png2asset" "${picture}" ${options} -c ${name}.c)
  _run(${lcc} -I. -c -o ${name}.o ${name}.c)
  list(APPEND objects ${name}.o)
endforeach()
file(GLOB sources "${SOURCE}/src/*.c")
foreach(source IN LISTS sources)
  get_filename_component(name "${source}" NAME_WE)
  _run(${lcc} -I. -c -o ${name}.o "${source}")
  list(APPEND objects ${name}.o)
endforeach()
list(SORT objects)
_run(${lcc} "-Wm-yn4PLAYERGBDK?" -Wm-yk01 -Wl-j -o snakes.gb ${objects})
file(SHA256 "${DIR}/snakes.gb" sha256)
if(NOT sha256 STREQUAL ROM_SHA256)
  message(FATAL_ERROR "the ROM built is ${sha256}, not ${ROM_SHA256}")
endif()

string(REPLACE "|" ";" emulator "${EMULATOR}")
string(REPLACE "|" ";" args "${ARGS}")
execute_process(COMMAND ${emulator} "${SNAKES}" "${DIR}/snakes.gb" ${args}
  OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE status)
message("${output}${error}")
if(NOT status EQUAL 0)
  message(FATAL_ERROR "dmg07-snakes exited with ${status}")
endif()
string(FIND "${output}" "${RESULT}\n" found)
if(found EQUAL -1)
  message(FATAL_ERROR "the consoles agree, on another game than: ${RESULT}")
endif()

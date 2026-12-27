# Four captures of a real Four Player Adapter, replayed against the library
# (tests/dmg07/replay.c; docs/research/phase-17.md, D7). They are no ROMs,
# but they are fetched, verified and cached as the ROMs are.
#
# bbbbbr, the author of Pan Docs' chapter, recorded them; the repository's
# sources are in the public domain (bbbbbr/gbdk-gb-4-player). Each .sal is
# a ZIP archive.

set(gb_dmg07_captures "https://raw.githubusercontent.com/bbbbbr/\
gbdk-gb-4-player/44296d1fcd76b7d991189a5cdee3cdc3512e8c03/\
hardware_data_and_notes/logic_analyzer_captures/\
DMG-07%204%20Player%20Adapter%20-%20Transmission%20mode%20timing%20-%20")

# gb_dmg07_capture(<size> <rest of the name> <sha256> <bytes> <returns>):
# bytes and returns as replay.c explains them.
function(gb_dmg07_capture size file sha256 bytes returns)
  gb_rom_source(dmg07-capture-${size}
    URL "${gb_dmg07_captures}${file}"
    SHA256 ${sha256}
    PATHS digital-4.bin digital-5.bin digital-6.bin)
  gb_rom_source_status(dmg07-capture-${size} dir status)
  add_test(NAME dmg07-replay-size-${size}
    COMMAND dmg07-replay "${dir}" ${size} ${bytes} ${returns})
  set_tests_properties(dmg07-replay-size-${size} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "phase17;dmg07")
endfunction()

gb_dmg07_capture(1 "1%20byte%20per%20console%20-%204%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down.sal"
  e0e7b7c32f0ab9565ae3536d741f5e46388c6e26d3e5c92bed05c98e98f44085
  91356 46)
gb_dmg07_capture(2 "2%20byte%20per%20console%20-%208%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down.sal"
  57822e8bef819310498116ad2933c703de1b4fdbc9ecf33f6c9b3b8b35e0a060
  67822 5)
gb_dmg07_capture(3 "3%20byte%20per%20console%20-%2012%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down%20V2.sal"
  fb0b38bd3e12cc314ce9651169f230a87694f662e01ec902351134879356ed8f
  46008 0)
gb_dmg07_capture(4 "4%20byte%20per%20console%20-%2016%20byte%20packet%20\
size%20-%20speed%20step%2001%20to%20FF%20and%20down.sal"
  d617c4f849a58f003747fd2676bab7172e29ae05d507dee9d8c43ba3a0777820
  133708 81)

# Den of Snakes, a homebrew game for the adapter by the author of the
# captures: whole games in which every console must hold the same one at
# each tick (tests/dmg07/snakes.c; docs/research/phase-17.md, D7.4). The
# ROM is built from the pinned source, whose code is in the public domain
# and whose pictures are CC BY-NC-ND, and is never committed
# (tests/cmake/den_of_snakes.cmake). GBDK-2020 is fetched for the machine
# that builds; on the others the tests report skipped.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"
   AND CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  set(gb_gbdk_host linux64)
  set(gb_gbdk_sha256
    d7857a5f6d135ee4c249043ca26aad9f2ec8ab5d4106d97720d404114f42605c)
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin"
       AND CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "arm64")
  set(gb_gbdk_host macos-arm64)
  set(gb_gbdk_sha256
    289ee60e46c5a2785a21e35533f84a5131ed4a063b21b0dbdedc9a10af15bf78)
else()
  set(gb_gbdk_host "")
endif()
set(gb_gbdk_dir "")
if(gb_gbdk_host)
  gb_rom_source(gbdk-2020
    URL "https://github.com/gbdk-2020/gbdk-2020/releases/download/4.5.0/\
gbdk-${gb_gbdk_host}.tar.gz"
    SHA256 ${gb_gbdk_sha256}
    PATHS gbdk/bin gbdk/include gbdk/lib gbdk/libexec)
  gb_rom_source_status(gbdk-2020 gb_gbdk_dir gb_gbdk_status)
endif()
gb_rom_source(den-of-snakes
  URL https://github.com/bbbbbr/gbdk-gb-4-player
  COMMIT 44296d1fcd76b7d991189a5cdee3cdc3512e8c03
  PATHS src res)
gb_rom_source_status(den-of-snakes gb_snakes_dir gb_snakes_status)
set(gb_snakes_sha256
  967ac134ca13849c73703b0b4fd77a4b5ae6b58926645bb82692604511ea46a5)
string(REPLACE ";" "|" gb_snakes_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")

# gb_dmg07_snakes(<name> ARGS <dmg07-snakes' arguments after the ROM>...
#                 RESULT <the end of its last line>)
function(gb_dmg07_snakes name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "RESULT" "ARGS")
  string(REPLACE ";" "|" args "${arg_ARGS}")
  add_test(NAME ${name}
    COMMAND "${CMAKE_COMMAND}"
            "-DGBDK=${gb_gbdk_dir}/gbdk" "-DSOURCE=${gb_snakes_dir}"
            "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/den-of-snakes/${name}"
            -DROM_SHA256=${gb_snakes_sha256}
            "-DSNAKES=$<TARGET_FILE:dmg07-snakes>"
            "-DEMULATOR=${gb_snakes_emulator}"
            "-DARGS=${args}" "-DRESULT=${arg_RESULT}"
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/den_of_snakes.cmake")
  set_tests_properties(${name} PROPERTIES
    LABELS "phase17;rom;gate;active-phase;dmg07"
    SKIP_REGULAR_EXPRESSION "skipped: ")
endfunction()

gb_dmg07_snakes(dmg07-snakes-four
  ARGS dmg-b dmg-b dmg-b dmg-b
  RESULT "winner 1, 401 ticks, \
5a4273102610db3c4675da81b29fcd4d6c35609003494d158e5fd9eaf60f46d3")
gb_dmg07_snakes(dmg07-snakes-four-models
  ARGS mgb sgb2 cgb-e agb-a
  RESULT "winner 1, 593 ticks, \
316ffc98f66afcf388ff3d6aa455c83f4ec14f7b2344354d69c593c8247b74cd")
# Console 3's plug is pulled in the middle of the game.
gb_dmg07_snakes(dmg07-snakes-one-leaves
  ARGS dmg-b dmg-b dmg-b dmg-b --leaves 3 100
  RESULT "winner 1, 401 ticks, \
b754977346427230e279b0bddf6d1641ad5f7a687e4360bd176a12cdef0e2f19")

# Four captures of a real Four Player Adapter, replayed against the library
# (tests/dmg07/replay.c; docs/research/phase-17.md, D7). They are no ROMs,
# but they are fetched, verified and cached as the ROMs are.
#
# bbbbbr, the author of Pan Docs' chapter, recorded them; the repository's
# sources are in the public domain (bbbbbr/gbdk-gb-4-player). Each .sal is
# a ZIP archive.

# The labels of every test below that is not a capture's.
gb_phase_labels(gb_dmg07_phase 17)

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
    LABELS "${gb_dmg07_phase};rom;gate;dmg07"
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
# The same four consoles, the session cut by a save state every 9,973
# instructions: the same game to its last tick (D8).
gb_dmg07_snakes(dmg07-snakes-four-cut
  ARGS dmg-b dmg-b dmg-b dmg-b --every 9973
  RESULT "winner 1, 401 ticks, \
5a4273102610db3c4675da81b29fcd4d6c35609003494d158e5fd9eaf60f46d3")

# Commercial games with four consoles (tests/dmg07/game.c; docs/research/
# phase-17.md, D7.5, "Step 5 as built"): local files, skipped where
# GB_LOCAL_ROMS does not hold them, so in CI, and checked on the
# maintainer's machine. The plans of what the players press are in
# tests/dmg07/games/, and a bad one fails with the ROM missing too. Each
# result was taken from a session a person had looked at; it guards the
# session against changes and says nothing of the hardware.
#
# A game that needs a hack (docs/HACKS.md) gives after NO_HACKS the whole
# result without it, which a build without GB_HACKS must then show: that
# of a session with other pictures, which nobody looked at, or the
# sentence that says how the session fails.
#
# HELD_OUT: disabled while phase 17 is active, unless GB_RUN_HELD_OUT is
# on, as gb_rom_test()'s (cmake/GbRomTest.cmake).
#
# gb_dmg07_game(<name> <file> <sha256> <frames> <settings and packets>
#               <digest> [NO_HACKS <result>] [HELD_OUT])
function(gb_dmg07_game name file sha256 frames session digest)
  cmake_parse_arguments(PARSE_ARGV 6 arg "HELD_OUT" "NO_HACKS" "")
  set(labels ${gb_dmg07_phase} rom gate dmg07 local)
  if(arg_HELD_OUT)
    set(labels ${gb_dmg07_phase} rom held-out dmg07 local)
  endif()
  set(result "${session}, ${digest}")
  if(arg_NO_HACKS)
    list(APPEND labels needs-hack)
    if(NOT GB_HACKS)
      set(result "${arg_NO_HACKS}")
    endif()
  endif()
  _gb_rom_path(rom "${file}" "${GB_LOCAL_ROMS}")
  add_test(NAME dmg07-game-${name}
    COMMAND dmg07-game "${rom}" ${sha256}
            "${PROJECT_SOURCE_DIR}/tests/dmg07/games/${name}.txt"
            ${frames} "${result}")
  set_tests_properties(dmg07-game-${name} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "${labels}")
  if(arg_HELD_OUT AND GB_ACTIVE_PHASE EQUAL 17 AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(dmg07-game-${name} PROPERTIES DISABLED TRUE)
  endif()
endfunction()

# The bench itself, on synthetic ROMs, so on every CI target.
add_test(NAME dmg07-game-bench
  COMMAND "${CMAKE_COMMAND}" "-DGAME=$<TARGET_FILE:dmg07-game>"
          "-DROM=$<TARGET_FILE:dmg07-game-rom>"
          "-DEMULATOR=${gb_snakes_emulator}"
          "-DPLAN=${PROJECT_SOURCE_DIR}/tests/dmg07/games/wave-race.txt"
          "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/adapter-game"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/adapter_game.cmake")
set_tests_properties(dmg07-game-bench PROPERTIES
  LABELS "${gb_dmg07_phase};gate;dmg07")

# The race up to the leader's second lap. The digest needs H2, as the
# game's comparison with SameBoy does.
gb_dmg07_game(f1-race "F-1 Race (World) (Rev 1).gb"
  32ff6a1b3e5a53584dfe9e90ce5311b5afac48c9e0d2c0a3ac81fc39d333a961 8500
  "rate 28, size 4, 5160 packets"
  5dddf625b2ed76d408cef086ff14a2159a0a91c6e6187e51668392420ff9b3f5
  NO_HACKS "rate 28, size 4, 5160 packets, \
623223f7579abf2f0bba837058db0e2530f42ad24e8f9a089301651a4854737c")
# A whole race, which nobody finishes in time, and its table.
gb_dmg07_game(wave-race "Wave Race (USA, Europe).gb"
  5c11041f10b7ee96d433ef167dcb331acbf92deece796cdc10eb30ab7da1efee 5600
  "rate ff, size 1, 2799 packets"
  934ed977da0d5b45759524979c2a09d87d82c2b1d492e4ccd5261f24e18b9fb1)
# A whole game of doubles and its scoreboard.
gb_dmg07_game(top-rank-tennis "Top Rank Tennis (USA).gb"
  b6d848f3311331f2a73e1705ee08017ba49c22d70746dc3c7979998682a27982 10200
  "rate 85, size 3, 7348 packets"
  83fa813941d9abd2b86a970cdceafeea0560a055825445fe44fdafb9d2269975)
# The first 35 seconds of the race. Without H2 the consoles stop, blank or
# half drawn, before it starts.
gb_dmg07_game(f1-pole-position "F1 Pole Position (USA, Europe).gb"
  333d1f46efb1582ea444950d6e820543fea445e907e597e921ccfd3e4e9304f8 6500
  "rate 00, size 4, 5712 packets"
  218d88f2bcf86e51974cb74e57695232d29103e046aadf0234338b179d825039
  NO_HACKS "console 1 no longer listens to the adapter")
# An arena with four faces, who see and tag one another. Held-out until its
# run at the closing, which found that its request for the transmission was
# refused (docs/research/phase-17.md, "Step 7 as built").
gb_dmg07_game(faceball-2000 "Faceball 2000 (USA).gb"
  7689773cb3f483aa7bfcef61aa965041b3d11cd88642083992d50c0856dc9ddd 7000
  "rate aa, size 1, 3431 packets"
  1808296b9153efb140cfea4fefa98301164dc8f076316549bf123680f46b7b42)
# A set to its end, which nobody wins in time.
gb_dmg07_game(yoshis-cookie "Yoshi's Cookie (USA, Europe).gb"
  fb29a19cae1b04bf0f3e20e9f9853d62a5b3bf536c8aece32943442d5bb0a049 4500
  "rate f3, size 1, 3212 packets"
  ac4779c2f56bfefc0c015ea3a0db53c097ec1fbea7d4c79b8cddffbd70ac41e9
  HELD_OUT)
# The race up to the leader's second lap.
gb_dmg07_game(super-rc-pro-am "Super R.C. Pro-Am (USA, Europe).gb"
  e1517cc2d44bbcde58ea547cc4a777b475b1ddd0770fe231e2c3c5331cf0d19e 9000
  "rate f4, size 1, 6222 packets"
  29009e6ee6e235fbc6e80f37293c8dd6804324ab90fb03d427444c7b3a553e8d
  HELD_OUT)

# The state of a session on the adapter and the headless mode with it
# (docs/research/phase-17.md, D8, "Step 4 as built"; tests/cmake/
# adapter_session.cmake), on the synthetic ROM: the session cut by states
# after every EVERY instructions, a prime, in the four phases of the
# protocol; through the headless mode; and through two processes of it,
# the session's file saved by one at frame AT of the first console, with a
# byte in flight, and loaded by the other. The state where the session
# ends must have the SHA-256 given on every CI target: a commit that
# changes what the adapter's block holds raises STATE_VERSION in
# src/dmg07/state.c and these together, as one that changes a core's state
# changes them with those of tests/roms/state.cmake.
#
# "-" is an empty port. An SGB2 has its host, which holds its CPU for its
# first 106 frames and which only the headless mode gives it: that session
# is not cut by dmg07-session, its file is saved inside the hold, and the
# SHA-256 is that of the cores and the adapter without the host's block,
# which holds the phases of its start's jingle (tests/cmake/
# linked_session.cmake).
#
# gb_dmg07_state(<name> MODELS <model>... FRAMES <n> EVERY <n> AT <frame>
#                [HOST [INPUTS <port>/<WHEN:BUTTON:ACTION>...]]
#                STATE_SHA256 <hex>)
function(gb_dmg07_state name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "HOST"
    "FRAMES;EVERY;AT;STATE_SHA256" "MODELS;INPUTS")
  string(REPLACE ";" "|" models "${arg_MODELS}")
  string(REPLACE ";" "|" inputs "${arg_INPUTS}")
  add_test(NAME ${name}
    COMMAND "${CMAKE_COMMAND}"
            "-DSESSION=$<TARGET_FILE:dmg07-session>"
            "-DHEADLESS=$<TARGET_FILE:gb-headless>"
            "-DEMULATOR=${gb_snakes_emulator}"
            "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/adapter-session/${name}"
            "-DMODELS=${models}" -DHOST=${arg_HOST} "-DINPUTS=${inputs}"
            -DFRAMES=${arg_FRAMES} -DEVERY=${arg_EVERY} -DAT=${arg_AT}
            -DSTATE_SHA256=${arg_STATE_SHA256}
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/adapter_session.cmake")
  set_tests_properties(${name} PROPERTIES
    LABELS "${gb_dmg07_phase};rom;gate;state;frontend;dmg07")
endfunction()

gb_dmg07_state(dmg07-state-four MODELS dmg-b dmg-b dmg-b dmg-b
  FRAMES 90 EVERY 997 AT 15
  STATE_SHA256 85d355addfacebecae7541cf406a40f11b6cacdc38ffdb83ba38dca599ba47ab)
gb_dmg07_state(dmg07-state-four-models MODELS mgb dmg-0 cgb-e agb-a
  FRAMES 90 EVERY 997 AT 15
  STATE_SHA256 c8a84402d6b40d352447e8a690db883a747be77229df4d8fa1a8ae09b835528a)
gb_dmg07_state(dmg07-state-empty-port MODELS dmg-b - dmg-b
  FRAMES 90 EVERY 997 AT 15
  STATE_SHA256 705f7e2a4a36c723eb3b2153afb382f95677843fa941faa053013a84e753b5ad)
gb_dmg07_state(dmg07-state-sgb2 MODELS dmg-b dmg-b sgb2 dmg-b
  FRAMES 200 EVERY 997 AT 45 HOST
  INPUTS 3/2000000:a:press 4/5000000:down:press
  STATE_SHA256 5e16b3d353a3ab87d0f712a87b2b202cf394851c01e531b2116ef8443299238c)

add_test(NAME dmg07-headless-refusals
  COMMAND "${CMAKE_COMMAND}" "-DHEADLESS=$<TARGET_FILE:gb-headless>"
          "-DEMULATOR=${gb_snakes_emulator}"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/headless_refusals.cmake")
set_tests_properties(dmg07-headless-refusals PROPERTIES
  LABELS "${gb_dmg07_phase};gate;frontend;dmg07")

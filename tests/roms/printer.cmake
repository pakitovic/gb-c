# Recordings of real Game Boy Printers, replayed against the library
# (tests/printer/replay.c; docs/research/phase-18.md, D7.1, "Step 1 as
# built"). They are no ROMs, but they are fetched, verified and cached as
# the ROMs are.
#
# Raphael Boichot recorded them with a logic analyser: 19 sessions of games
# and five runs of a tester that provokes errors. The repository is under
# the GPLv3, so its files are fetched and never stored here. Each .sal is a
# ZIP archive.

gb_phase_labels(gb_printer_phase 18)

set(gb_printer_captures "https://raw.githubusercontent.com/\
Raphael-Boichot/Game-Boy-Printer-disassembly/\
b8fb26cc1e136ff65711e23b43893af1c437b400")

# gb_printer_capture(<name> <path of the .sal, without it> <sha256> <turn>
#                    <bytes> <packets> [<class>=<n>...]
#                    [paper=<first>+<sheets>:<sha256>] pictures=<n>):
# turn is that of the recorded printer's motor, in microseconds, and the
# rest is as replay.c explains it.
function(gb_printer_capture name path sha256 turn bytes packets)
  gb_rom_source(printer-capture-${name}
    URL "${gb_printer_captures}/${path}.sal"
    SHA256 ${sha256}
    PATHS digital-0.bin digital-1.bin digital-2.bin)
  gb_rom_source_status(printer-capture-${name} dir status)
  add_test(NAME printer-replay-${name}
    COMMAND printer-replay "${dir}" ${turn} ${bytes} ${packets} ${ARGN})
  set_tests_properties(printer-replay-${name} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "${gb_printer_phase};gate;printer")
endfunction()

# The digests of three prints of the recordings, which the games below must
# print too: Marin and Link on the cliff, the card Surfing Pikachu and the
# banner GAME BOY.
set(gb_paper_link
  f2899bce27fffc447d83f38eac7f54ca005048b6d2c5dded5bb65f65af737270)
set(gb_paper_tcg
  9831042ce99cfcfe01c7a9403b38d670728ea7221b238420f077672554e8c153)
set(gb_paper_mario
  a10164f92116d47d851a62cf9d537f439d9e7726b7a4be530f6ff7fd0b81dbc2)

# The sessions: 344 packets of 14,947 differ, as the dossier's model has
# them. 1942, Alice, Asteroids, Hello Kitty and McDonald's never ask while
# a job ends, so their turn cannot be measured and is the library's own.
#
# The pictures are those the margins of the jobs tell, each whole however
# many jobs it took, but for Mary-Kate and Ashley's: three lists with no feed
# after them, which come out as one (the dossier's addendum, C2).
gb_printer_capture(1942 real_datalogs/1942
  f5da518d2b67fa815d9442bfa6a279943658bb85d35c0c989df1ebe876ea847e
  1129000 6194 43 late=1 pictures=1)
gb_printer_capture(alice-in-wonderland real_datalogs/Alice_in_wonderlands
  6535cc9a8fb1ecf9c4a527b2426830f08d55e89a9906b1d4f48334a37385af4c
  1129000 6688 28 pictures=1)
gb_printer_capture(asteroids real_datalogs/Asteroids
  5b92098014c6abf0b8522a22902e7b0ba82cb5639e97b4e701baa3725ecd2db3
  1129000 43382 113 edge=2 pictures=1)
gb_printer_capture(dejiko-no-mahjong real_datalogs/Dejiko_no_Mahjong
  98b534d6f8cb5ad9212c7bf41116450a46b5d60a7229a3babf3e4dac8d36cc9d
  1101200 78774 4419 start=1 edge=4 pictures=3)
gb_printer_capture(densha-de-go-2 real_datalogs/Densha_de_go_2
  dc0951313f50ea541a8233b316bda7e15d3f14469bc710ea339e98afec565fbb
  1104400 11768 280 pictures=2)
gb_printer_capture(game-boy-camera real_datalogs/Game_Boy_Camera_print_sessions
  ea9a9717f53c0fd8dd0784e96b7bfe42de3b0182cb96c3eddc0dbffbe8a276ea
  1127600 48482 1005 edge=3 pictures=5)
gb_printer_capture(hamster-club real_datalogs/Hamster_Club
  a966cfa7060052b715e21b1d12b29c5a3931f3afe4185a179b43965efc012385
  1119400 38426 1537 late=186 misread=107 edge=3 pictures=4)
gb_printer_capture(hello-kitty-magical-museum
  real_datalogs/Hello_Kitty_no_magical_museum
  f493073c56f9d9af9e5a22c936c45576127272ade71f096971dff09ee6e14c04
  1129000 20184 96 pictures=3)
gb_printer_capture(links-awakening-dx real_datalogs/Links_awakening_DX
  58fdf6e3ebf58cfd797f75f0e0943cac09f240dc9a3cc6f3866e535e25d131b9
  1117400 22052 476 late=8 edge=1 paper=13+13:${gb_paper_link} pictures=3)
gb_printer_capture(love-hina-pocket real_datalogs/Love_hina_pocket
  714b3e488652755692577283260b983d98c4710ad9714857d6d81582c29d890a
  1103200 22322 503 pictures=3)
gb_printer_capture(mary-kate-and-ashley
  real_datalogs/Mary_kate_ashley_pocket_planner
  9ac9867853b2ea8c71ea7ad166d65a1dec5fec4efaa3886e2dd579d3fca4c9f2
  1143600 31356 624 pictures=1)
gb_printer_capture(mcdonalds-monogatari real_datalogs/McDonalds_Monogatari
  871b3c887fd5003d0752621c37c4308b34a7ee2ada8d50d21bb439330fe2d222
  1129000 11124 82 start=1 pictures=2)
gb_printer_capture(nakayoshi-cooking-5 real_datalogs/Nakayoshi_Cooking_series_5
  80c13d61969237a205513f9e1f992c345bf11f0e9e71a3484aa08932520b6818
  1087200 18330 99 edge=2 other=1 pictures=3)
gb_printer_capture(pokemon-crystal real_datalogs/Pokelmon_crystal
  efd3af20dad3ad4f0397f18ce078202a22a9ea7b5767d9dd9547d457cd6ac38d
  1100900 31984 892 edge=1 pictures=3)
gb_printer_capture(pokemon-tcg real_datalogs/Pokemon_TCG
  2fd6c64506ba0a09ea7608120611c4759be38bf79b547bad6a1b799b6cc82043
  1105700 33814 1535 edge=1 paper=17+17:${gb_paper_tcg} pictures=4)
gb_printer_capture(pokemon-picross real_datalogs/Pokemon_picross
  6c64a9a73a715aa169c2da64e48a1647e375ce2a5718530b219966dc5324352b
  1107000 14648 312 pictures=2)
gb_printer_capture(pokemon-pinball real_datalogs/Pokemon_pinball
  f3ebdcaa832929d3c5cac2d493624e6c79d64eedcfa8d6f992edc2ab3724d48c
  1106800 14678 315 start=1 pictures=2)
gb_printer_capture(super-mario-bros-deluxe real_datalogs/Super_Mario_Bros_Deluxe
  edb7c3ea24433db9aacef9aed41c9045b3aa465c12c6b9de3362cd9efa2a51ac
  1099000 92890 1795 late=10 edge=10 paper=65+33:${gb_paper_mario} pictures=6)
gb_printer_capture(tales-of-phantasia real_datalogs/Tales_of_Phantasia
  0aefc396273d6723096add19658fe6d0884e107c1765dd65d154c36f9916cf27
  1118200 18329 793 edge=1 pictures=3)

# The tester's runs, all on one printer, whose turn is the one that leaves
# the fewest differences (1.114 to 1.116 s give the same).
gb_printer_capture(tester-1 hardware_tests/captures/Printer_tester_1
  6b1500273e8e340d74003ee6375f9af333bba2e7e44fcd9079d404d9f30b4e0a
  1116000 61237 2198 start=77 late=355 misread=141 unread=1 edge=4 pictures=9)
gb_printer_capture(tester-2 hardware_tests/captures/Printer_tester_2
  7957f606e433ebceaf1e9aab995d609e332c5307981b247bb620bf08746ef1e1
  1116000 5202 324 start=72 late=37 unread=2 pictures=3)
gb_printer_capture(tester-3 hardware_tests/captures/Printer_tester_3
  57d95fe6d3e24ce6ad1c79d9ca071e6b0c9729a0c89221139266565974d7f567
  1116000 13276 748 start=73 late=68 misread=21 edge=9 pictures=9)
gb_printer_capture(tester-4 hardware_tests/captures/Printer_tester_4
  de1b22a8675a21c82010dd6d3a62483719a757f233291f83907ca3eb94a12be1
  1116000 13759 438 start=76 late=41 pictures=5)
gb_printer_capture(tester-5 hardware_tests/captures/Printer_tester_5
  1f9e4731d87ae4aacc3f8a35208133bafcd7e27e2cda11d7fb7ef51baa643e3a
  1116000 6728 224 start=111 late=7 pictures=2)

# What the replay refuses.
gb_rom_source_status(printer-capture-links-awakening-dx gb_capture_dir
  gb_capture_status)
string(REPLACE ";" "|" gb_replay_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME printer-replay-refusals
  COMMAND "${CMAKE_COMMAND}" "-DREPLAY=$<TARGET_FILE:printer-replay>"
          "-DEMULATOR=${gb_replay_emulator}" "-DDIR=${gb_capture_dir}"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/printer_replay.cmake")
set_tests_properties(printer-replay-refusals PROPERTIES
  SKIP_REGULAR_EXPRESSION "skipped: "
  LABELS "${gb_printer_phase};gate;printer")

# gbprinter, a homebrew ROM that prints what is typed on its keyboard, or a
# test pattern, and is known to work with a real printer (its README): what
# it prints through the headless mode's --printer, dot by dot
# (docs/research/phase-18.md, D7.4, "Step 3 as built"; tests/cmake/
# printed_paper.cmake). The repository is under the MIT licence and holds
# the ROM built. No boot ROM: the test needs none.
gb_rom_source(gbprinter FILE print.gb
  URL "https://raw.githubusercontent.com/mmuszkow/gbprinter/\
8309ce701628d679bdaf53734171c8cb942a53c7/print.gb"
  SHA256 e847cb137602b82522b979e64bb25ae88444d7f0068aea8cf080a37fac6a01b6)
gb_rom_source_status(gbprinter gb_gbprinter_dir gb_gbprinter_status)
string(REPLACE ";" "|" gb_gbprinter_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")

# gb_gbprinter(<name> <model> <budget in frames> <text; ~ ends a line>)
function(gb_gbprinter name model frames text)
  add_test(NAME ${name}@${model}
    COMMAND "${CMAKE_COMMAND}"
            "-DGBPRINTER=$<TARGET_FILE:gbprinter>"
            "-DHEADLESS=$<TARGET_FILE:gb-headless>"
            "-DEMULATOR=${gb_gbprinter_emulator}"
            "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/gbprinter/${name}@${model}"
            "-DROM=${gb_gbprinter_dir}/print.gb"
            -DMODEL=${model} -DFRAMES=${frames} "-DTEXT=${text}"
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/printed_paper.cmake")
  set_tests_properties(${name}@${model} PROPERTIES
    SKIP_REGULAR_EXPRESSION "skipped: "
    LABELS "${gb_printer_phase};rom;gate;frontend;printer;model-${model}")
endfunction()

# The pattern, on a model of each family with a link port, and a page of
# five lines: three bands, both keyboards, and a line that fills the page's
# width.
foreach(model IN ITEMS dmg-b sgb2 cgb-e agb-a)
  gb_gbprinter(gbprinter-pattern ${model} 1300 "PAT")
endforeach()
foreach(model IN ITEMS dmg-b cgb-e)
  gb_gbprinter(gbprinter-text ${model} 1300
    "100% [gb-c]~~====================~~ok?")
endforeach()

# The same print cut by a save state of the headless mode, in the data and in
# the job, and gone back over with its rewind (docs/research/phase-18.md, D8,
# "Step 4 as built"; tests/cmake/printer_state.cmake). The SGB2's file has the
# library's block and the printer's.
foreach(model IN ITEMS dmg-b sgb2 cgb-e)
  add_test(NAME gbprinter-state@${model}
    COMMAND "${CMAKE_COMMAND}"
            "-DGBPRINTER=$<TARGET_FILE:gbprinter>"
            "-DHEADLESS=$<TARGET_FILE:gb-headless>"
            "-DEMULATOR=${gb_gbprinter_emulator}"
            "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/gbprinter/state@${model}"
            "-DROM=${gb_gbprinter_dir}/print.gb" -DMODEL=${model}
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/printer_state.cmake")
  set_tests_properties(gbprinter-state@${model} PROPERTIES
    SKIP_REGULAR_EXPRESSION "skipped: "
    LABELS
    "${gb_printer_phase};rom;gate;state;frontend;printer;model-${model}")
endforeach()

add_test(NAME gbprinter-endings
  COMMAND "${CMAKE_COMMAND}"
          "-DGBPRINTER=$<TARGET_FILE:gbprinter>"
          "-DHEADLESS=$<TARGET_FILE:gb-headless>"
          "-DEMULATOR=${gb_gbprinter_emulator}"
          "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/gbprinter/endings"
          "-DROM=${gb_gbprinter_dir}/print.gb"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/printer_endings.cmake")
set_tests_properties(gbprinter-endings PROPERTIES
  SKIP_REGULAR_EXPRESSION "skipped: "
  LABELS "${gb_printer_phase};rom;gate;frontend;printer")

# Commercial games that print (tests/printer/game.c; docs/research/
# phase-18.md, D7.5, "Step 5 as built"): local files, skipped where
# GB_LOCAL_ROMS does not hold them, so in CI, and checked on the
# maintainer's machine. What the player presses and the battery RAM a game
# starts from are in tests/printer/games/, and a bad plan fails with the ROM
# missing too.
#
# The paper of three of them is a real console's: its digest is that of a
# print in a recording above, whose test finds it there. Pokemon Yellow has
# no recording: a person looked at its list, and the digest only guards it.
#
# gb_printer_game(<name> <file> <sha256> <model> <frames> <bands> <feeds>
#                 <digest>)
#
# Each runs again as printer-game-<name>-fast, with the turn of the player's
# fast printing (loop/printer.h, GBF_PRINTER_FAST_TURN): the same paper.
function(gb_printer_game name file sha256 model frames bands feeds digest)
  _gb_rom_path(rom "${file}" "${GB_LOCAL_ROMS}")
  set(run "${rom}" ${sha256} ${model}
    "${PROJECT_SOURCE_DIR}/tests/printer/games/${name}.txt" ${frames}
    "${bands} bands, ${feeds} feeds, ${digest}")
  add_test(NAME printer-game-${name} COMMAND printer-game ${run})
  add_test(NAME printer-game-${name}-fast
    COMMAND printer-game --turn 295960 ${run})
  set_tests_properties(printer-game-${name} printer-game-${name}-fast PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "${gb_printer_phase};rom;gate;printer;local;model-${model}")
endfunction()

# The bench itself, on a synthetic ROM, so on every CI target.
add_test(NAME printer-game-bench
  COMMAND "${CMAKE_COMMAND}" "-DGAME=$<TARGET_FILE:printer-game>"
          "-DROM=$<TARGET_FILE:printer-game-rom>"
          "-DEMULATOR=${gb_gbprinter_emulator}"
          "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/printer-game"
          -P "${PROJECT_SOURCE_DIR}/tests/cmake/printer_game.cmake")
set_tests_properties(printer-game-bench PROPERTIES
  LABELS "${gb_printer_phase};gate;printer")

gb_printer_game(pokemon-yellow
  "Pokemon - Edicion Amarilla - Edicion Especial Pikachu (Spain) \
(CGB+SGB Enhanced).gb"
  55d56d6f73225886bfdc0db1ddb754d2f4dfc6ef5ae74ddfa079c23b6ec80039
  dmg-b 10500 36 4
  e32dd05fa03bad3fa7f76720e2c151a1bc6f68bb687de8c87a49dac9a8cfc67b)
gb_printer_game(pokemon-tcg
  "Pokemon Trading Card Game (Europe) (En,Es,It) (Rev 1) (SGB Enhanced) \
(GB Compatible).gbc"
  f9bbd9ab87ea5711b7d463ed6f01a2a984fa387a9fbdc332b5da883ca7167ea8
  cgb-e 6400 13 4 ${gb_paper_tcg})
gb_printer_game(super-mario-bros-deluxe
  "Super Mario Bros. Deluxe (Europe) (Rev 2).gbc"
  c06af1a1c2a804e4169fd9bfd6eee7073545d88c97febc96c345dd10efd77547
  cgb-e 6500 29 4 ${gb_paper_mario})
gb_printer_game(links-awakening-dx
  "Legend of Zelda, The - Link's Awakening DX (USA, Europe) (Rev 2) \
(SGB Enhanced) (GB Compatible).gbc"
  5dee5816ed9b46cfc4a2d94f275e555dd3c5080eca00ded975a41a881a6d4c06
  cgb-e 7000 9 4 ${gb_paper_link})

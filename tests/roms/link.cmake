# The state of a linked session and the headless mode with two consoles
# (docs/ROADMAP.md, phase 14's gate; docs/research/phase-14.md, D9, D14's
# fourth step, "Step 4 as built"; tests/cmake/linked_session.cmake).
#
# Each pair runs through gb-romtest uncut and cut by a state of the
# session, both cores' and the cable's block, after every EVERY-th
# instruction either console runs, loaded back into the two cores and the
# link filled with $A5, $00, $5A and $FF in turn; through the headless
# mode, which must print gb-romtest's digests for each console; and
# through the headless mode across two processes, the session's file
# saved by one and loaded by the other. The state where the session ends
# must match the SHA-256 committed here on every CI target. A commit that
# changes what the cable's block holds raises STATE_VERSION in
# src/link/link.c and these digests together, as one that changes a
# core's state changes them with those of tests/roms/state.cmake.
#
#   docboy's two-player pair   a byte each way, with both pictures
#   link-basic                 a byte each way, master and slave
#   link-halt                  the slave in HALT, woken by the transfer
#   link-masters               two masters (Q9): the cable's two bits
#   link-stop-master           the master in STOP with a byte in flight,
#                              woken by a button; the file is saved there
#   link-stop-slave            the slave in STOP, an MGB linked to a DMG-B
#
# link-stop-master runs twice, the second time with an input that lands
# after the first console's own run has ended.
#
# The synthetic pairs are sameboy-compare's (tools/sameboy-compare/
# link_rom.c), written by gbsc-make-rom when the test runs. Their
# transfers happen within two frames, so their budgets are short and the
# cuts close: 97 is prime, and every pair has cuts with a byte in flight,
# which the test demands. All run from the post-boot state: no boot ROM
# to skip for.
#
# link-halt runs once more with an SGB2 as its second console, the
# master, with its host (D14, step 4b; "Step 4b as built"): the host
# holds its CPU for 106 frames, which pass in the session 114 clocks a
# turn while the DMG-B arms, halts, ends its own run and waits, plugged
# in; the eight bytes go in the SGB2's first two frames of its own. The
# cuts fall all along the hold, most of them part of the way into a held
# frame, and with a byte in flight after it; 997 is prime, and wider
# than the others' 97 for a run ten times as long. gb-headless saves its
# file at the DMG-B's fifth frame, inside the hold. link-basic runs with
# an SGB2 as its slave too: the DMG-B clocks its eight bytes into a
# console that is held, which drops them, its SC bit 7 clear, and
# gb-headless saves its file at the DMG-B's first frame, between two of
# them (the review of PR #244, S4). HOST compares gb-headless's state
# with gb-romtest's without the hosts' blocks, which differ in the phases
# of the host's jingle alone (tests/cmake/linked_session.cmake).

string(REPLACE ";" "|" gb_ls_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")

#   gb_link_session_test(<name>
#     PAIR <pair> | SOURCE <source> ROM <path> SECOND_ROM <path>
#     FRAMES <n> EVERY <n> HEADLESS_AT <frame> [FLIGHT] [HOST]
#     [ARGS <option>...] [SECOND_ARGS <option>...]
#     STATE_SHA256 <hex>)
#
# ARGS and SECOND_ARGS are options both programs take for a console
# (--model, --input). FLIGHT demands that the headless mode's file be
# saved with a byte in flight. HOST names a pair with an SGB2.
function(gb_link_session_test name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "FLIGHT;HOST"
    "PAIR;SOURCE;ROM;SECOND_ROM;FRAMES;EVERY;HEADLESS_AT;STATE_SHA256"
    "ARGS;SECOND_ARGS")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "gb_link_session_test(${name}): unknown arguments "
                        "${arg_UNPARSED_ARGUMENTS}")
  endif()
  foreach(required FRAMES EVERY HEADLESS_AT STATE_SHA256)
    if(NOT DEFINED arg_${required})
      message(FATAL_ERROR
        "gb_link_session_test(${name}): ${required} is required")
    endif()
  endforeach()
  if(DEFINED arg_PAIR)
    set(roms "-DPAIR=${arg_PAIR}" "-DMAKE_ROM=$<TARGET_FILE:gbsc-make-rom>")
  else()
    gb_rom_source_status(${arg_SOURCE} root status)
    if(NOT status)
      message(FATAL_ERROR "gb_link_session_test(${name}): there is no "
                          "gb_rom_source(${arg_SOURCE}) before this test")
    endif()
    set(roms "-DROM1=${root}/${arg_ROM}" "-DROM2=${root}/${arg_SECOND_ROM}")
  endif()
  string(REPLACE ";" "|" args1 "${arg_ARGS}")
  string(REPLACE ";" "|" args2 "${arg_SECOND_ARGS}")
  add_test(NAME ${name}
    COMMAND "${CMAKE_COMMAND}"
            "-DROMTEST=$<TARGET_FILE:gb-romtest>"
            "-DHEADLESS=$<TARGET_FILE:gb-headless>"
            "-DEMULATOR=${gb_ls_emulator}"
            "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/link-session/${name}"
            ${roms}
            "-DARGS1=${args1}" "-DARGS2=${args2}"
            -DFRAMES=${arg_FRAMES} -DEVERY=${arg_EVERY}
            -DHEADLESS_AT=${arg_HEADLESS_AT} -DFLIGHT=${arg_FLIGHT}
            -DHOST=${arg_HOST}
            -DSTATE_SHA256=${arg_STATE_SHA256}
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/linked_session.cmake")
  gb_phase_labels(phase_labels 14)
  set_tests_properties(${name} PROPERTIES
    LABELS "${phase_labels};rom;gate;state;frontend;link"
    SKIP_REGULAR_EXPRESSION "skipped: ")
endfunction()

gb_link_session_test(link-session-docboy-two-players
  SOURCE docboy
  ROM "serial/serial_two_players_basic_transfer_master.gb"
  SECOND_ROM "serial/serial_two_players_basic_transfer_slave.gb"
  FRAMES 120 EVERY 499 HEADLESS_AT 40
  STATE_SHA256 392d643dad58e2ec3a10d5cc85719301e97a434467020fa447345ee728e26670)
gb_link_session_test(link-session-basic PAIR basic
  FRAMES 12 EVERY 97 HEADLESS_AT 1
  STATE_SHA256 63ebc73561c6ab00e91d27fc32ef31f0efa052b3bcfd9d33c9a87bd66a7f3461)
gb_link_session_test(link-session-halt PAIR halt
  FRAMES 12 EVERY 97 HEADLESS_AT 1
  STATE_SHA256 5143834efc827d5fd92e83ebce7f6eceb83a063b29720f37e116a00e825dbff4)
gb_link_session_test(link-session-masters PAIR masters
  FRAMES 12 EVERY 97 HEADLESS_AT 1
  STATE_SHA256 c3dc2f9a8ed873c088975bce17060aba6b84739a15f27360424e3530d685327e)
gb_link_session_test(link-session-stop-master PAIR stop-master
  ARGS --input 400000:a:press
  FRAMES 10 EVERY 97 HEADLESS_AT 3 FLIGHT
  STATE_SHA256 9227a6f2a103ce819e4daa7a545c2ca89294ea1b22743470719b34a87af6d934)
# The first console's run ends at clock 744,812 and the second's at
# 767,964: the release lands on a console already judged, which runs on,
# plugged in, and must still take it in both programs (review of PR #240,
# B1).
gb_link_session_test(link-session-stop-master-late-input PAIR stop-master
  ARGS --input 400000:a:press --input 750000:a:release
  FRAMES 10 EVERY 97 HEADLESS_AT 3 FLIGHT
  STATE_SHA256 7a67ba82c0f1f27af0f31434f615de3367658f584985cc5bd71da6d2dad7aaa0)
gb_link_session_test(link-session-stop-slave@mgb PAIR stop-slave
  SECOND_ARGS --model mgb --input 400000:a:press
  FRAMES 10 EVERY 97 HEADLESS_AT 3
  STATE_SHA256 249eef782cf37d8a2239b5f511e38f6e4fc145be6a0f2017800d383176cef296)
gb_link_session_test(link-session-halt@dmg-b+sgb2 PAIR halt
  SECOND_ARGS --model sgb2
  FRAMES 12 EVERY 997 HEADLESS_AT 5 HOST
  STATE_SHA256 4c542202af642894b15b3e1f36945d4ac3e52c98221cc196e83e9a7feebb816c)
gb_link_session_test(link-session-basic@dmg-b+sgb2 PAIR basic
  SECOND_ARGS --model sgb2
  FRAMES 12 EVERY 997 HEADLESS_AT 1 HOST
  STATE_SHA256 279e816e1007d750ab9b174e46aa427968fe015907735188695e68701598b7cb)

# The second console with a boot ROM of its own size, 2,304 bytes: the
# DMG-B's eight bytes reach a CGB-E still in its boot ROM (review of PR
# #318, N1; docs/research/phase-15.md, the addendum of D16, P1).
gb_rom_source_status(cgbe-boot-rom gb_ls_boot_dir gb_ls_boot_status)
gb_link_session_test(link-session-basic-boot-rom@dmg-b+cgb-e PAIR basic
  SECOND_ARGS --model cgb-e --boot-rom "${gb_ls_boot_dir}/cgbE_boot.bin"
  FRAMES 12 EVERY 997 HEADLESS_AT 1
  STATE_SHA256 983f76798822e06cd66a41f914a71a8dec070bb4aa4b3589bf61a69be62b9769)
gb_phase_labels(gb_ls_phase 15)
set_property(TEST link-session-basic-boot-rom@dmg-b+cgb-e
  PROPERTY LABELS "${gb_ls_phase};rom;gate;state;frontend;link")

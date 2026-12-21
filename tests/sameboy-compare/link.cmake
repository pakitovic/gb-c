# Phase 14: two consoles joined by a cable against two linked SameBoys
# (tools/sameboy-compare, link; docs/research/phase-14.md, M3, M4, M6-M8,
# D10, D14).
#
# The synthetic pairs (tools/sameboy-compare/link_rom.h), each registered
# three times, 20,000 entries of each console from the $0100 handoff, past
# the last of a pair's rounds:
#
#   sameboy_link_self_<pair>   two linked SameBoys against two more: the
#     comparison of a pair agrees with itself, so the tool's own order of
#     running two consoles is the same on every run.
#   sameboy_link_cable_<pair>  two linked SameBoys against two with no
#     cable: it must report a divergence, so each pair is one the cable
#     changes and turns red without it (D10). link-slaves is the one pair
#     with nothing to carry: two slaves wait for ever, cable or not (M6),
#     and it must agree.
#   sameboy_link_<pair>        two linked SameBoys against two gb-c cores:
#     the gate's comparison.
#
# The right side of the gate's comparisons is two gb-c cores joined by the
# link library, its cable and its session (include/gb/gb_link.h;
# tools/sameboy-compare/gbc_side.h, link()), the library the player runs
# (D6). They were pending, passing only on a reported divergence, until
# the core had its bit endpoint and the library its session (D14, steps 2
# and 3); the change that landed the library made all thirteen agree and
# emptied gb_sc_link_pending, which stays for a comparison that waits for
# a later step.
#
# link-masters agrees against the dossier's first reading of M6: on two
# linked SameBoys the console that ends its byte second reads $FE, not
# $FF, since the other one has just cleared SC bit 7 and a console with
# SC bit 7 clear answers a 0 (GB_serial_get_data_bit(), Core/gb.c:
# 1350-1362); with no cable both read $FF. The library's cable gives the
# same, with no case of its own for it (maintainer's decision on Q9,
# 2026-12-14; phase-14.md, "Step 3 as built").
#
# The two STOP pairs wake their stopped console with a press of A, given
# in clocks from the handoff.
#
# docboy's two-player pair is compared too, picture by picture from
# power-on over 400 frames, 55 past the frame both screens show ok.png on
# two linked SameBoys. Its self-test is the one that pins the SameBoy
# side's cable to a result that is not its own: both of its screens must
# be docboy's ok.png, which a cable that carries the wrong bit, or hands
# over the pulse before it reads the other side's bit, does not show (the
# PR #222 review, B1). The pair whose slave writes SC = $00 must show it
# on neither screen (M3).
#
# link-halt with an SGB2 as the first console, the slave, and a DMG-B as
# the second is the gate's fourth criterion. The SGB2's boot ROM ends
# about 230 frames before the DMG-B's, so its slave arms and halts, and
# the master finds it waiting. Its traces start at power-on (--from
# 0000), so that CY is counted from the same instant on both consoles and
# on both sides: from the handoff each console would count from its own,
# and a gb-c side started at the handoff would wake its slave 21 million
# clocks early for ever (the review, S1). 2,230,000 entries pass the
# DMG-B's boot ROM, 2,205,106 entries, and its eight rounds.
#
# The same pair once more with the SGB2 under its host (--host yes; D14,
# step 4b; "Step 4b as built"): SameBoy's own model of the console, with
# its HLE of the Super NES side, against gb-c's core under the Super Game
# Boy library. The host holds the CPU for 106 frames, during which
# SameBoy's GB_run() returns 228 ticks a call with no instruction run
# (Core/gb.c:1197-1210) and the session counts 114 clocks a turn
# (gb_link_hold()): the SGB2's first entry has a CY of 7,443,748 on both
# sides, and the DMG-B's bytes land on the same clocks only if every
# held turn was counted.
#
# An SGB on the NTSC or PAL clock has no link port and the tool refuses
# it, as the library will (D8).
#
# Included twice by CMakeLists.txt, as mgb.cmake is: with SameBoy built,
# and with gb_sc_link_missing set when it was not downloaded.
set(gb_sc_link_pairs basic dropped late sb-master sb-slave sc-master
  sc-slave masters slaves halt stop-master stop-slave)
set(gb_sc_link_pending "")
set(gb_sc_link_instructions 20000)
set(gb_sc_link_tests "")
gb_rom_source_status(sgb2-boot-rom gb_sc_link_sgb2_dir gb_sc_link_sgb2_status)
gb_rom_source_status(docboy gb_sc_link_docboy_dir gb_sc_link_docboy_status)

# Registers one comparison: the test's name, whether it must agree (same)
# or report a divergence (diverged), or the output that passes it, then
# the link command's arguments.
function(gb_sc_link_test name expect)
  if(gb_sc_link_missing)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}" -E echo
             "skipped: SameBoy ${GB_SAMEBOY_COMMIT} was not downloaded")
    set_tests_properties(${name} PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  else()
    add_test(NAME ${name} COMMAND sameboy-compare link ${ARGN})
    if(expect STREQUAL "same")
      set(pass "no (divergence|difference in [0-9]+ frames) on either console")
    elseif(expect STREQUAL "diverged")
      set(pass "link: the (traces diverge|pictures differ)")
    else()
      set(pass "${expect}")
    endif()
    set_tests_properties(${name} PROPERTIES
      PASS_REGULAR_EXPRESSION "${pass}" SKIP_RETURN_CODE 77)
  endif()
  set(gb_sc_link_tests ${gb_sc_link_tests} ${name} PARENT_SCOPE)
endfunction()

# The gate's comparison of a test, by whether it is still pending.
function(gb_sc_link_gate name)
  if(name IN_LIST gb_sc_link_pending)
    gb_sc_link_test(${name} diverged ${ARGN})
  else()
    gb_sc_link_test(${name} same ${ARGN})
  endif()
  set(gb_sc_link_tests ${gb_sc_link_tests} PARENT_SCOPE)
endfunction()

foreach(pair IN LISTS gb_sc_link_pairs)
  set(first --boot-rom "${gb_sc_boot_rom}" --synthetic link-${pair}-1)
  set(second --synthetic2 link-${pair}-2)
  if(pair STREQUAL "stop-master")
    list(APPEND first --input 400000:a:press)
  elseif(pair STREQUAL "stop-slave")
    list(APPEND second --input 400000:a:press)
  endif()
  set(args ${first} ${second} --max-instructions ${gb_sc_link_instructions})
  gb_sc_link_test(sameboy_link_self_${pair} same ${args} --right sameboy)
  if(pair STREQUAL "slaves")
    gb_sc_link_test(sameboy_link_cable_${pair} same ${args}
      --right sameboy-unlinked)
  else()
    gb_sc_link_test(sameboy_link_cable_${pair} diverged ${args}
      --right sameboy-unlinked)
  endif()
  gb_sc_link_gate(sameboy_link_${pair} ${args})
endforeach()

# An SGB2 and a DMG-B (M9, D8), with the tool's own two runs of them.
set(gb_sc_link_sgb2
  --model sgb2 --boot-rom "${gb_sc_link_sgb2_dir}/sgb2_boot.bin"
  --synthetic link-halt-1
  --synthetic2 link-halt-2 --model dmg-b --boot-rom "${gb_sc_boot_rom}"
  --from 0000 --max-instructions 2230000)
gb_sc_link_test(sameboy_link_self_halt@sgb2+dmg-b same
  ${gb_sc_link_sgb2} --right sameboy)
gb_sc_link_test(sameboy_link_cable_halt@sgb2+dmg-b diverged
  ${gb_sc_link_sgb2} --right sameboy-unlinked)
gb_sc_link_gate(sameboy_link_halt@sgb2+dmg-b ${gb_sc_link_sgb2})
set(gb_sc_link_sgb2_host --host yes ${gb_sc_link_sgb2})
gb_sc_link_test(sameboy_link_self_halt@sgb2-host+dmg-b same
  ${gb_sc_link_sgb2_host} --right sameboy)
gb_sc_link_test(sameboy_link_cable_halt@sgb2-host+dmg-b diverged
  ${gb_sc_link_sgb2_host} --right sameboy-unlinked)
gb_sc_link_gate(sameboy_link_halt@sgb2-host+dmg-b ${gb_sc_link_sgb2_host})
# Two SGB2s, each under its host, both held at once: every turn of the
# first 106 frames is a hold, of one console and then of the other (the
# review of PR #244, S4).
set(gb_sc_link_sgb2_hosts
  --model sgb2 --host yes --boot-rom "${gb_sc_link_sgb2_dir}/sgb2_boot.bin"
  --synthetic link-basic-1 --synthetic2 link-basic-2 --host yes
  --from 0000 --max-instructions 400000)
gb_sc_link_test(sameboy_link_self_basic@sgb2-host+sgb2-host same
  ${gb_sc_link_sgb2_hosts} --right sameboy)
gb_sc_link_test(sameboy_link_cable_basic@sgb2-host+sgb2-host diverged
  ${gb_sc_link_sgb2_hosts} --right sameboy-unlinked)
gb_sc_link_gate(sameboy_link_basic@sgb2-host+sgb2-host ${gb_sc_link_sgb2_hosts})

# docboy's pairs on four SameBoys, judged by docboy's picture, and the
# first against gb-c.
set(gb_sc_link_docboy --boot-rom "${gb_sc_boot_rom}"
  --rom "${gb_sc_link_docboy_dir}/serial/serial_two_players_basic_transfer_master.gb"
  --rom2 "${gb_sc_link_docboy_dir}/serial/serial_two_players_basic_transfer_slave.gb"
  --frames 400)
gb_rom_source_status(docboy-results gb_sc_link_results_dir
                     gb_sc_link_results_status)
set(gb_sc_link_ok --right sameboy
  --reference "${gb_sc_link_results_dir}/ok.png"
  --palette 839500,4A6900,295500,104000)
gb_sc_link_test(sameboy_link_self_docboy_two_players
  "both consoles show the reference" ${gb_sc_link_docboy} ${gb_sc_link_ok})
gb_sc_link_test(sameboy_link_self_docboy_two_players_sc_00
  "console 1: [0-9]+ pixels off the reference\nconsole 2: [0-9]+ pixels off"
  --boot-rom "${gb_sc_boot_rom}"
  --rom "${gb_sc_link_docboy_dir}/serial/serial_two_players_basic_transfer_master.gb"
  --rom2 "${gb_sc_link_docboy_dir}/serial/serial_two_players_basic_transfer_slave_sc_00.gb"
  --frames 400 ${gb_sc_link_ok})
gb_sc_link_gate(sameboy_link_docboy_two_players ${gb_sc_link_docboy})

# Phase 15, step 15: two linked CGB-Es (docs/research/phase-15.md, M12,
# D14, "Step 15 as built"). The CGB pairs of link_rom.h run in CGB mode,
# each at one of the serial port's four rates (8,192 and 262,144 Hz in
# single speed, 16,384 and 524,288 in double), with the slave writing
# SC = $82 in some rounds and the master moving from the normal clock to
# the fast one in the middle of a byte; link-cgb-mixed and
# link-cgb-mixed-slave put the two consoles at different speeds, the
# master in double speed and in single, and link-cgb-compat is a DMG
# cartridge in compatibility mode, where SC = $83 keeps the normal clock.
# 130,000 entries pass the last round of every pair, the pause of each
# speed switch included. The pictures are compared too, as 15-bit
# colours, from power-on through the boot ROM's logo.
set(gb_sc_link_cgb_pairs cgb-normal cgb-fast cgb-ds-normal cgb-ds-fast
  cgb-mixed cgb-mixed-slave cgb-compat)
gb_rom_source_status(cgbe-boot-rom gb_sc_link_cgb_dir gb_sc_link_cgb_status)
set(gb_sc_link_cgb_boot --model cgb-e
  --boot-rom "${gb_sc_link_cgb_dir}/cgbE_boot.bin")
set(gb_sc_link_cgb_before ${gb_sc_link_tests})
foreach(pair IN LISTS gb_sc_link_cgb_pairs)
  set(args ${gb_sc_link_cgb_boot} --synthetic link-${pair}-1
    --synthetic2 link-${pair}-2 --max-instructions 130000)
  gb_sc_link_test(sameboy_link_self_${pair} same ${args} --right sameboy)
  gb_sc_link_test(sameboy_link_cable_${pair} diverged ${args}
    --right sameboy-unlinked)
  gb_sc_link_gate(sameboy_link_${pair} ${args})
endforeach()
foreach(pair cgb-fast cgb-compat)
  gb_sc_link_gate(sameboy_link_frames_${pair} ${gb_sc_link_cgb_boot}
    --synthetic link-${pair}-1 --synthetic2 link-${pair}-2 --frames 300)
endforeach()
# A reference picture is judged as shades.
gb_sc_link_test(sameboy_link_refuses_a_cgb_reference
  "the cgb-e draws colours"
  ${gb_sc_link_cgb_boot} --synthetic link-cgb-fast-1
  --synthetic2 link-cgb-fast-2 --frames 10
  --reference "${CMAKE_CURRENT_SOURCE_DIR}/link.cmake"
  --palette FFFFFF,AAAAAA,555555,000000)
set(gb_sc_link_cgb_tests ${gb_sc_link_tests})
list(REMOVE_ITEM gb_sc_link_cgb_tests ${gb_sc_link_cgb_before})

# No link port on an SGB (D8): a usage error, before any file is read.
gb_sc_link_test(sameboy_link_refuses_sgb "the sgb has no link port"
  --model sgb --boot-rom "${gb_sc_boot_rom}" --synthetic link-basic-1
  --synthetic2 link-basic-2 --max-instructions 100)
gb_sc_link_test(sameboy_link_refuses_sgb-pal "the sgb-pal has no link port"
  --boot-rom "${gb_sc_boot_rom}" --synthetic link-basic-1
  --synthetic2 link-basic-2 --model sgb-pal --max-instructions 100)
# A host is an SGB2's, and its held frames are counted from power-on.
gb_sc_link_test(sameboy_link_refuses_a_host_of_a_dmg
  "--host yes is for an SGB2"
  --boot-rom "${gb_sc_boot_rom}" --host yes --synthetic link-basic-1
  --synthetic2 link-basic-2 --from 0000 --max-instructions 100)
gb_sc_link_test(sameboy_link_refuses_a_host_from_the_handoff
  "--host yes is for an SGB2"
  --model sgb2 --host yes --boot-rom "${gb_sc_boot_rom}"
  --synthetic link-basic-1 --synthetic2 link-basic-2 --model dmg-b
  --max-instructions 100)

# --sav-sha256 is refused without a file, and --sav on a cartridge with
# a clock. A .sav with another digest is a missing asset: the run says
# "skipped" and leaves with 77, which this test reads as text, since a
# skipped test would show nothing.
gb_sc_link_test(sameboy_link_refuses_a_sav_digest_alone
  "--sav-sha256 needs --sav"
  --boot-rom "${gb_sc_boot_rom}" --synthetic link-basic-1
  --sav-sha256 00 --synthetic2 link-basic-2 --max-instructions 100)
gb_sc_link_test(sameboy_link_skips_another_sav
  "skipped: [^\n]* has SHA-256 [0-9a-f]+, expected 0000"
  --boot-rom "${gb_sc_boot_rom}" --synthetic link-basic-1
  --sav "${CMAKE_CURRENT_SOURCE_DIR}/scripts/link-tetris-2.txt"
  --sav-sha256
  0000000000000000000000000000000000000000000000000000000000000000
  --synthetic2 link-basic-2 --max-instructions 100)
if(NOT gb_sc_link_missing)
  set_property(TEST sameboy_link_skips_another_sav
               PROPERTY SKIP_RETURN_CODE)
endif()

# link-battery sends each console's first byte of cartridge RAM over the
# cable, so each .sav must reach its own console on both sides: the run
# with the right side left without them diverges.
string(REPEAT "Z" 8192 gb_sc_link_sav1)
string(REPEAT "3" 8192 gb_sc_link_sav2)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/link-battery-1.sav"
     "${gb_sc_link_sav1}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/link-battery-2.sav"
     "${gb_sc_link_sav2}")
string(SHA256 gb_sc_link_sha1 "${gb_sc_link_sav1}")
string(SHA256 gb_sc_link_sha2 "${gb_sc_link_sav2}")
set(gb_sc_link_battery
  --boot-rom "${gb_sc_boot_rom}" --synthetic link-battery-1
  --sav "${CMAKE_CURRENT_BINARY_DIR}/link-battery-1.sav"
  --sav-sha256 ${gb_sc_link_sha1}
  --synthetic2 link-battery-2
  --sav "${CMAKE_CURRENT_BINARY_DIR}/link-battery-2.sav"
  --sav-sha256 ${gb_sc_link_sha2} --max-instructions 3000)
gb_sc_link_test(sameboy_link_battery same ${gb_sc_link_battery})
gb_sc_link_test(sameboy_link_battery_right_unloaded diverged
  ${gb_sc_link_battery} --right-sav no)
gb_sc_link_test(sameboy_link_refuses_a_sav_with_a_clock
  "link-clock-1 has a clock"
  --boot-rom "${gb_sc_boot_rom}" --synthetic link-clock-1
  --sav "${CMAKE_CURRENT_BINARY_DIR}/link-battery-1.sav"
  --synthetic2 link-clock-2 --max-instructions 100)

set_tests_properties(${gb_sc_link_tests} PROPERTIES
  LABELS "phase14;sameboy-compare;gate")
set_tests_properties(${gb_sc_link_cgb_tests} PROPERTIES
  LABELS "phase15;sameboy-compare;gate")

# Local commercial ROMs, two consoles by cable on both pictures from
# power-on (D11; phase-14.md, "Commercial ROMs", "Held-out run"): skipped
# where GB_LOCAL_ROMS does not hold them, so in CI, and checked on the
# maintainer's machine. Each console has its own script,
# scripts/link-<name>-1.txt and -2.txt, and the two digests are of the
# last frame of each console, the ones a person looked at to see the
# scripts had the game in play, as sgb.cmake's are. The scripts are also
# loaded over a synthetic pair, so a line the tool refuses is seen where
# the game is missing. Arguments after the digests: a second ROM with its
# SHA-256 and the two .sav files with theirs (SECOND, SAVES), and
# held-out for the phase's held-out tests, disabled while the phase was
# developed, as gb_rom_test()'s are, and gate tests since it closed.
if(GB_LOCAL_ROMS STREQUAL "")
  set(gb_sc_link_local "GB_LOCAL_ROMS-is-not-set")
else()
  set(gb_sc_link_local "${GB_LOCAL_ROMS}")
endif()
function(gb_sc_link_local name file sha frames digest1 digest2)
  cmake_parse_arguments(PARSE_ARGV 6 arg "held-out" "" "SECOND;SAVES")
  string(REPLACE "_" "-" script "${name}")
  set(script "${CMAKE_CURRENT_SOURCE_DIR}/scripts/link-${script}")
  set(first --rom "${gb_sc_link_local}/${file}" --rom-sha256 ${sha})
  if(arg_SECOND)
    list(GET arg_SECOND 0 file)
    list(GET arg_SECOND 1 sha)
  endif()
  set(second --rom2 "${gb_sc_link_local}/${file}" --rom-sha256 ${sha})
  if(arg_SAVES)
    list(GET arg_SAVES 0 sav1)
    list(GET arg_SAVES 1 sha1)
    list(GET arg_SAVES 2 sav2)
    list(GET arg_SAVES 3 sha2)
    list(APPEND first --sav "${gb_sc_link_local}/${sav1}" --sav-sha256 ${sha1})
    list(APPEND second --sav "${gb_sc_link_local}/${sav2}"
         --sav-sha256 ${sha2})
  endif()
  gb_sc_link_test(sameboy_link_script_${name}
    "^no difference in 1 frames on either console"
    --boot-rom "${gb_sc_boot_rom}" --synthetic link-basic-1
    --input-file "${script}-1.txt" --synthetic2 link-basic-2
    --input-file "${script}-2.txt" --frames 1)
  string(CONCAT same "^no difference in ${frames} frames on either "
         "console, last frames ${digest1} ${digest2}")
  gb_sc_link_test(sameboy_link_${name} "${same}"
    --boot-rom "${gb_sc_boot_rom}" ${first} --input-file "${script}-1.txt"
    ${second} --input-file "${script}-2.txt" --frames ${frames})
  set_tests_properties(sameboy_link_script_${name} PROPERTIES
    LABELS "phase14;sameboy-compare;gate")
  set(labels phase14 sameboy-compare gate local)
  if(arg_held-out)
    list(APPEND labels held-out)
    if(GB_ACTIVE_PHASE EQUAL 14 AND NOT GB_RUN_HELD_OUT)
      set_tests_properties(sameboy_link_${name} PROPERTIES DISABLED TRUE)
    endif()
  endif()
  set_tests_properties(sameboy_link_${name} PROPERTIES LABELS "${labels}")
endfunction()

# The gate's three (D11). The first console of Tetris and of Dr. Mario
# asks for the two-player game and plays two rounds of it; the trade
# starts from two .sav files of the maintainer's, each in front of the
# Cable Club's counter, and completes.
gb_sc_link_local(tetris "Tetris (W) (V1.1) [!].gb"
  0d6535aef23969c7e5af2b077acaddb4a445b3d0df7bf34c8acef07b51b015c3 4000
  92a353ac6a19b552 ff5915f9c9fdeb3e)
gb_sc_link_local(dr_mario "Dr. Mario (W) (V1.1).gb"
  507939ba5a53506d0ee52abb0eb6749f497c492e8be79eb106010020b50065bd 4000
  dee486a5ac5ffeae d31b64715ad71ce0)
gb_sc_link_local(pokemon_trade
  "Pokemon - Edicion Roja (Spain) (SGB Enhanced).gb"
  a756cf7ad888aa46de4b9699a177a0edf1775e59eb6330014c6f5c139be9c45d 7500
  27b907aaad2d0d7c 7e0fd76ad93fe6cc
  SECOND "Pokemon - Edicion Azul (Spain) (SGB Enhanced).gb"
  31317f74fed2935dfc5fbb6ada766cf8515949c85c6c6e8d32d0f752b85b8f9e
  SAVES "Pokemon - Edicion Roja (Spain) (SGB Enhanced).sav"
  9441913dd6900ac4a068641f548826a9c97d0a11478a7b37a9139cb6334f0335
  "Pokemon - Edicion Azul (Spain) (SGB Enhanced).sav"
  22f8378c0230d36f63a9d5b93c54a4016a9b01a59a231bef3c6f62b9ca13d806)

# The held-out five (D11), run at closing ("Held-out run") and gate
# tests since: each matched two linked SameBoys on its first run.
gb_sc_link_local(tennis "Tennis (W) [!].gb"
  cdcb6ba23ea2c32a2af47abb267d8bd065a8bc10777b435de6a9be421e5bf919 4500
  83631c334272ade5 c451508348dfeefc held-out)
gb_sc_link_local(f1_race "F-1 Race (World) (Rev 1).gb"
  32ff6a1b3e5a53584dfe9e90ce5311b5afac48c9e0d2c0a3ac81fc39d333a961 6000
  c667f18a0fda3297 6504cc3aa5f39b8e held-out)
gb_sc_link_local(street_fighter_ii
  "Street Fighter II (USA, Europe) (Rev 1) (SGB Enhanced).gb"
  8730c69cb2aa82260ac07257e0e29d61f598de2f8fa3e65da1d694790fa5db16 5000
  74a7417cf59ff0ba 24fbcf383571a260 held-out)
gb_sc_link_local(wario_blast
  "Wario Blast Featuring Bomberman! (USA, Europe) (SGB Enhanced).gb"
  1af2d4b29552fb2cf141955e1d77f8dd99e856b1f04fbff5240d5a1c3c2c41bf 3000
  7db15cabba47a3f8 25b50eacfe451081 held-out)
gb_sc_link_local(faceball_2000 "Faceball 2000 (USA).gb"
  7689773cb3f483aa7bfcef61aa965041b3d11cd88642083992d50c0856dc9ddd 5500
  2dc18af9c8d795b5 13fa250f492f5c11 held-out)

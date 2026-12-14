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
# The gate's comparisons are pending until the core has its bit endpoint
# and the link library its session (D14, steps 2 and 3): the two gb-c
# cores run with nothing plugged in until then, and a pending comparison
# passes only on a reported divergence, as the earlier phases' pending
# ones did (CMakeLists.txt, the oam_bug singles), so a crash or a tool
# error stays red, and so does agreeing the day the cable lands. The
# change that makes one agree removes it from gb_sc_link_pending in the
# same commit. link-slaves agrees already.
#
# link-masters is pending too, against the dossier's first reading of M6:
# on two linked SameBoys the console that ends its byte second reads $FE,
# not $FF, since the other one has just cleared SC bit 7 and a console
# with SC bit 7 clear answers a 0 (GB_serial_get_data_bit(), Core/gb.c:
# 1350-1362); with no cable both read $FF (phase-14.md, "Step 1 as
# built").
#
# The two STOP pairs wake their stopped console with a press of A, given
# in clocks from the handoff.
#
# docboy's two-player pair is compared too, picture by picture from
# power-on over 400 frames, 55 past the frame both screens show ok.png on
# two linked SameBoys; and link-halt with an SGB2 as the first console,
# the slave, and a DMG-B as the second, the gate's fourth criterion. The
# SGB2's boot ROM ends about 230 frames before the DMG-B's, so its slave
# arms and halts, and the master finds it waiting.
#
# Included twice by CMakeLists.txt, as mgb.cmake is: with SameBoy built,
# and with gb_sc_link_missing set when it was not downloaded.
set(gb_sc_link_pairs basic dropped late sb-master sb-slave sc-master
  sc-slave masters slaves halt stop-master stop-slave)
set(gb_sc_link_pending ${gb_sc_link_pairs})
list(REMOVE_ITEM gb_sc_link_pending slaves)
list(TRANSFORM gb_sc_link_pending PREPEND sameboy_link_)
list(APPEND gb_sc_link_pending sameboy_link_halt@sgb2+dmg-b
  sameboy_link_docboy_two_players)
set(gb_sc_link_instructions 20000)
set(gb_sc_link_tests "")
gb_rom_source_status(sgb2-boot-rom gb_sc_link_sgb2_dir gb_sc_link_sgb2_status)
gb_rom_source_status(docboy gb_sc_link_docboy_dir gb_sc_link_docboy_status)

# Registers one comparison: the test's name, whether it must agree (same)
# or report a divergence (diverged), then the link command's arguments.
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
    else()
      set(pass "console [12]: (divergence|frame [0-9]+ differs)")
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

# An SGB2 and a DMG-B (M9, D8).
gb_sc_link_gate(sameboy_link_halt@sgb2+dmg-b
  --model sgb2 --boot-rom "${gb_sc_link_sgb2_dir}/sgb2_boot.bin"
  --synthetic link-halt-1
  --synthetic2 link-halt-2 --model dmg-b --boot-rom "${gb_sc_boot_rom}"
  --max-instructions ${gb_sc_link_instructions})

# docboy's pair, and the tool's own run of it on four SameBoys.
set(gb_sc_link_docboy --boot-rom "${gb_sc_boot_rom}"
  --rom "${gb_sc_link_docboy_dir}/serial/serial_two_players_basic_transfer_master.gb"
  --rom2 "${gb_sc_link_docboy_dir}/serial/serial_two_players_basic_transfer_slave.gb"
  --frames 400)
gb_sc_link_test(sameboy_link_self_docboy_two_players same
  ${gb_sc_link_docboy} --right sameboy)
gb_sc_link_gate(sameboy_link_docboy_two_players ${gb_sc_link_docboy})

set_tests_properties(${gb_sc_link_tests} PROPERTIES
  LABELS "phase14;sameboy-compare;gate")

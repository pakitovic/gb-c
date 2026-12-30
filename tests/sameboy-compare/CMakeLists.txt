# Self-tests of tools/sameboy-compare (docs/ROADMAP.md, phase 1 gate,
# criteria 4 and 5; docs/research/phase-1.md, "D5 refined for gate criteria
# 4 and 5").

set(gb_sc_labels "phase1;sameboy-compare")

# --- Unit tests, no SameBoy: every CI job ----------------------------------------

# The comparator on synthetic traces.
gb_add_test(test_sameboy_compare test_compare.c)
target_link_libraries(test_sameboy_compare PRIVATE gbsc)

# The 15-bit colours of a CGB's frame comparison (docs/research/
# phase-15.md, D10).
gb_add_test(test_sameboy_compare_colour test_colour.c)
target_link_libraries(test_sameboy_compare_colour PRIVATE gbsc)

# The synthetic ROMs' header.
gb_add_test(test_sameboy_compare_rom test_rom.c)
target_link_libraries(test_sameboy_compare_rom PRIVATE gbsc)

# The .sav comparison (docs/research/phase-7.md, D22).
gb_add_test(test_sameboy_compare_battery test_battery.c)
target_link_libraries(test_sameboy_compare_battery PRIVATE gbsc)

# The audio stream comparison (docs/research/phase-8.md, D21).
gb_add_test(test_sameboy_compare_audio test_audio.c)
target_link_libraries(test_sameboy_compare_audio PRIVATE gbsc)

# The PCM written for listening (docs/research/phase-8.md, D21).
gb_add_test(test_sameboy_compare_pcm test_pcm.c)
target_link_libraries(test_sameboy_compare_pcm PRIVATE gbsc)

# gb-c's post-boot state against the committed dumps (docs/research/
# phase-3.md, D6): reads the core's private header for the system counter.
gb_add_test(test_post_boot test_post_boot.c)
target_link_libraries(test_post_boot PRIVATE gbsc)
target_include_directories(test_post_boot PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
target_compile_definitions(test_post_boot PRIVATE
  "GB_POST_BOOT_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"")
set_tests_properties(test_post_boot PROPERTIES LABELS "phase3;core")

# gb-c's own post-boot dump, for a model SameBoy does not have
# (docs/research/phase-12.md, D20). No SameBoy needed.
add_executable(gb-post-boot-dump dump_post_boot.c)
target_link_libraries(gb-post-boot-dump PRIVATE gb::core gbsc bench_common)
target_include_directories(gb-post-boot-dump PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")

# The boot ROM (tests/roms/bootroms.cmake). Its path is passed even when it
# is missing: every test then reports skipped.
gb_rom_source_status(dmg-boot-rom gb_sc_boot_dir gb_sc_boot_status)
set(gb_sc_boot_rom "${gb_sc_boot_dir}/dmg_boot.bin")

# gb-c with the official boot ROM reaches $0100 in the state gb_reset()
# gives without it (docs/research/phase-4.md, M11, D9). No SameBoy needed.
add_executable(test_boot_handoff test_boot_handoff.c)
target_link_libraries(test_boot_handoff PRIVATE gbt gb::core gbsc
  bench_common)
target_include_directories(test_boot_handoff PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
add_test(NAME test_boot_handoff
  COMMAND test_boot_handoff dmg-b "${gb_sc_boot_rom}")
set_tests_properties(test_boot_handoff PROPERTIES
  SKIP_RETURN_CODE 77 LABELS "phase4;core")

# The DMG-0 (docs/research/phase-12.md, D20; ROADMAP, phase 12 gate): its
# post-boot state is gb-c's own, so the same test with dmg0_boot.bin ties
# gb_reset() to the boot ROM, and the committed dump is regenerated from
# it and compared, as SameBoy's are below.
gb_rom_source_status(dmg0-boot-rom gb_sc_dmg0_dir gb_sc_dmg0_status)
set(gb_sc_dmg0_boot_rom "${gb_sc_dmg0_dir}/dmg0_boot.bin")
add_test(NAME test_boot_handoff@dmg-0
  COMMAND test_boot_handoff dmg-0 "${gb_sc_dmg0_boot_rom}")
set_tests_properties(test_boot_handoff@dmg-0 PROPERTIES
  SKIP_RETURN_CODE 77 LABELS "phase12;core")
# The MGB (phase-12.md, M2, D17): mgb_boot.bin hands over SameBoy's
# post-boot state (post-boot-mgb-*.txt, test_post_boot).
gb_rom_source_status(mgb-boot-rom gb_sc_mgb_dir gb_sc_mgb_status)
add_test(NAME test_boot_handoff@mgb
  COMMAND test_boot_handoff mgb "${gb_sc_mgb_dir}/mgb_boot.bin")
set_tests_properties(test_boot_handoff@mgb PROPERTIES
  SKIP_RETURN_CODE 77 LABELS "phase12;core")
# The SGB, on both of its hosts, and the SGB2 (docs/research/phase-13.md,
# D5): each boot ROM hands over SameBoy's post-boot state
# (post-boot-sgb-*.txt, post-boot-sgb2-*.txt, test_post_boot), at one of
# eight times by the header it sends, each of which the test reaches.
foreach(model sgb sgb-pal sgb2)
  string(REPLACE "-pal" "" gb_sc_handoff_boot "${model}")
  gb_rom_source_status(${gb_sc_handoff_boot}-boot-rom gb_sc_handoff_dir
                       gb_sc_handoff_status)
  add_test(NAME test_boot_handoff@${model}
    COMMAND test_boot_handoff ${model}
            "${gb_sc_handoff_dir}/${gb_sc_handoff_boot}_boot.bin")
  set_tests_properties(test_boot_handoff@${model} PROPERTIES
    SKIP_RETURN_CODE 77 LABELS "phase13;core;model-${model}")
endforeach()
string(REPLACE ";" "|" gb_sc_emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")
add_test(NAME gbc_post_boot_dmg0
  COMMAND "${CMAKE_COMMAND}"
          "-DTOOL=$<TARGET_FILE:gb-post-boot-dump>"
          "-DEMULATOR=${gb_sc_emulator}"
          "-DMODEL=dmg-0"
          "-DBOOT_ROM=${gb_sc_dmg0_boot_rom}"
          "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-dmg0.txt"
          "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-dmg0.txt"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
set_tests_properties(gbc_post_boot_dmg0 PROPERTIES
  SKIP_REGULAR_EXPRESSION "skipped" LABELS "phase12;core")

# How SameBoy is fetched, against a local git repository. The git found
# here is passed on: in script mode FindGit misses the Windows install
# that the configure finds (MinGW job).
find_package(Git QUIET)
if(GIT_FOUND)
  add_test(NAME gb_fetch_sameboy_pins_commit
    COMMAND "${CMAKE_COMMAND}"
            "-DGB_SOURCE_DIR=${PROJECT_SOURCE_DIR}"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/gb_fetch_sameboy_test"
            "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/test_gb_fetch_sameboy.cmake")
  set(gb_sc_fetch_test gb_fetch_sameboy_pins_commit)
endif()

set_tests_properties(test_sameboy_compare test_sameboy_compare_rom
  ${gb_sc_fetch_test} PROPERTIES LABELS "${gb_sc_labels}")
set_tests_properties(test_sameboy_compare_battery PROPERTIES
  LABELS "phase7;sameboy-compare")

# --- Tests that run SameBoy: native GCC and Clang jobs ---------------------------

set(gb_sc_tests
  sameboy_vs_sameboy
  sameboy_colours
  sameboy_compare_empty_core
  sameboy_post_boot_dmg_checksum_zero
  sameboy_post_boot_dmg_checksum_nonzero
  sameboy_compare_cpu_instrs
  sameboy_compare_dmg_boot_rom_checksum_zero
  sameboy_compare_dmg_boot_rom_checksum_nonzero
  sameboy_power_on_ram)

# Rung 5's second and third parts (docs/research/phase-4.md, M5): the
# window and the objects, judged frame by frame against SameBoy with the
# synthetic PPU ROMs (tools/sameboy-compare/ppu_rom.h), boot ROM from
# power-on. 1,700 frames cover the boot ROM (about 334) and the sweep of
# WX, or of the objects' X, 0-167 against SCX 0-7 (1,344). Same list as
# ppu_rom.c. The objects-lcdc1-* ROMs are the LCDC.1 object fetch abort
# (phase-4.md, D8) and its early clear (docs/HACKS.md, H1). The
# objects-lcdc2, -lcdc3, -lcdc4 and -lcdc6 ROMs pin where the DMG-B lands
# the fetcher's LCDC bits, 1 clock before the M-cycle as SameBoy's: with
# the DMG-C's landing on the DMG-B they turn red
# (docs/research/phase-12.md, D6).
set(gb_sc_window_roms
  window-sweep-8 window-sweep-9 window-sweep-10 window-sweep-11
  window-lcdc5-1 window-lcdc5-2 window-lcdc5-3 window-lcdc5-4
  window-lcdc5-5 window-lcdc5-6
  window-wx-1 window-wx-2 window-wx-3 window-wx-4
  window-wy-1 window-wy-2 window-wy-3
  window-wx-conflict-1 window-wx-conflict-2
  window-wx0-1 window-wx0-2 window-wx0-3
  palette-bgp-1 palette-bgp-2 palette-bgp-window
  objects-lcdc0-1 objects-lcdc0-2 objects-lcdc0-3 objects-scy objects-tall
  objects-window-1 objects-window-2 objects-window-lcdc5 objects-window-wx
  objects-bgp objects-obp0 objects-obp1
  objects-lcdc1-1 objects-lcdc1-2 objects-lcdc1-3
  objects-lcdc1-e14 objects-lcdc1-e15 objects-lcdc1-e16
  objects-lcdc1-e17 objects-lcdc1-e18 objects-lcdc1-e19 objects-lcdc1-e20
  objects-lcdc1-p21 objects-lcdc1-p22 objects-lcdc1-p23 objects-lcdc1-p24
  objects-lcdc1-p25 objects-lcdc1-p26 objects-lcdc1-p27 objects-lcdc1-p28
  objects-lcdc1-p29 objects-lcdc1-p30
  objects-lcdc2 objects-lcdc3 objects-lcdc4 objects-lcdc6)
set(gb_sc_window_tests "")
foreach(rom IN LISTS gb_sc_window_roms)
  list(APPEND gb_sc_window_tests sameboy_frames_${rom})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_window_tests})

# The clocks since the last frame, counted by SameBoy's stretches
# (docs/research/phase-13.md, D31): icd-lcd-wait-4 turns the LCD off in
# VBlank and on again about ten lines later, one M-cycle sooner each
# round, with line 144's VBlank in the M-cycle of a JR's IDU step
# (tools/sameboy-compare/icd_rom.c). The write that turns the LCD on ends
# a blank frame past 10 lines' clocks, so a count one M-cycle off moves
# every later frame by one. 700 frames cover the boot ROM and the 256
# rounds.
list(APPEND gb_sc_tests sameboy_frames_icd-lcd-wait-4)

# The CPU/IF change (docs/research/phase-4.md): interrupt dispatch against
# STAT and timer requests landing at every clock of its five M-cycles,
# compared with SameBoy instruction by instruction from the $0100 handoff
# (tools/sameboy-compare/dispatch_rom.h). 100,000 instructions run each
# ROM's 256 iterations more than five times.
set(gb_sc_dispatch_roms
  dispatch-vector dispatch-same-source dispatch-pcl-if dispatch-timer)
set(gb_sc_dispatch_tests "")
foreach(rom IN LISTS gb_sc_dispatch_roms)
  list(APPEND gb_sc_dispatch_tests sameboy_compare_${rom})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_dispatch_tests})

# Rung 6 (docs/research/phase-4.md, M10): OAM DMA against the CPU's reads,
# writes, a restart and HALT, swept one M-cycle at a time across the
# transfer and compared with SameBoy instruction by instruction from the
# $0100 handoff (tools/sameboy-compare/dma_rom.h). Each budget covers the
# ROM's whole sweep, every delay of every source, with some margin.
set(gb_sc_dma_roms
  dma-read:200000 dma-write:3300000 dma-restart:1300000 dma-halt:150000
  dma-halt-ime:60000 dma-fetch:60000 dma-bus:1300000)
set(gb_sc_dma_tests "")
foreach(entry IN LISTS gb_sc_dma_roms)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(APPEND gb_sc_dma_tests sameboy_compare_${rom})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_dma_tests})

# Rung 7 (docs/research/phase-4.md, M10): OAM DMA against the PPU, started
# once a frame at a delay swept across a line with objects on it
# (tools/sameboy-compare/dma_ppu_rom.h). The dma-ppu-* ROMs are judged
# frame by frame from power-on: 520 frames cover the boot ROM (about 334)
# and the 128-frame sweep. dma-stat is compared instruction by instruction
# from the $0100 handoff: its setup takes about 60,000 instructions and
# the sweep about 20,000.
set(gb_sc_dma_ppu_roms
  dma-ppu-rom dma-ppu-wram dma-ppu-vram dma-ppu-halt dma-ppu-halt-vram
  dma-ppu-halt-ime)
set(gb_sc_dma_ppu_tests sameboy_compare_dma-stat)
foreach(rom IN LISTS gb_sc_dma_ppu_roms)
  list(APPEND gb_sc_dma_ppu_tests sameboy_frames_${rom})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_dma_ppu_tests})

# Rung 6's 18 Mooneye ROMs (docs/research/phase-4.md, D7) agree with
# SameBoy on every register and CY at every instruction for 1,000,000
# instructions from the $0100 handoff, well past their end.
# add_sp_e_timing runs code copied from VRAM, which gb-c leaves empty
# without the boot ROM (D9), so it starts at $0000: the boot ROM reaches
# $0100 at instruction 2,205,106, and 3,300,000 leave over a million
# after it.
set(gb_sc_mooneye_dma_roms
  oam_dma/basic oam_dma/reg_read oam_dma_start oam_dma_timing
  oam_dma_restart call_timing call_timing2 call_cc_timing call_cc_timing2
  jp_timing jp_cc_timing ld_hl_sp_e_timing push_timing ret_timing
  ret_cc_timing reti_timing rst_timing)
set(gb_sc_mooneye_dma_tests sameboy_compare_mooneye_add_sp_e_timing)
foreach(rom IN LISTS gb_sc_mooneye_dma_roms)
  string(REPLACE "/" "_" name "${rom}")
  list(APPEND gb_sc_mooneye_dma_tests sameboy_compare_mooneye_${name})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_mooneye_dma_tests})

# Phase 7, MBC5 (docs/research/phase-7.md, D18, fourth step): Mooneye's
# largest MBC5 ROM, rom_64Mb (8 MiB, all 9 ROMB bits), and
# oam_dma/sources-GS (MBC5 with RAM as an OAM DMA source) agree with
# SameBoy on every register and CY at every instruction from power-on:
# the boot ROM reaches $0100 at instruction 2,205,106, and 3,300,000 leave
# over a million after it, well past each ROM's end.
set(gb_sc_mbc5_roms emulator-only/mbc5/rom_64Mb acceptance/oam_dma/sources-GS)
set(gb_sc_mbc5_tests "")
foreach(rom IN LISTS gb_sc_mbc5_roms)
  get_filename_component(name "${rom}" NAME)
  list(APPEND gb_sc_mbc5_tests sameboy_compare_mooneye_mbc5_${name})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_mbc5_tests})

# Phase 5 gate, criterion 3 (docs/research/phase-5.md, "ROM test lists"):
# gb-c and SameBoy agree on every register and CY at every instruction on
# Blargg's eight oam_bug singles from the $0100 handoff, 7-timing_effect
# included: there gb-c must follow SameBoy through the overflow of its text
# buffer and the crash that ends it (D8). 10,000,000 instructions run past
# every single's end (Q6).
#
# 1-lcd_sync, 3-non_causes and 6-timing_no_bug already agree: SameBoy's
# corruption reaches no register there. 4-scanline_timing, 5-timing_bug and
# 7-timing_effect agree since the write and IDU triggers (D5, third step),
# 7 up to the JOYP read below. The others were pending until the
# OAM corruption landed (D5, third and fourth steps), as pending ROM tests
# are (tests/roms/pending.cmake), but stricter than WILL_FAIL: a pending
# test passes only on a reported divergence, so a sanitizer abort, a tool
# error or a crash in 7-timing_effect's runaway code stays red, and so does
# "no divergence" the day it agrees. The change that makes one agree
# removes it from gb_sc_oam_bug_pending in the same commit.
set(gb_sc_oam_bug_roms
  1-lcd_sync 2-causes 3-non_causes 4-scanline_timing 5-timing_bug
  6-timing_no_bug 7-timing_effect 8-instr_effect)
#
# The read trigger (D5, fourth step) lets 2-causes and 8-instr_effect
# agree: every single now does, and the list is empty.
set(gb_sc_oam_bug_pending "")
set(gb_sc_oam_bug_tests "")
foreach(rom IN LISTS gb_sc_oam_bug_roms)
  list(APPEND gb_sc_oam_bug_tests sameboy_compare_blargg_oam_bug_${rom})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_oam_bug_tests})

# Phase 5 gate, criterion 4 (docs/research/phase-5.md, D7, D10): the
# synthetic sweep ROMs (tools/sameboy-compare/oam_bug_rom.h) run a read,
# a read with an IDU step and Alleyway's INC BC at every M-cycle of a
# line's mode 2 and its edges, each on 32 OAM patterns, and read OAM back
# through the registers. 350,000 instructions run each ROM's 1,024
# iterations, about 330,000 instructions. Each of SameBoy's DMG-B read
# formulas turns the read ROMs red when it is removed. The two read ROMs
# were pending until the read trigger landed (D5, fourth step), as the
# singles above were; the list is empty. The two edge ROMs access OAM
# below $FEA0, so the sweep's first and last steps also run SameBoy's mode
# 2 edge cases (D11).
set(gb_sc_oam_bug_synthetic_pending "")
set(gb_sc_oam_bug_synthetic_roms oam-bug-read oam-bug-read-inc oam-bug-inc-bc
  oam-bug-read-edge oam-bug-write-edge)
set(gb_sc_oam_bug_synthetic_instructions 350000)
set(gb_sc_oam_bug_synthetic_tests "")
foreach(rom IN LISTS gb_sc_oam_bug_synthetic_roms)
  list(APPEND gb_sc_oam_bug_synthetic_tests sameboy_compare_${rom})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_oam_bug_synthetic_tests})

# Phase 6 gate, criterion 7 (docs/research/phase-6.md, "ROM test lists"):
# gb-c and SameBoy agree on every register and CY at every instruction from
# the $0100 handoff on docboy's STOP and timer tests (tests/roms/docboy.cmake),
# each core fed the test's input script at the same instruction boundaries
# (D7; --input). "<ROM path>|<inputs, joined by commas>".
#
# Each test ends asleep for good, so a comparison ends when both cores stop
# giving entries at the same one ("no divergence in N instructions", N the
# entries both gave; compare.c), never at the 2,000,000 that bound a core
# that keeps running. The timer and joypad tests end in a HALT that nothing
# wakes, about 49,600 entries in on SameBoy; stop_immediate_exit executes
# STOP with A held, which takes the HALT branch with the joypad interrupt
# disabled (source/dmg/cpu/interactive_visual/stop_immediate_exit.asm),
# 1,150 entries in. A core woken by a later input gives one entry more and
# diverges: with a script, gb-c's side waits 600 frames for an entry, as
# SameBoy's waits 10 s.
#
# They were pending until the joypad and STOP landed (D6, second and
# fourth steps), passing only on a reported divergence; STOP (fourth step)
# makes all eight agree, and none is pending.
set(gb_sc_docboy_stop_roms
  "cpu/interactive/stop_joypad0_interrupt0|8192:up:press"
  "cpu/interactive/stop_joypad0_interrupt1|8192:up:press"
  "cpu/interactive/stop_joypad1_interrupt0|0:up:press"
  "cpu/interactive/stop_joypad1_interrupt1|0:up:press"
  "cpu/interactive_visual/stop_immediate_exit|0:a:press,131072:a:release,262144:a:press"
  "timers/interactive/stop_read_tima_round1|65536:a:press"
  "timers/interactive/stop_read_tima_round2|65536:a:press"
  "timers/interactive/stop_tima_falling_edge|65536:a:press")
set(gb_sc_docboy_stop_instructions 2000000)
set(gb_sc_docboy_stop_tests "")
foreach(entry IN LISTS gb_sc_docboy_stop_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  get_filename_component(name "${rom}" NAME)
  list(APPEND gb_sc_docboy_stop_tests sameboy_compare_docboy_${name})
endforeach()
list(APPEND gb_sc_tests ${gb_sc_docboy_stop_tests})
# The joypad's synthetic ROMs (joypad_rom.h).
list(APPEND gb_sc_tests sameboy_compare_joypad-dispatch
  sameboy_compare_joypad-select)
# STOP's synthetic ROMs (stop_rom.h).
list(APPEND gb_sc_tests sameboy_compare_stop-wake
  sameboy_compare_stop-halt-dma sameboy_frames_stop-frames)
# The STAT write edge's synthetic ROM (stat_rom.h; docs/HACKS.md, H2).
list(APPEND gb_sc_tests sameboy_compare_stat-write-edge)

# Phase 7 gate, criterion 6 (docs/research/phase-7.md, D22): the .sav
# gb-c saves after a gate ROM is SameBoy's byte for byte, but for an RTC
# footer's Unix time, which is checked apart; and loaded back, both cores
# read the same (sameboy-compare battery). "<suite>|<ROM>|<frames>": both
# run the boot ROM from power-on, about 334 frames, for long enough to
# reach the ROM's end (measured on SameBoy), then compare the reloaded
# cores for 2,300,000 instructions, past the boot ROM's 2,205,106.
#
# Every gate ROM whose cartridge has a battery and something to save. Five
# leave unused RTC bits in SameBoy's footer, where D21's write mask makes
# gb-c's differ: docboy's mbc3_rtc_write_out_of_range_tick,
# write_read_out_of_range and write_read_out_of_range_unused_bits, and
# CasualPokePlayer's latch-rtc-test and rtc-invalid-banks-test (measured:
# SameBoy's live or latched S, M, H or DH words hold bits outside each
# register's width). They are compared with both footers' RTC words cut to
# each register's width ("|mask", --rtc-width-mask), so their RAM and the
# rest still count. Left out: mbc5_8mb_banks, a battery with no RAM
# and no RTC, which SameBoy saves nothing for (GB_save_battery_size(),
# Core/gb.c:827-844), and docboy's interactive mbc3_rtc_gb_stopped_recover,
# whose wake-up needs an input that battery does not take.
#
# Phase 10 adds each new battery board with the step that lands it
# (docs/research/phase-10.md, D14, D15): zoomten's mbc30 (MBC30, 64 KiB
# of RAM, all eight banks written) from the third step, run past its RAM
# picture at frame 588.
#
# They were pending until the .sav landed (D18, sixth step), passing only
# on a reported difference ("battery differs"), as the oam_bug singles
# were; none is pending now.
#
# One differs by D21 itself, not by unused bits: docboy's
# mbc3_rtc_write_out_of_range_tick writes $7B to S ($0B3B). gb-c keeps
# S's six bits, 59, which rolls to 0 a second later and carries into M;
# SameBoy keeps 123 and counts on through 255 with no carry. Six seconds
# on, at the save, S is 5 in gb-c and $81 in SameBoy, $01 cut to six bits
# (measured). It is registered expecting that difference at the footer's
# first byte, so any other turns it red (maintainer's decision D21,
# docs/research/phase-7.md). An expected difference is set per test as
# gb_sc_battery_expect_<test>.
set(gb_sc_battery_expect_sameboy_battery_docboy_mbc3_rtc_write_out_of_range_tick
  "^battery differs at byte 32768 of 32816: SameBoy [$]01, gb-c [$]05")

# Phase 10 (docs/research/phase-10.md, D13, D14, D18): docboy's HuC3 ROMs,
# whose .sav ends in SameBoy's 17-byte footer. Six of eight differ by D18
# itself, the microcontroller as Pan Docs and docboy's where SameBoy has
# none (M6), and are registered expecting their first difference
# (measured):
# - command_10, command_3x and scratchpad write nibbles $00-$02 with $3x:
#   SameBoy's index 0-2 are the live minutes (memory.c:1044-1048), so its
#   footer's minutes are $21; in gb-c they land in the memory, and only
#   $61 copies them to the clock, whose minutes stay 0. command_4x the
#   same at the minutes' high byte, $0B. These four run with "|mask",
#   which clears both footers' minutes and days (battery.h), so the rest
#   of the
#   .sav, days and alarm included, still has to match.
# - All six save the same .sav otherwise, and reloaded they diverge where
#   they read $C: gb-c gives $80 | command << 4 | result (docboy) and
#   SameBoy the result alone, or 1 after $62 (memory.c:363-366). The ROMs
#   mask the low nibble next (AND $0F), as games do.
# huc3_tick is left out: it waits a minute, which SameBoy's accurate clock
# never counts (M6) and gb-c's does (D19).
set(gb_sc_battery_expect_sameboy_battery_docboy_huc3_command_10
  "gb-c, entry 2205299:\n  2205299: A:91 [^\n]*PC:0CD0")
set(gb_sc_battery_expect_sameboy_battery_docboy_huc3_command_3x
  "gb-c, entry 2205221:\n  2205221: A:91 [^\n]*PC:0C2E")
set(gb_sc_battery_expect_sameboy_battery_docboy_huc3_scratchpad
  "gb-c, entry 2205299:\n  2205299: A:91 [^\n]*PC:0CD0")
set(gb_sc_battery_expect_sameboy_battery_docboy_huc3_command_4x
  "gb-c, entry 2205181:\n  2205181: A:9B [^\n]*PC:0BD0")
set(gb_sc_battery_expect_sameboy_battery_docboy_huc3_command_5x
  "gb-c, entry 2205181:\n  2205181: A:9C [^\n]*PC:0BD0")
set(gb_sc_battery_expect_sameboy_battery_docboy_huc3_command_62
  "gb-c, entry 2205122:\n  2205122: A:E1 [^\n]*PC:0B4A")
set(gb_sc_battery_roms
  "mooneye|emulator-only/mbc2/bits_ramg|800"
  "mooneye|emulator-only/mbc2/bits_romb|600"
  "mooneye|emulator-only/mbc2/bits_unused|600"
  "mooneye|emulator-only/mbc2/ram|400"
  "mooneye|acceptance/oam_dma/sources-GS|400"
  "gbmicrotest|mbc1_rom_banks|400"
  "gbmicrotest|mbc1_ram_banks|400"
  "docboy|mbc1/mbc1_1mb_rom_bank_mapping_20|400"
  "docboy|mbc1/mbc1_1mb_rom_bank_mapping_20_bank_mode|400"
  "docboy|mbc1/mbc1_1mb_rom_bank_mapping_21|400"
  "docboy|mbc1/mbc1_1mb_rom_bank_mapping_21_bank_mode|400"
  "docboy|mbc1/mbc1_1mb_rom_bank_mapping_21_lower_selector_only|400"
  "docboy|mbc1/mbc1_32kb_rom_bank_mapping_00|400"
  "docboy|mbc1/mbc1_32kb_rom_bank_mapping_10|400"
  "docboy|mbc1/mbc1_32kb_rom_bank_mapping_e1|400"
  "docboy|mbc1/mbc1_initial_ram|400"
  "docboy|mbc1/mbc1_ram_banks|400"
  "docboy|mbc1/mbc1_ram_banks_bank_mode|400"
  "docboy|mbc1/mbc1_write_ram_while_disabled|400"
  "docboy|mbc3/mbc3_rtc_initial_values|700"
  "docboy|mbc3/mbc3_rtc_latch_0_to_1|700"
  "docboy|mbc3/mbc3_rtc_latch_0_to_2|700"
  "docboy|mbc3/mbc3_rtc_latch_0_to_3|700"
  "docboy|mbc3/mbc3_rtc_latch_1_to_0|700"
  "docboy|mbc3/mbc3_rtc_latch_1_to_1|700"
  "docboy|mbc3/mbc3_rtc_latch_4_to_3|700"
  "docboy|mbc3/mbc3_rtc_reset_on_write_minutes_multiple|700"
  "docboy|mbc3/mbc3_rtc_reset_on_write_seconds_multiple|700"
  "docboy|mbc3/mbc3_rtc_reset_on_write_seconds_round1|700"
  "docboy|mbc3/mbc3_rtc_reset_on_write_seconds_round2|700"
  "docboy|mbc3/mbc3_rtc_stopped|700"
  "docboy|mbc3/mbc3_rtc_stopped_recover|700"
  "docboy|mbc3/mbc3_rtc_unmap_tick_then_map|700"
  "docboy|mbc3/mbc3_rtc_write_latch_read|700"
  "docboy|mbc3/mbc3_rtc_write_latch_read_without_reload|700"
  "docboy|mbc3/mbc3_without_rtc_tick|700"
  "docboy|mbc3/mbc3_rtc_write_out_of_range_tick|700|mask"
  "docboy|mbc3/mbc3_rtc_write_read_out_of_range|700|mask"
  "docboy|mbc3/mbc3_rtc_write_read_out_of_range_unused_bits|700|mask"
  "shootout|cpp/ramg-mbc3-test|400"
  "shootout|cpp/latch-rtc-test|400|mask"
  "shootout|cpp/rtc-invalid-banks-test|400|mask"
  "zoomten|mbc30|600"
  "docboy|huc3/huc3_command_10|700|mask"
  "docboy|huc3/huc3_command_3x|700|mask"
  "docboy|huc3/huc3_command_4x|700|mask"
  "docboy|huc3/huc3_command_5x|700"
  "docboy|huc3/huc3_command_62|700"
  "docboy|huc3/huc3_ram_ro|700"
  "docboy|huc3/huc3_ram_rw|700"
  "docboy|huc3/huc3_scratchpad|700|mask")
set(gb_sc_battery_instructions 2300000)
set(gb_sc_battery_tests "")
foreach(entry IN LISTS gb_sc_battery_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 suite)
  list(GET entry 1 rom)
  get_filename_component(name "${rom}" NAME)
  list(APPEND gb_sc_battery_tests sameboy_battery_${suite}_${name})
endforeach()
set(gb_sc_battery_pending "")
# SameBoy's accurate HuC3 clock counts a minute every emulated second when
# the host second it starts from is 59 (sameboy_side.c,
# huc3_clock_at_minute()); CI run 48700548593 met it by chance. This copy
# of huc3_ram_ro takes second 59 on every run (--host-second), so it turns
# red if SameBoy's clock is no longer started at its minute.
list(APPEND gb_sc_battery_tests sameboy_battery_docboy_huc3_ram_ro_second_59)
list(APPEND gb_sc_tests ${gb_sc_battery_tests})

# Phase 8 gate (docs/research/phase-8.md, D21): gb-c and SameBoy report the
# same mixer changes (each channel's level, NR50, NR51 and the DAC mask,
# at the same clock) on Blargg's twelve dmg_sound singles, from power-on
# through the boot ROM, up to the frame where SameBoy ea667ad7
# (GB_MODEL_DMG_B) writes the single's result, rounded up to 50.
#
# Every one is pending until the APU lands, as the oam_bug singles were
# (above): it passes only on a reported difference ("audio differs"), so
# a tool error or a crash stays red, and so does "no difference" the day
# it agrees. The change that makes one agree removes it from
# gb_sc_audio_pending in the same commit. The pulse channels and their
# envelope (D22, fourth step) make 03 and 08 agree, CH1's sweep (fifth
# step) 04 to 07, and CH3 (sixth step) 01 and 09 to 12 (01 and 11 differed
# at the sweep before it landed, then at CH3's first level), and CH4
# (seventh step) 02, the last.
set(gb_sc_audio_roms
  "01-registers|400" "02-len ctr|900" "03-trigger|1350" "04-sweep|450"
  "05-sweep details|450" "06-overflow on trigger|400"
  "07-len sweep period sync|400" "08-len ctr during power|450"
  "09-wave read while on|400" "10-wave trigger while on|600"
  "11-regs after power|400" "12-wave write while on|600")
set(gb_sc_audio_tests "")
foreach(entry IN LISTS gb_sc_audio_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  list(APPEND gb_sc_audio_tests sameboy_audio_blargg_dmg_sound_${number})
endforeach()
set(gb_sc_audio_pending ${gb_sc_audio_tests})
list(REMOVE_ITEM gb_sc_audio_pending sameboy_audio_blargg_dmg_sound_03
  sameboy_audio_blargg_dmg_sound_04 sameboy_audio_blargg_dmg_sound_05
  sameboy_audio_blargg_dmg_sound_06 sameboy_audio_blargg_dmg_sound_07
  sameboy_audio_blargg_dmg_sound_08 sameboy_audio_blargg_dmg_sound_01
  sameboy_audio_blargg_dmg_sound_09 sameboy_audio_blargg_dmg_sound_10
  sameboy_audio_blargg_dmg_sound_11 sameboy_audio_blargg_dmg_sound_12
  sameboy_audio_blargg_dmg_sound_02)
# The pulse channels' synthetic ROM (apu_rom.h; D16, D22 fourth step): the
# DMG NRx2 writes at armed, unarmed and locked envelopes, and NRx1, NRx3
# and NRx4 writes and retriggers at every M-cycle of a duty step. It
# writes its last register before frame 732 (391 frames from $0100).
list(APPEND gb_sc_audio_tests sameboy_audio_apu-pulse)
# CH3's synthetic ROM (apu_rom.h; D16, D22 sixth step): a retrigger, a
# wave RAM read and write, NR30 off and on, and, after the length ran out,
# an NR33 write and a retrigger, each at every M-cycle of 24 after a
# trigger, for reads every 1, 2 and 7 APU cycles.
list(APPEND gb_sc_audio_tests sameboy_audio_apu-wave)
# CH4's synthetic ROM (apu_rom.h; D16, D22 seventh step): NR43 and NR42
# written at every M-cycle of 16 (8 for NR42) after a trigger, for pairs
# of values, so the DMG NR43 write glitches and NRx2 zombie writes meet
# every phase of CH4's counter; retriggers at every M-cycle of 24 and
# 0-7 after a trigger, from both alignments (the delayed start), with the
# DAC on and off. It writes its last register before frame 380.
list(APPEND gb_sc_audio_tests sameboy_audio_apu-noise)
# The mix's synthetic ROM (apu_rom.h; D13, D22 eighth step): NR51 and NR50
# written with every value while the four channels play, each DAC off and
# on, and power off and on with NR50 and NR51 written while off: about
# 30,000 M-cycles after the boot ROM's 334 frames.
list(APPEND gb_sc_audio_tests sameboy_audio_apu-mix)
# STOP with two channels playing (apu_rom.h; D22 tenth step, open
# question 5): entered with IME clear, the APU and DIV stand 4 clocks more
# after the wake-up, and SameBoy's sample count with them, which the tool
# makes up for (sameboy_side.c, on_sample()); then with IME set. Each STOP
# ends with a press, given in clocks from the handoff.
list(APPEND gb_sc_audio_tests sameboy_audio_apu-stop)
list(APPEND gb_sc_tests ${gb_sc_audio_tests})

if(NOT GB_SAMEBOY_STATUS STREQUAL "OK")
  # Disabled by GB_SAMEBOY_COMPARE (MSVC, MinGW, cross builds, and the CI
  # presets other than asan-ubsan): not even listed. Enabled but not downloaded: listed and skipped.
  if(GB_SAMEBOY_STATUS STREQUAL "MISSING")
    foreach(test IN LISTS gb_sc_tests)
      add_test(NAME ${test} COMMAND "${CMAKE_COMMAND}" -E echo
               "skipped: SameBoy ${GB_SAMEBOY_COMMIT} was not downloaded")
      set_tests_properties(${test} PROPERTIES
        LABELS "${gb_sc_labels}" SKIP_REGULAR_EXPRESSION "skipped")
    endforeach()
    set(gb_sc_mgb_missing ON)
    include("${CMAKE_CURRENT_SOURCE_DIR}/mgb.cmake")
    set(gb_sc_sgb_missing ON)
    include("${CMAKE_CURRENT_SOURCE_DIR}/sgb.cmake")
    set(gb_sc_link_missing ON)
    include("${CMAKE_CURRENT_SOURCE_DIR}/link.cmake")
    set(gb_sc_cgb_missing ON)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cgb.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/agb.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/vibe-gb-tests.cmake")
  endif()
  return()
endif()

# Two SameBoy instances, one with a register altered at instruction N.
add_executable(test_sameboy_vs_sameboy test_sameboy_vs_sameboy.c)
set_target_properties(test_sameboy_vs_sameboy PROPERTIES
  C_STANDARD 11 C_EXTENSIONS ON)
target_link_libraries(test_sameboy_vs_sameboy PRIVATE gbt gbsc_sameboy)
add_test(NAME sameboy_vs_sameboy
  COMMAND test_sameboy_vs_sameboy "${gb_sc_boot_rom}")

# SameBoy's CGB picture read back as 15-bit colours, and a DMG model's
# refused (docs/research/phase-15.md, D10; tools/sameboy-compare/colour.h).
gb_rom_source_status(cgbe-boot-rom gb_sc_cgbe_dir gb_sc_cgbe_status)
add_executable(test_sameboy_colours test_sameboy_colours.c)
set_target_properties(test_sameboy_colours PROPERTIES
  C_STANDARD 11 C_EXTENSIONS ON)
target_link_libraries(test_sameboy_colours PRIVATE gbt gbsc_sameboy)
add_test(NAME sameboy_colours
  COMMAND test_sameboy_colours "${gb_sc_cgbe_dir}/cgbE_boot.bin"
          "${gb_sc_boot_rom}")

# SameBoy against gb-c's empty core: it never fetches an opcode, so the
# comparison stops at the first entry, not in a hang.
add_test(NAME sameboy_compare_empty_core
  COMMAND sameboy-compare-empty-core compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic checksum-zero)
set_tests_properties(sameboy_compare_empty_core PROPERTIES
  PASS_REGULAR_EXPRESSION "divergence at entry 0: missing")

# The committed post-boot dumps, regenerated and compared.
foreach(kind zero nonzero)
  set(test sameboy_post_boot_dmg_checksum_${kind})
  add_test(NAME ${test}
    COMMAND "${CMAKE_COMMAND}"
            "-DTOOL=$<TARGET_FILE:sameboy-compare>"
            "-DBOOT_ROM=${gb_sc_boot_rom}"
            "-DKIND=checksum-${kind}"
            "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-dmg-checksum-${kind}.txt"
            "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-dmg-checksum-${kind}.txt"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
  set_tests_properties(${test} PROPERTIES SKIP_REGULAR_EXPRESSION "skipped")
endforeach()

# Phase 4 gate, criterion 3, moved from phase 3 (docs/research/phase-3.md,
# D9): gb-c and SameBoy agree on every register and CY on the whole of
# Blargg's combined cpu_instrs from the $0100 handoff. Phase 3 stopped at
# the first read of LY, where gb-c had no PPU; the PPU of rungs 1-4 drives
# LY as SameBoy does, and cpu_instrs ends well inside the budget. A missing
# ROM archive exits 77 (skipped).
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
add_test(NAME sameboy_compare_cpu_instrs
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
          --max-instructions 100000000)
set_tests_properties(sameboy_compare_cpu_instrs PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 100000000 instructions")
# Phase 4 gate, criterion 2 (docs/research/phase-4.md, M11): gb-c runs the
# official DMG boot ROM from power-on and agrees with SameBoy on every
# register and CY at every instruction from $0000. The boot ROM reaches
# $0100 at instruction 2,205,106 (CY 23,440,328); 2,300,000 instructions
# also cover the handoff and the synthetic ROM's first steps.
foreach(kind zero nonzero)
  set(test sameboy_compare_dmg_boot_rom_checksum_${kind})
  add_test(NAME ${test}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --synthetic checksum-${kind} --from 0000
            --max-instructions 2300000)
  set_tests_properties(${test} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no divergence in 2300000 instructions"
    SKIP_RETURN_CODE 77)
endforeach()

foreach(rom IN LISTS gb_sc_window_roms)
  add_test(NAME sameboy_frames_${rom}
    COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
            --synthetic ${rom} --frames 1700)
endforeach()
set_tests_properties(${gb_sc_window_tests} PROPERTIES
  PASS_REGULAR_EXPRESSION "^no difference in 1700 frames"
  SKIP_RETURN_CODE 77)
add_test(NAME sameboy_frames_icd-lcd-wait-4
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --synthetic icd-lcd-wait-4 --frames 700)
set_tests_properties(sameboy_frames_icd-lcd-wait-4 PROPERTIES
  PASS_REGULAR_EXPRESSION "^no difference in 700 frames"
  SKIP_RETURN_CODE 77)
# Known differences from SameBoy (docs/research/phase-12.md, D25): on
# gb-c's DMG-B clearing LCDC.5 reaches the PPU with LCDC's first step, a
# clock before SameBoy's, as a DMG-B photograph shows (Mealybug
# m3_lcdc_win_en_change_multiple_wx_dmg_b.png). The ROMs that clear it in
# mode 3 leave the window a pixel earlier than SameBoy draws; each is
# pinned to the frame and line where it first differs, so any other
# change still turns it red. window-lcdc5-6, which clears it after the
# line's last pixel, still shows no difference.
foreach(entry
    window-lcdc5-1:339:16 window-lcdc5-2:339:16 window-lcdc5-3:435:32
    window-lcdc5-4:435:32 window-lcdc5-5:439:16 objects-window-lcdc5:383:9)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frame)
  list(GET entry 2 line)
  set_tests_properties(sameboy_frames_${rom} PROPERTIES
    PASS_REGULAR_EXPRESSION "^frame ${frame} differs\n +${line} SameBoy ")
endforeach()
# A known difference from SameBoy (docs/research/phase-12.md, D19): the
# first pixel of a line, where gb-c's DMG-B follows a DMG-B photograph
# and SameBoy does not. objects-tall writes LCDC.0 between pixel 0's dot
# and the next one, so its column 0 shows the AND of the two shades, light
# where SameBoy keeps the first dot's dark one. Two tests hold it: the
# first is pinned to the frame and line where it first differs and to
# both shades there, and stops at that frame, as the tool does; the second
# compares all 1,700 frames but for column 0, so the rest of the picture
# still agrees with SameBoy in every frame (review of PR #177, B1).
set_tests_properties(sameboy_frames_objects-tall PROPERTIES
  PASS_REGULAR_EXPRESSION
    "^frame 1009 differs\n 18 SameBoy 2[^\n]*\n +gb-c +0 ")
add_test(NAME sameboy_frames_objects-tall_but-column-0
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --synthetic objects-tall --frames 1700 --skip-columns 1)
set_tests_properties(sameboy_frames_objects-tall_but-column-0 PROPERTIES
  PASS_REGULAR_EXPRESSION "^no difference in 1700 frames"
  SKIP_RETURN_CODE 77)
list(APPEND gb_sc_window_tests sameboy_frames_objects-tall_but-column-0)
list(APPEND gb_sc_tests sameboy_frames_objects-tall_but-column-0)

foreach(rom IN LISTS gb_sc_dispatch_roms)
  add_test(NAME sameboy_compare_${rom}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --synthetic ${rom} --max-instructions 100000)
endforeach()
set_tests_properties(${gb_sc_dispatch_tests} PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 100000 instructions"
  SKIP_RETURN_CODE 77)

foreach(entry IN LISTS gb_sc_dma_roms)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 budget)
  add_test(NAME sameboy_compare_${rom}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --synthetic ${rom} --max-instructions ${budget})
  set_tests_properties(sameboy_compare_${rom} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no divergence in ${budget} instructions"
    SKIP_RETURN_CODE 77)
endforeach()

foreach(rom IN LISTS gb_sc_dma_ppu_roms)
  add_test(NAME sameboy_frames_${rom}
    COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
            --synthetic ${rom} --frames 520)
  set_tests_properties(sameboy_frames_${rom} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no difference in 520 frames"
    SKIP_RETURN_CODE 77)
endforeach()
# The joypad interrupt (docs/research/phase-6.md, M2, M4, D2): presses from
# the script reach the lines at the same boundary on both cores, and the
# same presses and JOYP selection write ask for the interrupt, looked at
# past the filter gb-c has and SameBoy has not (D16;
# tools/sameboy-compare/joypad_rom.c).
# The ROM ends in a loop, so the comparison reaches its bound.
add_test(NAME sameboy_compare_joypad-dispatch
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic joypad-dispatch --max-instructions 3000
          --input ld-b-b:a:press --input ld-c-c:a:release
          --input 2000:down:press --input 3000:down:release
          --input 4000:start:press)
set_tests_properties(sameboy_compare_joypad-dispatch PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 3000 instructions"
  SKIP_RETURN_CODE 77)
# The selection switch delay (docs/research/phase-6.md, M3, D1): with A and
# Left held, every JOYP selection change, nine chained ones and four with
# a button changed inside the delay, is read at every M-cycle after the
# write (tools/sameboy-compare/joypad_rom.c), so when the rows switch and
# what JOYP reads meanwhile are compared with SameBoy's delay. The ROM
# ends in a loop.
add_test(NAME sameboy_compare_joypad-select
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic joypad-select --max-instructions 3000
          --input ld-b-b:a:press --input ld-b-b:left:press
          --input ld-b-b:start:press --input ld-b-b:start:release
          --input ld-b-b:left:release --input ld-b-b:left:press)
set_tests_properties(sameboy_compare_joypad-select PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 3000 instructions"
  SKIP_RETURN_CODE 77)

# STOP (docs/research/phase-6.md, M5-M7, D4, D5, D9, D11; the PR #83
# review): stop-wake reads LY, STAT, DIV, TIMA, IF and JOYP right after
# three wakes from STOP mode with the LCD on (IME clear, set, and set by
# the EI before STOP), so the PPU frozen in STOP, the DIV reset, its hold
# and the 8 wake clocks are compared; stop-halt-dma reads $FE00 at every
# NOP around the end of an OAM DMA that STOP's HALT branch interrupts, so
# the DMA clocks that branch runs are compared; stop-frames compares the
# frames handed over in STOP with the LCD on, past the boot ROM's 334
# (tools/sameboy-compare/stop_rom.c). The wake from STOP mode's DMA step
# is compared by no ROM: DMA in STOP is left for the held-out run.
add_test(NAME sameboy_compare_stop-wake
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic stop-wake --max-instructions 30000
          --input 20001:a:press --input 60000:a:release
          --input 123457:a:press --input 200000:a:release
          --input 300003:a:press)
add_test(NAME sameboy_compare_stop-halt-dma
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic stop-halt-dma --max-instructions 30000
          --input 0:a:press)
set_tests_properties(sameboy_compare_stop-wake sameboy_compare_stop-halt-dma
  PROPERTIES PASS_REGULAR_EXPRESSION "^no divergence in 30000 instructions"
  SKIP_RETURN_CODE 77)
add_test(NAME sameboy_frames_stop-frames
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --synthetic stop-frames --frames 400)
set_tests_properties(sameboy_frames_stop-frames PROPERTIES
  PASS_REGULAR_EXPRESSION "^no difference in 400 frames"
  SKIP_RETURN_CODE 77)

# Hack H2 (docs/HACKS.md; docs/research/phase-7.md, D26): stat-write-edge
# writes STAT = $40 one M-cycle later on each step across the start of a
# visible line and reads IF after each write, in four passes (stat_rom.c):
# selects $58 and $28 with LYC never matched, $48 and $68 with LYC
# matching the next line. Without H2 gb-c diverges at entry 2,097, with
# the case narrowed to leave out the LYC or mode 1 select too, and at
# 11,265 with it applied whenever mode 0 is selected; 20,000 instructions
# cover the four passes (about 14,100).
add_test(NAME sameboy_compare_stat-write-edge
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic stat-write-edge --max-instructions 20000)
set_tests_properties(sameboy_compare_stat-write-edge PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 20000 instructions"
  LABELS "phase7;sameboy-compare;gate"
  SKIP_RETURN_CODE 77)

# A ROM given with --rom-sha256 is hashed before either core runs, and
# one with another SHA-256 is refused, as gb-romtest refuses it (AGENTS.md,
# rule 10): the local commercial ROMs below are named by their hash. The
# boot ROM stands in for a cartridge with a hash it cannot have.
add_test(NAME sameboy_compare_rom_sha256_mismatch
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_boot_rom}" --frames 1
          --rom-sha256
          0000000000000000000000000000000000000000000000000000000000000000)
set_tests_properties(sameboy_compare_rom_sha256_mismatch PROPERTIES
  PASS_REGULAR_EXPRESSION "refusing to use it" SKIP_RETURN_CODE 77
  LABELS "phase6;sameboy-compare")

# Alleyway frame by frame from power-on, past its OAM corruption at frame
# 3,245 (docs/research/phase-5.md, D10): a local commercial ROM, named by
# its SHA-256 and never downloaded (AGENTS.md, rule 10), so it reports
# skipped without GB_LOCAL_ROMS and is checked on the maintainer's machine
# (phase 6 gate; docs/research/phase-6.md, D13).
if(GB_LOCAL_ROMS STREQUAL "")
  set(gb_sc_alleyway "GB_LOCAL_ROMS-is-not-set/Alleyway (W) [!].gb")
else()
  set(gb_sc_alleyway "${GB_LOCAL_ROMS}/Alleyway (W) [!].gb")
endif()
add_test(NAME sameboy_frames_alleyway
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_alleyway}"
          --rom-sha256
          ed8070e011713527bdc03e2b9cec9f9c4a7e3aaa00e57e8786a186b265da1bb2
          --frames 4000)
set_tests_properties(sameboy_frames_alleyway PROPERTIES
  PASS_REGULAR_EXPRESSION "^no difference in 4000 frames"
  SKIP_RETURN_CODE 77 LABELS "phase6;sameboy-compare;gate;local")

# The three phase 7 commercial ROMs, one per mapper, frame by frame from
# power-on with an input script that plays each one (phase 7 gate;
# docs/research/phase-7.md, D25): F-1 Race (MBC2) into a race, Pokemon
# Gold (MBC3 with RTC) through the clock setting to walking, Pokemon
# Pinball (MBC5 with rumble) with a ball in play. The scripts and their
# plans are in scripts/; each frame count was fixed on the maintainer's
# machine. Local ROMs named by their SHA-256, skipped without
# GB_LOCAL_ROMS (AGENTS.md, rule 10).
function(gb_sc_local_frames name file sha frames script)
  # A sixth argument gives the labels; phase 7's ROMs take the default.
  if(ARGC GREATER 5)
    set(labels "${ARGV5}")
  else()
    set(labels "phase7;sameboy-compare;gate;local")
  endif()
  if(GB_LOCAL_ROMS STREQUAL "")
    set(rom "GB_LOCAL_ROMS-is-not-set/${file}")
  else()
    set(rom "${GB_LOCAL_ROMS}/${file}")
  endif()
  add_test(NAME sameboy_frames_${name}
    COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
            --rom "${rom}" --rom-sha256 ${sha} --frames ${frames}
            --input-file "${CMAKE_CURRENT_SOURCE_DIR}/scripts/${script}")
  set_tests_properties(sameboy_frames_${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no difference in ${frames} frames"
    SKIP_RETURN_CODE 77 LABELS "${labels}")
endfunction()
gb_sc_local_frames(f1_race
  "F-1 Race (World) (Rev 1).gb"
  32ff6a1b3e5a53584dfe9e90ce5311b5afac48c9e0d2c0a3ac81fc39d333a961
  5000 f1-race.txt)
gb_sc_local_frames(pokemon_gold
  "Pokemon - Edicion Oro (Spain) (SGB Enhanced) (GB Compatible).gbc"
  7b78e33a348a0729e38ee0fd778cf49b3e07c35d2175ebc74d8f9be41f41455b
  10000 pokemon-gold.txt)
gb_sc_local_frames(pokemon_pinball
  "Pokemon Pinball (Europe) (En,Fr,De,Es,It) (Rumble Version) (SGB Enhanced) (GB Compatible).gbc"
  6c98bfb838beb284be3665b3bc60db33fdce8fbd60544f6ee203ef0ba06d571e
  6000 pokemon-pinball.txt)

# Phase 10's commercial ROMs, one per board, frame by frame from power-on
# against SameBoy (phase 10 gate; docs/research/phase-10.md, D14): the
# multicarts' menus pick their first game, and every game is played past
# its title by Start and A from 300 frames after the $0100 handoff
# (scripts/menu-start-*.txt), as checked on the frames at closing. Pocket
# Family GB runs under 3,600 frames from power-on (D19). The M161's Mani 4 in 1 is compared with docboy by hand
# (tools/docboy-compare; scripts/m161-*.txt), since SameBoy has none.
set(gb_sc_phase10_local "phase10;sameboy-compare;gate;local")
gb_sc_local_frames(momotarou_collection
  "Momotarou Collection (Japan) (SGB Enhanced).gb"
  db3a45363490b8cb56274f260358c7b8dc0ffc0a41517123d6c5d78c2c54dc38
  6000 menu-start-6000.txt "${gb_sc_phase10_local}")
gb_sc_local_frames(momotarou_collection_2
  "Momotarou Collection 2 (Japan) (SGB Enhanced).gb"
  4316e36310005628ae199d0025373aeeacac9a409a0e3d080b25e62fe9a49904
  6000 menu-start-6000.txt "${gb_sc_phase10_local}")
gb_sc_local_frames(mani_bouken_jima_2
  "Mani 4 in 1 - Takahashi Meijin no Bouken-jima II + GB Genjin + Bomber Boy + Milon no Meikyuu Kumikyoku (China) (Ja).gb"
  5f8bf18d1aa856b587a115799d9135e1efbb4160f62e851d9e0f22be0c5b0ab4
  6000 menu-start-6000.txt "${gb_sc_phase10_local}")
gb_sc_local_frames(pokemon_card_gb
  "Pokemon Card GB (Japan) (SGB Enhanced) (GB Compatible).gbc"
  89eb164c0102792c5f340bc299c215c1a40376b8de7589ef0d86be1e3861cec1
  6000 menu-start-6000.txt "${gb_sc_phase10_local}")
gb_sc_local_frames(pocket_family_gb
  "Pocket Family GB (Japan) (SGB Enhanced).gb"
  2e8cdceaed2f5d911047bda5a8be2620f5bbda94497e12af348a47dc29356140
  3500 menu-start-3500.txt "${gb_sc_phase10_local}")

# Phase 10's held-out ROMs (D20), run at closing with the same script and
# gate tests since the phase closed: four reach play; Daikaijuu Monogatari II
# stops at its name entry, where no script tried wrote a name, on both
# cores alike (docs/research/phase-10.md, "Held-out run").
set(gb_sc_phase10_held_out "phase10;sameboy-compare;gate;local")
gb_sc_local_frames(pocket_bomberman
  "Pocket Bomberman (Japan) (SGB Enhanced).gb"
  6daf2830310346620cf1ed657dfff3f96e5f1e83391cb455a6d041f6e8ecf87b
  6000 menu-start-6000.txt "${gb_sc_phase10_held_out}")
gb_sc_local_frames(daikaijuu_monogatari_2
  "Daikaijuu Monogatari - The Miracle of the Zone II (Japan) (SGB Enhanced) (GB Compatible).gbc"
  9d9af105172d5b72d9c1e7ca09fc56cde33c607d840932b465ae2a5221c2f4a8
  6000 menu-start-6000.txt "${gb_sc_phase10_held_out}")
gb_sc_local_frames(mani_bubble_bobble
  "Mani 4 in 1 - Bubble Bobble + Elevator Action + Chase H.Q. + Sagaia (China) (En).gb"
  28532a14c6bb4652dcbb70dfee1bbbea5620fd3471439ac125c8c41bb1563194
  6000 menu-start-6000.txt "${gb_sc_phase10_held_out}")
gb_sc_local_frames(mani_gambaruger
  "Mani 4 in 1 - Genki Bakuhatsu Gambaruger + Zettai Muteki Raijin-Oh + Zoids Densetsu + Miracle Adventure of Esparks - Ushinawareta Seiseki Perivron (China) (Ja).gb"
  493581d66b9ce1cecb7b98cb88f1b1e6f9bc5ad064eb12fad7e647dc3b6c82a4
  6000 menu-start-6000.txt "${gb_sc_phase10_held_out}")
gb_sc_local_frames(mani_r_type_2
  "Mani 4 in 1 - R-Type II + Saigo no Nindou + Ganso!! Yancha Maru + Shisenshou - Match-Mania (China) (Ja).gb"
  e335408688c130181da0a3ae596abccd37ddc147b011b1c5a9d5eb2fcb221b4c
  6000 menu-start-6000.txt "${gb_sc_phase10_held_out}")

# The .sav of phase 10's battery boards on the commercial ROMs (phase 10
# gate; D13), with no input (battery takes none), for 3,000 frames and
# 2,300,000 instructions reloaded: HuC1, MMM01 and MBC1M save the same
# bytes. Pocket Family GB's footer differs in its days by D18: the game
# writes 1 to nibble 6 of the microcontroller's memory, which is SameBoy's
# live days ($1000, memory.c:1044-1072) and gb-c's memory. Unmasked, that
# is its first difference; it runs with --rtc-width-mask, which clears
# both footers' minutes and days, so its RAM, footer time and alarm are
# compared and the reload runs (review of PR #153, S2). A fifth argument
# passes the mask.
function(gb_sc_local_battery name file sha expect)
  set(mask "")
  if(ARGC GREATER 4)
    set(mask --rtc-width-mask)
  endif()
  if(GB_LOCAL_ROMS STREQUAL "")
    set(rom "GB_LOCAL_ROMS-is-not-set/${file}")
  else()
    set(rom "${GB_LOCAL_ROMS}/${file}")
  endif()
  add_test(NAME sameboy_battery_${name}
    COMMAND sameboy-compare battery --boot-rom "${gb_sc_boot_rom}"
            --rom "${rom}" --rom-sha256 ${sha} --frames 3000
            --max-instructions 2300000 ${mask})
  set_tests_properties(sameboy_battery_${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "${expect}"
    SKIP_RETURN_CODE 77 LABELS "phase10;sameboy-compare;gate;local")
endfunction()
gb_sc_local_battery(momotarou_collection
  "Momotarou Collection (Japan) (SGB Enhanced).gb"
  db3a45363490b8cb56274f260358c7b8dc0ffc0a41517123d6c5d78c2c54dc38
  "^no battery difference after 3000 frames")
gb_sc_local_battery(momotarou_collection_2
  "Momotarou Collection 2 (Japan) (SGB Enhanced).gb"
  4316e36310005628ae199d0025373aeeacac9a409a0e3d080b25e62fe9a49904
  "^no battery difference after 3000 frames")
gb_sc_local_battery(pokemon_card_gb
  "Pokemon Card GB (Japan) (SGB Enhanced) (GB Compatible).gbc"
  89eb164c0102792c5f340bc299c215c1a40376b8de7589ef0d86be1e3861cec1
  "^no battery difference after 3000 frames")
gb_sc_local_battery(pocket_family_gb
  "Pocket Family GB (Japan) (SGB Enhanced).gb"
  2e8cdceaed2f5d911047bda5a8be2620f5bbda94497e12af348a47dc29356140
  "^no battery difference after 3000 frames" mask)

# frames with an input script (docs/research/phase-7.md, D25): Telling LYs
# with its gate script (tests/roms/little-things-gb.cmake), whose picture
# shows where in the frame each press landed, so a core that dropped or
# moved an input shows a differing frame. frames takes clock inputs only:
# SameBoy runs it without the execution callback that sees LD B,B.
add_test(NAME sameboy_frames_tellinglys
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_roms_dir}/little-things-gb/tellinglys.gb"
          --frames 800
          --input 2621440:a:press --input 3932160:a:release
          --input 6553600:b:press --input 7864320:b:release
          --input 9175040:start:press --input 10485760:start:release
          --input 11796480:select:press --input 13107200:select:release
          --input 14417920:left:press --input 15728640:left:release
          --input 17039360:right:press --input 19660800:right:release
          --input 22282240:up:press --input 23592960:up:release
          --input 24903680:down:press --input 26214400:down:release)
set_tests_properties(sameboy_frames_tellinglys PROPERTIES
  PASS_REGULAR_EXPRESSION "^no difference in 800 frames"
  SKIP_RETURN_CODE 77 LABELS "phase7;sameboy-compare")
add_test(NAME sameboy_frames_refuses_opcode_input
  COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
          --synthetic checksum-zero --frames 1 --input ld-b-b:a:press)
set_tests_properties(sameboy_frames_refuses_opcode_input PROPERTIES
  PASS_REGULAR_EXPRESSION "frames takes clock inputs only"
  SKIP_RETURN_CODE 77 LABELS "phase7;sameboy-compare")

add_test(NAME sameboy_compare_dma-stat
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --synthetic dma-stat --max-instructions 100000)
set_tests_properties(sameboy_compare_dma-stat PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 100000 instructions"
  SKIP_RETURN_CODE 77)

set(gb_sc_mooneye_dir "${gb_sc_roms_dir}/mooneye-test-suite/acceptance")
add_test(NAME sameboy_compare_mooneye_add_sp_e_timing
  COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_mooneye_dir}/add_sp_e_timing.gb" --from 0000
          --max-instructions 3300000)
set_tests_properties(sameboy_compare_mooneye_add_sp_e_timing PROPERTIES
  PASS_REGULAR_EXPRESSION "^no divergence in 3300000 instructions")
foreach(rom IN LISTS gb_sc_mooneye_dma_roms)
  string(REPLACE "/" "_" name "${rom}")
  add_test(NAME sameboy_compare_mooneye_${name}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_mooneye_dir}/${rom}.gb"
            --max-instructions 1000000)
  set_tests_properties(sameboy_compare_mooneye_${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no divergence in 1000000 instructions")
endforeach()
set_tests_properties(${gb_sc_mooneye_dma_tests} PROPERTIES
  SKIP_RETURN_CODE 77)
foreach(rom IN LISTS gb_sc_mbc5_roms)
  get_filename_component(name "${rom}" NAME)
  add_test(NAME sameboy_compare_mooneye_mbc5_${name}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_roms_dir}/mooneye-test-suite/${rom}.gb"
            --from 0000 --max-instructions 3300000)
  set_tests_properties(sameboy_compare_mooneye_mbc5_${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no divergence in 3300000 instructions"
    SKIP_RETURN_CODE 77)
endforeach()

foreach(rom IN LISTS gb_sc_oam_bug_roms)
  set(test sameboy_compare_blargg_oam_bug_${rom})
  # 7-timing_effect, once crashed, runs away up through I/O, the APU's
  # included (phase 6 cut it at 6,657,800, before its first NR10 read;
  # docs/research/phase-6.md, D8, amended). Its runaway code also pops
  # the boot ROM's logo from VRAM at entry 6,832,542, which gb-c's
  # post-boot path does not draw (docs/research/phase-4.md, D9), so it
  # runs from power-on with the boot ROM on both cores: the boot ROM
  # takes 2,205,106 entries, and 12,205,200 are 10,000,000 past the
  # handoff, across its POP from disabled cartridge RAM at 9,111,755
  # (the external data bus, docs/research/phase-8.md, step 8).
  set(instructions 10000000)
  set(from 0100)
  if(rom STREQUAL "7-timing_effect")
    set(instructions 12205200)
    set(from 0000)
  endif()
  add_test(NAME ${test}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_roms_dir}/blargg/oam_bug/rom_singles/${rom}.gb"
            --from ${from} --max-instructions ${instructions})
  set_tests_properties(${test} PROPERTIES SKIP_RETURN_CODE 77)
  if(rom IN_LIST gb_sc_oam_bug_pending)
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "divergence at entry [0-9]+:")
  else()
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "^no divergence in ${instructions} instructions")
  endif()
endforeach()

foreach(entry IN LISTS gb_sc_audio_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  set(test sameboy_audio_blargg_dmg_sound_${number})
  add_test(NAME ${test}
    COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_roms_dir}/blargg/dmg_sound/rom_singles/${rom}.gb"
            --frames ${frames})
  set_tests_properties(${test} PROPERTIES SKIP_RETURN_CODE 77)
  if(test IN_LIST gb_sc_audio_pending)
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "^audio differs at change [0-9]+")
  else()
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "^no difference in ${frames} frames")
  endif()
endforeach()

add_test(NAME sameboy_audio_apu-pulse
  COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
          --synthetic apu-pulse --frames 780)
set_tests_properties(sameboy_audio_apu-pulse PROPERTIES
  SKIP_RETURN_CODE 77
  PASS_REGULAR_EXPRESSION "^no difference in 780 frames")
add_test(NAME sameboy_audio_apu-wave
  COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
          --synthetic apu-wave --frames 450)
set_tests_properties(sameboy_audio_apu-wave PROPERTIES
  SKIP_RETURN_CODE 77
  PASS_REGULAR_EXPRESSION "^no difference in 450 frames")
add_test(NAME sameboy_audio_apu-noise
  COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
          --synthetic apu-noise --frames 700)
set_tests_properties(sameboy_audio_apu-noise PROPERTIES
  SKIP_RETURN_CODE 77
  PASS_REGULAR_EXPRESSION "^no difference in 700 frames")
add_test(NAME sameboy_audio_apu-mix
  COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
          --synthetic apu-mix --frames 360)
set_tests_properties(sameboy_audio_apu-mix PROPERTIES
  SKIP_RETURN_CODE 77
  PASS_REGULAR_EXPRESSION "^no difference in 360 frames")
# The four phase 8 commercial ROMs (phase 8 gate; docs/research/
# phase-8.md, D21, D26), the audio streams from power-on, with the
# frames the dossier fixed: Zelda's intro and title tune, Donkey Kong's
# title and attract demos, Metroid II's title tune and intro demo, all
# with no input, and Super Mario Land's world 1-1 with one Start press.
# Local ROMs named by their SHA-256, skipped without GB_LOCAL_ROMS
# (AGENTS.md, rule 10).
function(gb_sc_local_audio name file sha frames)
  if(GB_LOCAL_ROMS STREQUAL "")
    set(rom "GB_LOCAL_ROMS-is-not-set/${file}")
  else()
    set(rom "${GB_LOCAL_ROMS}/${file}")
  endif()
  set(input "")
  if(ARGC GREATER 4)
    set(input --input-file "${CMAKE_CURRENT_SOURCE_DIR}/scripts/${ARGV4}")
  endif()
  add_test(NAME sameboy_audio_${name}
    COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
            --rom "${rom}" --rom-sha256 ${sha} --frames ${frames} ${input})
  set_tests_properties(sameboy_audio_${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no difference in ${frames} frames"
    SKIP_RETURN_CODE 77 LABELS "phase8;sameboy-compare;gate;local")
endfunction()
gb_sc_local_audio(zelda
  "Legend of Zelda, The - Link's Awakening (USA, Europe) (Rev 2).gb"
  ed42628d5cd8c73a6f8c6a8965f19674876a4fa04e616834e26b81b35963ad87
  6500)
gb_sc_local_audio(donkey_kong
  "Donkey Kong (World) (Rev 1) (SGB Enhanced).gb"
  b490c89efe718633b07381def66ce0ed58a5075aabe40c6e644baf2b408a76f4
  4000)
gb_sc_local_audio(metroid_ii
  "Metroid II - Return of Samus (World).gb"
  3080bcc2eb9965de463f5f4e02f0dabbb13b060e1654a18da8b50948c10af4a6
  8000)
gb_sc_local_audio(super_mario_land
  "Super Mario Land (W) (V1.1) [!].gb"
  49fbd2f61f953d5ef28cab73e357e524c3009ad19fcf30f6a9ee0ae273be41dc
  4000 super-mario-land.txt)

add_test(NAME sameboy_audio_apu-stop
  COMMAND sameboy-compare audio --boot-rom "${gb_sc_boot_rom}"
          --synthetic apu-stop --frames 360
          --input 100000:a:press --input 200000:a:release
          --input 400000:a:press --input 500000:a:release)
set_tests_properties(sameboy_audio_apu-stop PROPERTIES
  SKIP_RETURN_CODE 77
  PASS_REGULAR_EXPRESSION "^no difference in 360 frames")

foreach(rom IN LISTS gb_sc_oam_bug_synthetic_roms)
  add_test(NAME sameboy_compare_${rom}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --synthetic ${rom}
            --max-instructions ${gb_sc_oam_bug_synthetic_instructions})
  set_tests_properties(sameboy_compare_${rom} PROPERTIES
    SKIP_RETURN_CODE 77)
  if(rom IN_LIST gb_sc_oam_bug_synthetic_pending)
    set_tests_properties(sameboy_compare_${rom} PROPERTIES
      PASS_REGULAR_EXPRESSION "divergence at entry [0-9]+:")
  else()
    set_tests_properties(sameboy_compare_${rom} PROPERTIES
      PASS_REGULAR_EXPRESSION
      "^no divergence in ${gb_sc_oam_bug_synthetic_instructions} instructions")
  endif()
endforeach()

gb_rom_source_status(docboy gb_sc_docboy_dir gb_sc_docboy_status)
foreach(entry IN LISTS gb_sc_docboy_stop_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 inputs)
  get_filename_component(name "${rom}" NAME)
  set(test sameboy_compare_docboy_${name})
  string(REPLACE "," ";" inputs "${inputs}")
  set(input_args "")
  foreach(input IN LISTS inputs)
    list(APPEND input_args --input ${input})
  endforeach()
  add_test(NAME ${test}
    COMMAND sameboy-compare compare --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_docboy_dir}/${rom}.gb"
            --max-instructions ${gb_sc_docboy_stop_instructions}
            ${input_args})
  set_tests_properties(${test} PROPERTIES SKIP_RETURN_CODE 77
    PASS_REGULAR_EXPRESSION "^no divergence in [0-9]+ instructions")
endforeach()

gb_rom_source_status(gbemu-shootout gb_sc_shootout_dir gb_sc_shootout_status)
gb_rom_source_status(docboy-zoomten gb_sc_zoomten_dir gb_sc_zoomten_status)
foreach(entry IN LISTS gb_sc_battery_roms)
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 suite)
  list(GET entry 1 rom)
  list(GET entry 2 frames)
  list(LENGTH entry fields)
  set(mask "")
  if(fields GREATER 3)
    set(mask --rtc-width-mask)
  endif()
  get_filename_component(name "${rom}" NAME)
  set(test sameboy_battery_${suite}_${name})
  if(suite STREQUAL "mooneye")
    set(dir "${gb_sc_roms_dir}/mooneye-test-suite")
  elseif(suite STREQUAL "gbmicrotest")
    set(dir "${gb_sc_roms_dir}/gbmicrotest")
  elseif(suite STREQUAL "docboy")
    set(dir "${gb_sc_docboy_dir}/mbc")
  elseif(suite STREQUAL "zoomten")
    set(dir "${gb_sc_zoomten_dir}")
  else()
    set(dir "${gb_sc_shootout_dir}")
  endif()
  add_test(NAME ${test}
    COMMAND sameboy-compare battery --boot-rom "${gb_sc_boot_rom}"
            --rom "${dir}/${rom}.gb" --frames ${frames}
            --max-instructions ${gb_sc_battery_instructions} ${mask})
  set_tests_properties(${test} PROPERTIES SKIP_RETURN_CODE 77)
  if(test IN_LIST gb_sc_battery_pending)
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "battery differs")
  elseif(DEFINED gb_sc_battery_expect_${test})
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "${gb_sc_battery_expect_${test}}")
  else()
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "^no battery difference after ${frames} frames")
  endif()
endforeach()
add_test(NAME sameboy_battery_docboy_huc3_ram_ro_second_59
  COMMAND sameboy-compare battery --boot-rom "${gb_sc_boot_rom}"
          --rom "${gb_sc_docboy_dir}/mbc/huc3/huc3_ram_ro.gb" --frames 700
          --max-instructions ${gb_sc_battery_instructions} --host-second 59)
set_tests_properties(sameboy_battery_docboy_huc3_ram_ro_second_59 PROPERTIES
  SKIP_RETURN_CODE 77
  PASS_REGULAR_EXPRESSION "^no battery difference after 700 frames")

# Phase 10's MBC1M and MBC30 gate ROMs frame by frame from power-on
# (docs/research/phase-10.md, D10), so a bank switch that goes wrong in
# the middle of a frame shows, which gb-romtest's final picture or
# registers could miss: Mooneye's multicart_rom_8Mb and mbc3-tester, past
# its stop at frame 700. zoomten's mbc30 is compared by battery above.
foreach(entry
    "mbc1m|mooneye-test-suite/emulator-only/mbc1/multicart_rom_8Mb"
    "mbc30|mbc3-tester/mbc3-tester")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 board)
  list(GET entry 1 rom)
  get_filename_component(name "${rom}" NAME)
  set(test sameboy_frames_${board}_${name})
  add_test(NAME ${test}
    COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_roms_dir}/${rom}.gb" --frames 1200)
  set_tests_properties(${test} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no difference in 1200 frames"
    SKIP_RETURN_CODE 77 LABELS "phase10;sameboy-compare;gate")
endforeach()

# gb-c's power-on WRAM, HRAM and OAM against SameBoy's, both drawn from the
# same seed (docs/research/phase-4.md, D6).
add_executable(test_power_on_ram test_power_on_ram.c)
target_link_libraries(test_power_on_ram PRIVATE gbt gbsc_sameboy gb::core)
target_include_directories(test_power_on_ram PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
add_test(NAME sameboy_power_on_ram
  COMMAND test_power_on_ram "${gb_sc_boot_rom}")

set_tests_properties(sameboy_vs_sameboy sameboy_colours
  sameboy_compare_empty_core
  sameboy_compare_cpu_instrs sameboy_power_on_ram
  PROPERTIES SKIP_RETURN_CODE 77)
set_tests_properties(${gb_sc_tests} PROPERTIES LABELS "${gb_sc_labels}")
set_tests_properties(${gb_sc_audio_tests} PROPERTIES
  LABELS "phase8;sameboy-compare;gate")
set_tests_properties(sameboy_compare_cpu_instrs
  sameboy_compare_dmg_boot_rom_checksum_zero
  sameboy_compare_dmg_boot_rom_checksum_nonzero PROPERTIES
  LABELS "phase4;sameboy-compare;gate")
set_tests_properties(${gb_sc_window_tests} ${gb_sc_dispatch_tests}
  PROPERTIES LABELS "phase4;sameboy-compare")
# Phase 12 gate, DMG-B criterion (docs/research/phase-12.md, D6).
set_tests_properties(sameboy_frames_objects-lcdc2
  sameboy_frames_objects-lcdc3 sameboy_frames_objects-lcdc4
  sameboy_frames_objects-lcdc6
  PROPERTIES LABELS "phase12;sameboy-compare;gate")
set_tests_properties(${gb_sc_dma_tests} ${gb_sc_mooneye_dma_tests}
  PROPERTIES LABELS "phase4;sameboy-compare;rung6")
set_tests_properties(${gb_sc_dma_ppu_tests}
  PROPERTIES LABELS "phase4;sameboy-compare;rung7")
set_tests_properties(${gb_sc_oam_bug_tests} ${gb_sc_oam_bug_synthetic_tests}
  PROPERTIES LABELS "phase5;sameboy-compare;gate")
set_tests_properties(${gb_sc_docboy_stop_tests}
  PROPERTIES LABELS "phase6;sameboy-compare;gate")
set_tests_properties(${gb_sc_battery_tests}
  PROPERTIES LABELS "phase7;sameboy-compare;gate")
set(gb_sc_phase10_battery_tests ${gb_sc_battery_tests})
list(FILTER gb_sc_phase10_battery_tests INCLUDE REGEX "_zoomten_|_huc3_")
set_tests_properties(${gb_sc_phase10_battery_tests}
  PROPERTIES LABELS "phase10;sameboy-compare;gate")
set_tests_properties(${gb_sc_mbc5_tests}
  PROPERTIES LABELS "phase7;sameboy-compare")
set_tests_properties(sameboy_compare_joypad-dispatch
  sameboy_compare_joypad-select sameboy_compare_stop-wake
  sameboy_compare_stop-halt-dma sameboy_frames_stop-frames
  PROPERTIES LABELS "phase6;sameboy-compare")

# Phase 9 gate, third criterion (docs/research/phase-9.md, D16, D21): the
# debug layer switches on dmg-acid2, gb-c's background and window hidden
# together against SameBoy's background switch, which takes in the
# window, and the objects against its object switch, each from power-on.
# 450 frames cover the boot ROM (about 334) and dmg-acid2's 90-frame
# budget (tests/roms/acid.cmake). Each turns red if its switch does
# nothing in gb-c (the boot ROM's logo at frame 57, the face's objects at
# 344), and the background one if gb-c's window stays shown (frame 344).
# A missing ROM archive exits 77.
set(gb_sc_layer_tests "")
foreach(layers IN ITEMS background objects background,objects)
  string(REPLACE "," "-" name "${layers}")
  set(test sameboy_frames_dmg-acid2_hide-${name})
  add_test(NAME ${test}
    COMMAND sameboy-compare frames --boot-rom "${gb_sc_boot_rom}"
            --rom "${gb_sc_roms_dir}/dmg-acid2/dmg-acid2.gb"
            --frames 450 --hide-layers ${layers})
  set_tests_properties(${test} PROPERTIES
    PASS_REGULAR_EXPRESSION "^no difference in 450 frames"
    SKIP_RETURN_CODE 77 LABELS "phase9;sameboy-compare;gate")
  list(APPEND gb_sc_layer_tests ${test})
endforeach()

# The comparisons that need a last-resort hack (docs/HACKS.md; AGENTS.md,
# anti-hack rule 8) carry the label needs-hack. Built without GB_HACKS,
# each must report the first difference measured without its hack, as a
# pending comparison does: stricter than WILL_FAIL, so a crash, a tool
# error or a difference elsewhere stays red, and so does agreeing the day
# a mechanism explains the case. objects-lcdc1-1 passes without H1. The
# frames were measured on 2026-12-11 (main at b4e8586); F-1 Race's is
# docs/HACKS.md's, H2.
set(gb_sc_hack_frames
  objects-lcdc1-2:346 objects-lcdc1-3:394 objects-lcdc1-e14:505
  objects-lcdc1-e15:338 objects-lcdc1-e16:338 objects-lcdc1-e17:345
  objects-lcdc1-e18:345 objects-lcdc1-e19:338 objects-lcdc1-e20:338
  objects-lcdc1-p21:338 objects-lcdc1-p22:338 objects-lcdc1-p23:338
  objects-lcdc1-p24:338 objects-lcdc1-p25:338 objects-lcdc1-p26:338
  objects-lcdc1-p27:338 objects-lcdc1-p28:338 objects-lcdc1-p29:338
  objects-lcdc1-p30:341
  f1_race:914)
foreach(entry IN LISTS gb_sc_hack_frames)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frame)
  set_property(TEST sameboy_frames_${rom} APPEND PROPERTY LABELS needs-hack)
  if(NOT GB_HACKS)
    set_tests_properties(sameboy_frames_${rom} PROPERTIES
      PASS_REGULAR_EXPRESSION "^frame ${frame} differs")
  endif()
endforeach()
set_property(TEST sameboy_compare_stat-write-edge APPEND PROPERTY
  LABELS needs-hack)
if(NOT GB_HACKS)
  set_tests_properties(sameboy_compare_stat-write-edge PROPERTIES
    PASS_REGULAR_EXPRESSION "^divergence at entry 2097:")
endif()

# Phase 12: the MGB against SameBoy's GB_MODEL_MGB (mgb.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/mgb.cmake")

# Phase 13: the SGB and the SGB2 against SameBoy's (sgb.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/sgb.cmake")

# Phase 14: two consoles and a cable against two linked SameBoys
# (link.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/link.cmake")

# Phase 15: the CGB-E against SameBoy's (cgb.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/cgb.cmake")

# Phase 16: the AGB-A against SameBoy's (agb.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/agb.cmake")

# vibe-gb-tests against the CGB-B's, C's and D's and the AGB-A's
# (vibe-gb-tests.cmake).
include("${CMAKE_CURRENT_SOURCE_DIR}/vibe-gb-tests.cmake")

# The comparisons on Blargg's cpu_instrs are the longest by far: up to six
# minutes under asan-ubsan on CI, where few others take two. CTest starts
# tests in the order they are registered, so on a later model one started
# among a job's last and ran on alone, with three of the four slots idle:
# five minutes of the job that was cut at 60 (.github/workflows/ci.yml,
# "By 2026-12-22"). Of the tests a parallel run holds, CTest starts those
# with a higher COST first; the others keep their order.
set(gb_sc_long_tests 0)
get_property(gb_sc_registered DIRECTORY PROPERTY TESTS)
foreach(test IN LISTS gb_sc_registered)
  if(test MATCHES "^sameboy_compare_cpu_instrs(@|$)")
    set_tests_properties(${test} PROPERTIES COST 1000)
    math(EXPR gb_sc_long_tests "${gb_sc_long_tests} + 1")
  endif()
endforeach()
if(gb_sc_long_tests EQUAL 0)
  message(FATAL_ERROR "no comparison on cpu_instrs to start first")
endif()

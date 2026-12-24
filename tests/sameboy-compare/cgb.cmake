# Phase 15: the CGB-E against SameBoy's GB_MODEL_CGB_E.
#
# docs/research/phase-15.md, D9, D10, D17 and "Test lists": both cores run
# as the model (--model cgb-e) with cgbE_boot.bin, the boot ROM the CGB-E
# has of its own (tests/roms/bootroms.cmake). What this list holds is the
# part of the gate the bench of earlier phases already judges:
#
#   - the boot ROM from $0000 with a DMG cartridge, with a zero and a
#     non-zero header checksum, as phases 4, 12 and 13 did for theirs, and
#     with a CGB cartridge, and the handoff's DIV after each kind of
#     licensee comparison (fifth step);
#   - Blargg's cpu_instrs from the $0100 handoff;
#   - the picture, compared as 15-bit colours (D10;
#     tools/sameboy-compare/colour.h), on cgb-acid2, and in compatibility
#     mode on dmg-acid2 and the window ROM that writes nothing mid-line
#     (fifth step);
#   - the power-on RAM and the two post-boot dumps (third step).
#
# The rest of the gate comes with the step that builds its mechanism (D17):
# the synthetic sweeps of each register with theirs.
#
# Every one was pending while the core refused the model
# (tests/roms/models.cmake, GB_ROM_PENDING_MODELS), passing only on the
# tool's report of that refusal (GB_MODEL_REFUSED). The third step landed
# the model and gave each test left in gb_sc_cgb_pending the first
# difference it must report (below). The instruction and frame counts are
# the DMG-B's budgets. A missing ROM or boot ROM exits 77 (skipped).
#
# Included twice by CMakeLists.txt: with SameBoy built, and with
# gb_sc_cgb_missing set when it was not downloaded, where every test is
# listed and skipped as the DMG-B's are.
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
set(gb_sc_cgb_tests "")

# Registers one comparison on a CGB model: the model, the test's name,
# the output that passes it, then the command and its arguments.
function(gb_sc_cgb_test model name pass)
  if(gb_sc_cgb_missing)
    add_test(NAME ${name}@${model} COMMAND "${CMAKE_COMMAND}" -E echo
             "skipped: SameBoy ${GB_SAMEBOY_COMMIT} was not downloaded")
    set_tests_properties(${name}@${model} PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  else()
    add_test(NAME ${name}@${model} COMMAND ${ARGN})
    set_tests_properties(${name}@${model} PROPERTIES
      PASS_REGULAR_EXPRESSION "${pass}" SKIP_RETURN_CODE 77)
  endif()
  set_property(TEST ${name}@${model} APPEND PROPERTY
    LABELS phase15 sameboy-compare gate model-${model})
  set(gb_sc_cgb_tests ${gb_sc_cgb_tests} ${name}@${model} PARENT_SCOPE)
endfunction()

gb_rom_source_status(cgbe-boot-rom gb_sc_cgb_boot_dir gb_sc_cgb_boot_status)
set(gb_sc_cgb_boot_rom "${gb_sc_cgb_boot_dir}/cgbE_boot.bin")
set(gb_sc_cgb_args --model cgb-e --boot-rom "${gb_sc_cgb_boot_rom}")

# The power-on RAM, every WRAM bank (D8), and the two committed post-boot
# dumps, regenerated and compared as the DMG-B's are (check_dump.cmake):
# compatibility mode, on the checksum-zero ROM, and CGB mode, on the ROM
# whose CGB flag is $80 (D9); test_post_boot holds gb_reset() to them.
gb_sc_cgb_test(cgb-e sameboy_power_on_ram "1/1 cases passed"
  test_power_on_ram "${gb_sc_cgb_boot_rom}" cgb-e)
foreach(mode dmg cgb)
  if(mode STREQUAL "dmg")
    set(kind checksum-zero)
  else()
    set(kind cgb)
  endif()
  gb_sc_cgb_test(cgb-e sameboy_post_boot_cgbe_${mode} "identical to"
    "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
    -DSB_MODEL=cgb-e "-DBOOT_ROM=${gb_sc_cgb_boot_rom}" -DKIND=${kind}
    "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-cgbe-${mode}.txt"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-cgbe-${mode}.txt"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
  if(NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_post_boot_cgbe_${mode}@cgb-e PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  endif()
endforeach()

# The player's colour correction, every 15-bit colour in each of SameBoy's
# seven modes, on a CGB, an AGB, an SGB and a borrowed border (step 19; the
# addendum of D16, P3; phase-16.md, the addendum of D7;
# tools/sameboy-compare/colour_main.c).
gb_sc_cgb_test(cgb-e sameboy_colour_correction
  "^no difference in 7 modes of 4 pictures"
  sameboy-colour)

foreach(kind zero nonzero)
  gb_sc_cgb_test(cgb-e sameboy_compare_cgb-e_boot_rom_checksum_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic checksum-${kind} --from 0000
    --max-instructions 2300000 ${gb_sc_cgb_args})
endforeach()
gb_sc_cgb_test(cgb-e sameboy_compare_cgb-e_boot_rom_cgb
  "^no divergence in 2300000 instructions"
  sameboy-compare compare --synthetic cgb --from 0000
  --max-instructions 2300000 ${gb_sc_cgb_args})
# The handoff without a boot ROM against SameBoy's run of it (default
# --from 0100): DIV read every 12 clocks after the licensee comparisons
# the boot ROM makes before it hands over (tools/sameboy-compare/rom.h;
# src/core/gb.c, cgb_licensee_clocks), in both modes.
foreach(code 00 33zz 3302 3310)
  foreach(suffix "" -cgb)
    gb_sc_cgb_test(cgb-e sameboy_compare_licensee-${code}${suffix}
      "^no divergence in 1500 instructions"
      sameboy-compare compare --synthetic licensee-${code}${suffix}
      --max-instructions 1500 ${gb_sc_cgb_args})
  endforeach()
endforeach()
gb_sc_cgb_test(cgb-e sameboy_compare_cpu_instrs
  "^no divergence in 100000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000 ${gb_sc_cgb_args})
gb_sc_cgb_test(cgb-e sameboy_frames_cgb-acid2
  "^no difference in 450 frames"
  sameboy-compare frames
  --rom "${gb_sc_roms_dir}/cgb-acid2/cgb-acid2.gbc" --frames 450
  ${gb_sc_cgb_args})

# Compatibility mode (fifth step): a DMG cartridge from the boot ROM, its
# palettes the boot ROM's set $00 (D19) and its objects ordered by X, as
# OPRI leaves them. dmg-acid2's objects overlap by X and by OAM index, and
# window-wx-static starts the window at every WX with nothing written
# mid-line. The frame counts are the DMG-B's, past the boot ROM's 190
# frames.
gb_sc_cgb_test(cgb-e sameboy_frames_dmg-acid2
  "^no difference in 450 frames"
  sameboy-compare frames
  --rom "${gb_sc_roms_dir}/dmg-acid2/dmg-acid2.gb" --frames 450
  ${gb_sc_cgb_args})
gb_sc_cgb_test(cgb-e sameboy_frames_window-wx-static
  "^no difference in 1700 frames"
  sameboy-compare frames --synthetic window-wx-static --frames 1700
  ${gb_sc_cgb_args})
# window-wx0-static starts the window at WX = 0 against every SCX % 8,
# with nothing written mid-line (step 6; review of PR #269, B1). It
# differed at SCX % 8 = 4 until step 7 gave the fetcher's high byte latch
# the last byte read as a line ends (ppu.c, mode3_end).
gb_sc_cgb_test(cgb-e sameboy_frames_window-wx0-static
  "^no difference in 1700 frames"
  sameboy-compare frames --synthetic window-wx0-static --frames 1700
  ${gb_sc_cgb_args})

# Step 4's synthetic ROMs (tools/sameboy-compare/ppu_rom.c, "cgb-"): the
# window and object ROMs of phases 4 and 12 in CGB mode, with both palette
# memories filled, three tiles of VRAM bank 1 and both maps' attributes
# cycling palette, bank, X and Y flip and priority, and the 40 objects
# with CGB palettes and banks swept over every X against SCX % 8
# (docs/research/phase-15.md, step 4). cgb-objects-obp1, -obp1-lcdc0
# and cgb-window-wx-static write OBP1 mid-line, which CGB mode ignores,
# so their frames judge the picture alone: attributes, banks, flips, the
# object's and the tile's priority and the OAM order with LCDC.0 set,
# objects on top with it clear, and the window started at every WX with
# SCX = 0. The rest write a register mid-line, or start the window at WX =
# 0 with SCX % 8 > 0: a CGB's writes in mode 3 and its fetcher's cases,
# which step 7 built (docs/research/phase-15.md, step 7), so none shows a
# difference now. The frame counts are the DMG-B's.
foreach(rom IN ITEMS cgb-objects-obp1 cgb-objects-obp1-lcdc0
        cgb-window-wx-static
        cgb-objects-lcdc0-1 cgb-objects-lcdc0-2 cgb-objects-lcdc0-3
        cgb-objects-tall cgb-objects-scy cgb-objects-window-1
        cgb-objects-window-2 cgb-objects-lcdc1-1 cgb-objects-lcdc1-2
        cgb-objects-lcdc1-3 cgb-objects-lcdc3 cgb-window-sweep-8
        cgb-window-lcdc5-1 cgb-window-wx-1 cgb-window-wx0-1
        cgb-window-wx-conflict-1 cgb-window-wx0-static)
  gb_sc_cgb_test(cgb-e sameboy_frames_${rom}
    "^no difference in 1700 frames"
    sameboy-compare frames --synthetic ${rom} --frames 1700
    ${gb_sc_cgb_args})
endforeach()

# Step 7's sweeps in compatibility mode: every window and object ROM of
# the DMG-B's list (CMakeLists.txt, gb_sc_window_roms) on the CGB-E from
# its boot ROM, a register written in mode 3 on every line, through
# BGP, OBP0 and OBP1, which only compatibility mode reads. The window
# turned on mid-line (window-lcdc5-3 to -6, objects-window-lcdc5) is
# what tells the dot of a CGB's scheduled WY check and the dot after it,
# which starts no window (ppu.c, schedule_wy_check, wy_just_checked).
foreach(rom IN LISTS gb_sc_window_roms)
  gb_sc_cgb_test(cgb-e sameboy_frames_${rom}
    "^no difference in 1700 frames"
    sameboy-compare frames --synthetic ${rom} --frames 1700 --every-frame
    ${gb_sc_cgb_args})
endforeach()
# One differs from SameBoy and is held to that difference: objects-lcdc4
# sets LCDC.4 on the clock of a tile data read, where gb-c follows AGE's
# m3-bg-lcdc, verified on a CGB-E, and SameBoy raises that case in double
# speed only (ppu.c, tile_data_read; docs/research/phase-15.md, step 7).
# Frame 191 is the first after the boot ROM. --every-frame goes on past
# it, so the test holds the count of frames and pixels that differ in
# the whole sweep (review of PR #283, B2); what each of them is, AGE's
# two pictures judge.
if(NOT gb_sc_cgb_missing)
  set_tests_properties(sameboy_frames_objects-lcdc4@cgb-e PROPERTIES
    PASS_REGULAR_EXPRESSION
    "^frame 191 differs\n 72: 2 pixels differ, the first at column 59: SameBoy \\$1BEF, gb-c \\$0000\n(.|\n)*\n1218 of 1700 frames differ, 14698 pixels in all")
endif()

# Step 8: STOP on the CGB-E (docs/research/phase-15.md, step 8, M13),
# phase 6's STOP comparisons (CMakeLists.txt) with their input scripts.
# stop-wake reads LY, STAT, DIV, TIMA, IF and JOYP after three wakes from
# STOP mode with the LCD on: a CGB's PPU runs on in STOP, where a DMG's
# stands still, and gb-c's stood still on the CGB too before this step
# (entry 15 read LY $95 where SameBoy reads $26). stop-frames and docboy's
# five ROMs that wake by the joypad keep the DMG-B's script; each docboy
# ROM ends asleep, both cores giving their last entry at the count noted
# ("<ROM>|<inputs>|<entries>", measured on SameBoy's CGB-E). Left out,
# with both cores agreeing: stop-halt-dma and docboy's three timer ROMs
# rely on the DMG boot ROM's JOYP, $CF, with both rows selected; the CGB-E
# boot ROM leaves $FF (post-boot-cgbe-dmg.txt), so their first STOP, A
# held or not, enters STOP mode for good, 501 and 264 entries in.
gb_sc_cgb_test(cgb-e sameboy_compare_stop-wake
  "^no divergence in 30000 instructions"
  sameboy-compare compare --synthetic stop-wake --max-instructions 30000
  --input 20001:a:press --input 60000:a:release
  --input 123457:a:press --input 200000:a:release
  --input 300003:a:press ${gb_sc_cgb_args})
gb_sc_cgb_test(cgb-e sameboy_frames_stop-frames
  "^no difference in 400 frames"
  sameboy-compare frames --synthetic stop-frames --frames 400
  ${gb_sc_cgb_args})
foreach(entry IN ITEMS
    "cpu/interactive/stop_joypad0_interrupt0|8192:up:press|49819"
    "cpu/interactive/stop_joypad0_interrupt1|8192:up:press|49820"
    "cpu/interactive/stop_joypad1_interrupt0|0:up:press|49820"
    "cpu/interactive/stop_joypad1_interrupt1|0:up:press|49821"
    "cpu/interactive_visual/stop_immediate_exit|0:a:press,131072:a:release,262144:a:press|1150")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 inputs)
  list(GET entry 2 entries)
  get_filename_component(name "${rom}" NAME)
  string(REPLACE "," ";" inputs "${inputs}")
  set(input_args "")
  foreach(input IN LISTS inputs)
    list(APPEND input_args --input ${input})
  endforeach()
  gb_sc_cgb_test(cgb-e sameboy_compare_docboy_${name}
    "^no divergence in ${entries} instructions"
    sameboy-compare compare --rom "${gb_sc_docboy_dir}/${rom}.gb"
    --max-instructions 2000000 ${input_args} ${gb_sc_cgb_args})
endforeach()

# Step 8's own ROMs (tools/sameboy-compare/stop_rom.c, "stop-cgb-"):
# STOP with the LCD on, entered in mode 0, 2 or 3 and woken by A 61
# times, a press each 250,013 clocks for 3,001 clocks from 400,000 after
# the handoff (a script counts from $0100), so that the wakes land at
# every point of a line. Entered outside mode 3 the screen is black (the
# palette block: frame 191 differs without it); a wake in mode 3 shows
# the tiles fetched in STOP, VRAM read as $FF (frame 196), and the
# objects only where OAM could be read (frame 192).
set(gb_sc_stop_inputs "")
foreach(k RANGE 60)
  math(EXPR press "400000 + ${k} * 250013")
  math(EXPR release "${press} + 3001")
  list(APPEND gb_sc_stop_inputs --input ${press}:a:press
       --input ${release}:a:release)
endforeach()
foreach(mode IN ITEMS 0 2 3)
  gb_sc_cgb_test(cgb-e sameboy_frames_stop-cgb-mode${mode}
    "^no difference in 420 frames"
    sameboy-compare frames --synthetic stop-cgb-mode${mode} --frames 420
    ${gb_sc_stop_inputs} ${gb_sc_cgb_args})
endforeach()

# Step 21: a STOP with the LCD on and no wake, right after LCDC.7 is set.
# The first frame after that is not shown, so it is white on a CGB,
# stopped or not (display.c, GB_display_vblank); frame 192 was black
# before (docs/research/phase-15.md, "Step 21, before the review").
gb_rom_source_status(docboy-cgb gb_sc_docboy_cgb_dir gb_sc_docboy_cgb_status)
string(APPEND gb_sc_docboy_cgb_dir "/tests/roms/cgb/docboy/ppu/visual")
gb_sc_cgb_test(cgb-e sameboy_frames_stop_during_pixel_transfer_alt
  "^no difference in 420 frames"
  sameboy-compare frames --frames 420 --rom
  "${gb_sc_docboy_cgb_dir}/stop_during_pixel_transfer_alt.gbc"
  ${gb_sc_cgb_args})

# Step 21: the LCD turned off and on after a VBlank, the pause swept one
# M-cycle at a time (stop_rom.c, "lcd-repeat-cgb"). Within about four
# lines of VBlank's start the CGB keeps its picture for the next frame,
# later it shows white; frame 190 was white before (docs/research/
# phase-15.md, "Step 21: the repeated frame").
gb_sc_cgb_test(cgb-e sameboy_frames_lcd-repeat-cgb
  "^no difference in 760 frames"
  sameboy-compare frames --synthetic lcd-repeat-cgb --frames 760
  ${gb_sc_cgb_args})

# Step 9: the OAM DMA on the CGB-E (docs/research/phase-15.md, step 9,
# M10), phase 4's synthetic sweeps (CMakeLists.txt, rungs 6 and 7) run
# on the CGB-E. The ROMs are DMG cartridges, so compatibility mode, but
# the mechanisms are the silicon's: a CGB's WRAM on a bus of its own, a
# transfer from $E000 and up copying $FF, the scan reading each entry as
# its 2 dots start and selecting with the transfer frozen, and the VRAM
# bus the PPU shares with a transfer from VRAM. Before this step the
# seven CPU sweeps diverged within their first transfer and the PPU's
# differed from their first sweep frame on. They run from $0000: gb-c's
# handoff without a boot ROM holds the power-on HRAM, where the CGB-E's
# boot ROM leaves its own bytes at $FF80-$FFAF and on its stack, which the
# routines these ROMs copy to HRAM end beside (PCMEM). The CGB-E boot ROM
# runs about 1,146,000 instructions with these headers, added to each
# DMG-B budget; the frames' 520 cover its 191 frames and the 128-frame
# sweep.
foreach(entry IN ITEMS dma-read:1400000 dma-write:4500000
    dma-restart:2500000 dma-halt:1350000 dma-halt-ime:1260000
    dma-fetch:1260000 dma-bus:2500000 dma-stat:1300000
    dma-stat-ds:1500000) # in double speed (step 12)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 budget)
  gb_sc_cgb_test(cgb-e sameboy_compare_${rom}
    "^no divergence in ${budget} instructions"
    sameboy-compare compare --synthetic ${rom} --from 0000
    --max-instructions ${budget} ${gb_sc_cgb_args})
endforeach()
# The four -ds sweeps are step 13's: the transfer against the scan and
# mode 3 in double speed, two bytes a dot pair.
foreach(rom IN ITEMS dma-ppu-rom dma-ppu-wram dma-ppu-vram dma-ppu-halt
    dma-ppu-halt-vram dma-ppu-halt-ime dma-ppu-rom-ds dma-ppu-wram-ds
    dma-ppu-vram-ds dma-ppu-halt-ds)
  gb_sc_cgb_test(cgb-e sameboy_frames_${rom}
    "^no difference in 520 frames"
    sameboy-compare frames --synthetic ${rom} --frames 520
    ${gb_sc_cgb_args})
endforeach()

# Step 10: the VRAM DMA on the CGB-E (docs/research/phase-15.md, step
# 10, M10; tools/sameboy-compare/hdma_rom.c). Each ROM starts a transfer
# once per frame, a delay swept one M-cycle at a time over 128, more than
# a line, and reads HDMA5 and what was written to both VRAM banks back
# into A: a general transfer in VBlank and across a visible line, an
# HBlank transfer armed at every M-cycle, HALT entered and left at every
# one with IME clear and set, an interrupt dispatched with the transfer
# armed, the LCD turned off, and an OAM DMA with a general transfer
# started on each of its first 128 M-cycles. The CGB-E boot ROM runs
# about 1,146,000 instructions first, and no sweep's frame takes 1,000.
# hdma-stop runs from the handoff under step 8's script, which wakes
# its STOP 61 times, and ends asleep at the count noted.
# Before this step hdma-hblank, the HALT ROMs, hdma-irq, hdma-lcd-off and
# hdma-stop diverged on their first armed transfer and hdma-dma on its
# first frame; the two general transfers alone agreed, as step 5 left
# them. hdma-gdma-line and the HALT ROMs read nothing back: a byte
# written while the PPU holds the VRAM bus is lost, where SameBoy's
# CGB-E writes it elsewhere (the dossier's decision log, 2026-12-19).
foreach(rom IN ITEMS hdma-gdma hdma-gdma-line hdma-hblank hdma-halt
    hdma-halt-ime hdma-irq hdma-lcd-off hdma-dma)
  gb_sc_cgb_test(cgb-e sameboy_compare_${rom}
    "^no divergence in 1400000 instructions"
    sameboy-compare compare --synthetic ${rom} --from 0000
    --max-instructions 1400000 ${gb_sc_cgb_args})
endforeach()
gb_sc_cgb_test(cgb-e sameboy_compare_hdma-stop
  "^no divergence in 37501 instructions"
  sameboy-compare compare --synthetic hdma-stop --max-instructions 200000
  ${gb_sc_stop_inputs} ${gb_sc_cgb_args})

# Step 14: the VRAM DMA in double speed (docs/research/phase-15.md, "Step
# 14 as built"; M10). hdma-dma-vram is hdma-dma with the OAM DMA reading
# the block the general transfer writes. The "-ds" ROMs are step 10's in
# double speed, the delay swept over 256 M-cycles, more than a line's
# 228: a byte takes 4 T-cycles of the CPU's clock, with no 2 after the
# last, and every byte of a general transfer goes to OAM too while an OAM
# DMA runs (SameBoy, memory.c:1919-1983). gb-c agreed on all of them
# before the step changed anything: dma.c already asked the speed (step
# 12). hdma-gdma-line-ds and the HALT ROMs read nothing back, as their
# single speed twins do not.
gb_sc_cgb_test(cgb-e sameboy_compare_hdma-dma-vram
  "^no divergence in 1400000 instructions"
  sameboy-compare compare --synthetic hdma-dma-vram --from 0000
  --max-instructions 1400000 ${gb_sc_cgb_args})
foreach(rom IN ITEMS hdma-gdma-ds hdma-gdma-line-ds hdma-hblank-ds
    hdma-halt-ds hdma-halt-ime-ds hdma-irq-ds hdma-lcd-off-ds hdma-dma-ds
    hdma-dma-vram-ds)
  gb_sc_cgb_test(cgb-e sameboy_compare_${rom}
    "^no divergence in 1700000 instructions"
    sameboy-compare compare --synthetic ${rom} --from 0000
    --max-instructions 1700000 ${gb_sc_cgb_args})
endforeach()
gb_sc_cgb_test(cgb-e sameboy_compare_hdma-stop-ds
  "^no divergence in 53846 instructions"
  sameboy-compare compare --synthetic hdma-stop-ds
  --max-instructions 200000 ${gb_sc_stop_inputs} ${gb_sc_cgb_args})

# The eleventh step, the CGB-E's APU in single speed (docs/research/
# phase-15.md, "Step 11 as built"; ROADMAP, phase 15 gate): the audio
# streams of the two cores, each channel's level, NR50, NR51 and the DAC
# mask at the same clock, from power-on through cgbE_boot.bin.
#
#   - Blargg's twelve cgb_sound singles, up to the frame gb-c writes the
#     single's result, rounded up to 50;
#   - phase 8's synthetic ROMs (apu_rom.h) run on the CGB-E, for the
#     frames phase 8 gave them: the pulse channels, CH3, CH4 with its
#     NR43 and NR42 writes at every phase of the counter, the mix, and
#     STOP with two channels playing, which a CGB's APU runs through.
#
# apu-wave differed at change 309,716 until CH3's reads, once its length
# has stopped it, took the byte the CPU's address bus selects. apu-noise
# needs SameBoy's maps of the CGB-E's NR43 writes (docs/HACKS.md, H3):
# built without GB_HACKS it must report the first difference measured
# without them, as CMakeLists.txt's needs-hack comparisons do.
set(gb_sc_cgb_sound_dir "${gb_sc_roms_dir}/blargg/cgb_sound/rom_singles")
foreach(entry IN ITEMS "01-registers|250" "02-len ctr|800" "03-trigger|1200"
    "04-sweep|300" "05-sweep details|300" "06-overflow on trigger|250"
    "07-len sweep period sync|250" "08-len ctr during power|350"
    "09-wave read while on|250" "10-wave trigger while on|450"
    "11-regs after power|250" "12-wave|250")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  gb_sc_cgb_test(cgb-e sameboy_audio_blargg_cgb_sound_${number}
    "^no difference in ${frames} frames"
    sameboy-compare audio --rom "${gb_sc_cgb_sound_dir}/${rom}.gb"
    --frames ${frames} ${gb_sc_cgb_args})
endforeach()
foreach(entry IN ITEMS apu-pulse:780 apu-wave:450 apu-noise:700 apu-mix:360)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  gb_sc_cgb_test(cgb-e sameboy_audio_${rom}
    "^no difference in ${frames} frames"
    sameboy-compare audio --synthetic ${rom} --frames ${frames}
    ${gb_sc_cgb_args})
endforeach()
gb_sc_cgb_test(cgb-e sameboy_audio_apu-stop "^no difference in 360 frames"
  sameboy-compare audio --synthetic apu-stop --frames 360
  --input 100000:a:press --input 200000:a:release
  --input 400000:a:press --input 500000:a:release ${gb_sc_cgb_args})
set_property(TEST sameboy_audio_apu-noise@cgb-e APPEND PROPERTY
  LABELS needs-hack)
if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
  set_tests_properties(sameboy_audio_apu-noise@cgb-e PROPERTIES
    PASS_REGULAR_EXPRESSION "^audio differs at change 5987, frame 188")
endif()

# Step 14: the same four in double speed ("-ds": KEY1 and STOP before
# anything else) and after a round trip to double speed and back
# ("-rt"), which leaves single speed's M-cycles where the switches put
# them (docs/research/phase-15.md, "Step 14 as built"; ROADMAP, phase 15
# gate, "no ... audio difference on the synthetic sweeps in double
# speed"). In double speed an M-cycle is one APU cycle, so the writes
# these ROMs sweep an M-cycle at a time land on both halves of the 1 MiHz
# period and on CH4's four alignments, and the envelope's step comes a
# counter step after its event. The noise ROMs start CH4 where H7 acts
# (docs/HACKS.md), besides H3: without GB_HACKS each must report the
# first difference measured without them.
foreach(entry IN ITEMS apu-pulse:780 apu-wave:450 apu-noise:700 apu-mix:360)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  foreach(speed IN ITEMS ds rt)
    gb_sc_cgb_test(cgb-e sameboy_audio_${rom}-${speed}
      "^no difference in ${frames} frames"
      sameboy-compare audio --synthetic ${rom}-${speed} --frames ${frames}
      ${gb_sc_cgb_args})
  endforeach()
endforeach()
# DIV written around the frame sequencer's event, a little under and
# over an event apart, with an envelope at pace 1: in double speed the
# write finds the envelope's step put off and starts the counter's steps
# over (SameBoy, Core/memory.c:1583-1589; Core/timing.c:318-321). The
# only comparison that reaches gb_apu_env_pending()'s restart.
foreach(entry IN ITEMS apu-div:380 apu-div-ds:300 apu-div-rt:380)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  gb_sc_cgb_test(cgb-e sameboy_audio_${rom}
    "^no difference in ${frames} frames"
    sameboy-compare audio --synthetic ${rom} --frames ${frames}
    ${gb_sc_cgb_args})
endforeach()
foreach(entry IN ITEMS "ds:3031, frame 186" "rt:3039, frame 188")
  string(REGEX REPLACE ":.*" "" speed "${entry}")
  string(REGEX REPLACE "^[^:]*:" "" first "${entry}")
  set_property(TEST sameboy_audio_apu-noise-${speed}@cgb-e APPEND PROPERTY
    LABELS needs-hack)
  if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_audio_apu-noise-${speed}@cgb-e PROPERTIES
      PASS_REGULAR_EXPRESSION "^audio differs at change ${first}")
  endif()
endforeach()

# The speed switch (step 12; tools/sameboy-compare/speed_rom.c): each
# ROM switches speed once a frame, d M-cycles into line 62, d the frame
# modulo 255, to double speed and back in turn, and reads KEY1, DIV,
# TIMA, LY and STAT eight times over; 1,500,000 instructions from $0000
# are the boot ROM and more than 510 frames, every delay in both
# directions.
foreach(rom speed-switch speed-switch-irq speed-switch-ime
    speed-switch-wake speed-switch-lcd-off speed-dma speed-dma-irq
    speed-gdma)
  gb_sc_cgb_test(cgb-e sameboy_compare_${rom}
    "^no divergence in 1500000 instructions"
    sameboy-compare compare --synthetic ${rom} --from 0000
    --max-instructions 1500000 ${gb_sc_cgb_args})
endforeach()
# Step 13: the PPU's side of double speed (docs/research/phase-15.md,
# "Step 13 as built", M9). The ds- ROMs are phase 4's window and object
# sweeps with the CGB flag set and one speed switch in their setup, the
# LCD off (tools/sameboy-compare/ppu_rom.c): a register written in mode 3
# at every M-cycle of a line, 2 dots apart where single speed's are 4,
# landing by cgb_double_conflict_map (write_land.c). The palette ROMs
# are left out: CGB mode does not read BGP, OBP0 or OBP1.
set(gb_sc_ds_roms
  window-sweep-8 window-sweep-9
  window-lcdc5-1 window-lcdc5-2 window-lcdc5-3 window-lcdc5-4
  window-lcdc5-5 window-lcdc5-6
  window-wx-1 window-wx-2 window-wx-3 window-wx-4
  window-wy-1 window-wy-2 window-wy-3
  window-wx-conflict-1 window-wx-conflict-2
  window-wx0-1 window-wx0-2 window-wx0-3
  window-wx-static window-wx0-static
  objects-lcdc0-1 objects-lcdc0-2 objects-lcdc0-3 objects-scy objects-tall
  objects-window-1 objects-window-2 objects-window-lcdc5 objects-window-wx
  objects-obp1
  objects-lcdc1-1 objects-lcdc1-2 objects-lcdc1-3
  objects-lcdc1-e14 objects-lcdc1-e17 objects-lcdc1-p21 objects-lcdc1-p25
  objects-lcdc2 objects-lcdc3 objects-lcdc4 objects-lcdc6)
foreach(rom IN LISTS gb_sc_ds_roms)
  gb_sc_cgb_test(cgb-e sameboy_frames_ds-${rom}
    "^no difference in 1700 frames"
    sameboy-compare frames --synthetic ds-${rom} --frames 1700 --every-frame
    ${gb_sc_cgb_args})
endforeach()
# ds-objects-lcdc4 differs and is held to that difference, as
# objects-lcdc4 is above: the byte LCDC.4's change shows is the last one
# read with unsigned tile numbers or an object's, AGE's and docboy's
# rule at either speed, where SameBoy's is the last high byte. SameBoy's
# rule fails AGE's m3-bg-lcdc in single speed and both pass m3-bg-lcdc-ds
# (maintainer's decision, 2026-12-20; a difference of kind (b)).
if(NOT gb_sc_cgb_missing)
  set_tests_properties(sameboy_frames_ds-objects-lcdc4@cgb-e PROPERTIES
    PASS_REGULAR_EXPRESSION
    "^frame 191 differs\n108: 4 pixels differ, the first at column 32: SameBoy \\$77BF, gb-c \\$184A\n(.|\n)*\n322 of 1700 frames differ, 2487 pixels in all")
endif()
# Three sweeps read back what a picture does not show
# (tools/sameboy-compare/speed_rom.c): STAT, IF and LYC written at every
# M-cycle of a line in double speed, IF, STAT and LY read after each.
# STAT's and IF's writes land a T-cycle into their M-cycle, half a dot.
# ds-stat-write and ds-lyc-write each reach a case SameBoy keys on its
# PPU's state (docs/HACKS.md, H5 and H4): built without GB_HACKS they
# must report the first divergence measured without them.
foreach(rom IN ITEMS ds-stat-write ds-if-write ds-lyc-write)
  gb_sc_cgb_test(cgb-e sameboy_compare_${rom}
    "^no divergence in 1500000 instructions"
    sameboy-compare compare --synthetic ${rom} --from 0000
    --max-instructions 1500000 ${gb_sc_cgb_args})
endforeach()
foreach(entry IN ITEMS ds-stat-write:1155565 ds-lyc-write:1150027)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 first)
  set_property(TEST sameboy_compare_${rom}@cgb-e APPEND PROPERTY
    LABELS needs-hack)
  if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_compare_${rom}@cgb-e PROPERTIES
      PASS_REGULAR_EXPRESSION "^divergence at entry ${first}:")
  endif()
endforeach()

# AGE's ROMs of the E that SameBoy's E fails (tests/roms/cgb.cmake). gb-c
# fails the last two as SameBoy does (EXPECT fail), instruction by
# instruction, until the ROM ends (LD B,B and a loop the tool stops at).
# It passes the first, and so does SameBoy here, since the tool gives it
# the rule that ROM reads LY by (sameboy_side.c, on_read).
# The count is the ROM's whole run, so a tool that stops early fails.
foreach(entry lcd-align-ly/lcd-align-ly-cgbE:1298854
    speed-switch/spsw-tima-cgbE:64730
    speed-switch/spsw-ch2-lc-delay-cgbBCE:228377)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 count)
  get_filename_component(name "${rom}" NAME)
  gb_sc_cgb_test(cgb-e sameboy_compare_age_${name}
    "^no divergence in ${count} instructions"
    sameboy-compare compare
    --rom "${gb_sc_roms_dir}/age-test-roms/${rom}.gb"
    --max-instructions 1500000 ${gb_sc_cgb_args})
endforeach()

# The third step landed the CGB-E (D17). What stays pending is each
# comparison that reaches a mechanism of a later step, held to the first
# difference it reports now, so that anything else turns it red:
#
#   - cpu_instrs wrote KEY1 and ran STOP, the speed switch: step 12
#     runs it, and the comparison finds no divergence now.
#
# The boot ROM from $0000 diverged where it starts a general transfer at
# $020C (HDMA5, $FF55), which holds the CPU for 612 clocks: the fifth step
# runs it, and no comparison of the boot ROM diverges now.
#
# cgb-acid2 was disabled until step 4, which gives a CGB's frame with the
# LCD off SameBoy's white, $7FFF, and the palettes and attributes that
# draw the rest: its 450 frames, the boot ROM's included, show no
# difference (docs/research/phase-15.md, step 4).
#
# dma-ppu-vram, step 9's sweep of a transfer from VRAM against the PPU,
# differed in frame 249 until step 13 found why: SameBoy drew line 63
# with its batched renderer, which places an object the scan selected
# during the transfer at its OAM entry's X, where SameBoy's own dot by
# dot path, and gb-c, draw it at the X the scan's bus held. The ROMs now
# keep SameBoy on that path (tools/sameboy-compare/dma_ppu_rom.c, make())
# and the sweep shows no difference (docs/research/phase-15.md, "Step 13
# as built"). Nothing is pending now.
set(gb_sc_cgb_pending "")
if(NOT gb_sc_cgb_missing)
  foreach(entry IN LISTS gb_sc_cgb_pending)
    string(FIND "${entry}" "|" bar)
    string(SUBSTRING "${entry}" 0 ${bar} test)
    math(EXPR bar "${bar} + 1")
    string(SUBSTRING "${entry}" ${bar} -1 first)
    set_property(TEST ${test} APPEND PROPERTY LABELS pending)
    set_tests_properties(${test} PROPERTIES
      PASS_REGULAR_EXPRESSION "${first}")
  endforeach()
endif()

# Step 15: three ROMs whose traces left SameBoy's only at SC's bit 1 read
# back, after their verdict (docs/research/phase-15.md, "Step 12 as
# built", "Step 14 as built"), traced from $0000 with the boot ROM to
# their end, or to 3,000,000 instructions: Mealybug's hdma_timing-C,
# which fails on both (EXPECT fail in tests/roms/cgb.cmake), and
# SameSuite's channel_4_align and channel_1_freq_change_timing-cgbDE.
foreach(entry
    "mealybug-tearoom-tests/dma/hdma_timing-C.gb|3000000"
    "same-suite/apu/channel_4/channel_4_align.gb|1185233"
    "same-suite/apu/channel_1/channel_1_freq_change_timing-cgbDE.gb|1182488")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 entries)
  get_filename_component(name "${rom}" NAME_WE)
  gb_sc_cgb_test(cgb-e sameboy_compare_${name}
    "^no divergence in ${entries} instructions"
    sameboy-compare compare --rom "${gb_sc_roms_dir}/${rom}" --from 0000
    --max-instructions 3000000 ${gb_sc_cgb_args})
endforeach()
# channel_1_freq_change_timing-cgbDE writes NR14 where H6 steps CH1 back
# (docs/HACKS.md): built without GB_HACKS its trace must leave SameBoy's
# where the measured run without them did.
set_property(TEST sameboy_compare_channel_1_freq_change_timing-cgbDE@cgb-e
  APPEND PROPERTY LABELS needs-hack)
if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
  set_tests_properties(
    sameboy_compare_channel_1_freq_change_timing-cgbDE@cgb-e PROPERTIES
    PASS_REGULAR_EXPRESSION "^divergence at entry 1156022: A")
endif()

# Step 16: the CGB-D against SameBoy's GB_MODEL_CGB_D (docs/research/
# phase-15.md, "Step 16 as built"), from cgb_boot.bin, the boot ROM the
# CGB-B, C and D share (tests/roms/bootroms.cmake). Every comparison
# above was run once on the D as well (the dossier records the result);
# these are the ones that read what the D does apart from the E, and
# those that hold its boot ROM and handoff:
#
#   - the power-on RAM, WRAM's pattern and $FEA0-$FEFF's RAM, and the two
#     post-boot dumps, where RP's bit 4 reads 1;
#   - the boot ROM from $0000 and the handoff after each licensee;
#   - Blargg's cpu_instrs, cgb-acid2 and dmg-acid2;
#   - the audio of Blargg's cgb_sound singles and of phase 8's synthetic
#     ROMs, CH4's NR43 writes through SameBoy's CGB-D maps (H8);
#   - SameSuite's channel_1_sweep_restart_2, whose CH1 restart hold is
#     the DMG's on the D (maintainer's decision, 2026-12-21), traced from
#     $0000 to its end: the ROM itself fails on both (tests/roms), and
#     Mealybug's hdma_timing-C, which fails on both as on the E, and its
#     two _cgb_d pictures that fail on both;
#   - objects-lcdc4 and ds-objects-lcdc4, held to their difference: the
#     D reads the tile index on LCDC.4's glitch as the E does, where
#     SameBoy's D reads $00 (maintainer's decision, 2026-12-21; kind (b)).
gb_rom_source_status(cgb-boot-rom gb_sc_cgbd_boot_dir gb_sc_cgbd_boot_status)
set(gb_sc_cgbd_boot_rom "${gb_sc_cgbd_boot_dir}/cgb_boot.bin")
set(gb_sc_cgbd_args --model cgb-d --boot-rom "${gb_sc_cgbd_boot_rom}")

gb_sc_cgb_test(cgb-d sameboy_power_on_ram "1/1 cases passed"
  test_power_on_ram "${gb_sc_cgbd_boot_rom}" cgb-d)
foreach(mode dmg cgb)
  if(mode STREQUAL "dmg")
    set(kind checksum-zero)
  else()
    set(kind cgb)
  endif()
  gb_sc_cgb_test(cgb-d sameboy_post_boot_cgbd_${mode} "identical to"
    "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
    -DSB_MODEL=cgb-d "-DBOOT_ROM=${gb_sc_cgbd_boot_rom}" -DKIND=${kind}
    "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-cgbd-${mode}.txt"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-cgbd-${mode}.txt"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
  if(NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_post_boot_cgbd_${mode}@cgb-d PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  endif()
endforeach()
foreach(kind checksum-zero checksum-nonzero cgb)
  gb_sc_cgb_test(cgb-d sameboy_compare_cgb-d_boot_rom_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic ${kind} --from 0000
    --max-instructions 2300000 ${gb_sc_cgbd_args})
endforeach()
foreach(code 00 33zz 3302 3310)
  foreach(suffix "" -cgb)
    gb_sc_cgb_test(cgb-d sameboy_compare_licensee-${code}${suffix}
      "^no divergence in 1500 instructions"
      sameboy-compare compare --synthetic licensee-${code}${suffix}
      --max-instructions 1500 ${gb_sc_cgbd_args})
  endforeach()
endforeach()
gb_sc_cgb_test(cgb-d sameboy_compare_cpu_instrs
  "^no divergence in 100000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000 ${gb_sc_cgbd_args})
foreach(rom cgb-acid2/cgb-acid2.gbc dmg-acid2/dmg-acid2.gb)
  get_filename_component(name "${rom}" NAME_WE)
  gb_sc_cgb_test(cgb-d sameboy_frames_${name}
    "^no difference in 450 frames"
    sameboy-compare frames --rom "${gb_sc_roms_dir}/${rom}" --frames 450
    ${gb_sc_cgbd_args})
endforeach()
foreach(entry IN ITEMS "01-registers|250" "02-len ctr|800" "03-trigger|1200"
    "04-sweep|300" "05-sweep details|300" "06-overflow on trigger|250"
    "07-len sweep period sync|250" "08-len ctr during power|350"
    "09-wave read while on|250" "10-wave trigger while on|450"
    "11-regs after power|250" "12-wave|250")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  gb_sc_cgb_test(cgb-d sameboy_audio_blargg_cgb_sound_${number}
    "^no difference in ${frames} frames"
    sameboy-compare audio --rom "${gb_sc_cgb_sound_dir}/${rom}.gb"
    --frames ${frames} ${gb_sc_cgbd_args})
endforeach()
foreach(entry IN ITEMS apu-pulse:780 apu-wave:450 apu-noise:700 apu-mix:360
    apu-noise-ds:700 apu-noise-rt:700)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  gb_sc_cgb_test(cgb-d sameboy_audio_${rom}
    "^no difference in ${frames} frames"
    sameboy-compare audio --synthetic ${rom} --frames ${frames}
    ${gb_sc_cgbd_args})
endforeach()
gb_sc_cgb_test(cgb-d sameboy_compare_channel_1_sweep_restart_2
  "^no divergence in 1960278 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/same-suite/apu/channel_1/channel_1_sweep_restart_2.gb"
  --from 0000 --max-instructions 3000000 ${gb_sc_cgbd_args})
gb_sc_cgb_test(cgb-d sameboy_compare_hdma_timing-C
  "^no divergence in 3000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/mealybug-tearoom-tests/dma/hdma_timing-C.gb"
  --from 0000 --max-instructions 3000000 ${gb_sc_cgbd_args})
# Mealybug's two _cgb_d pictures that SameBoy's D misses too, EXPECT fail
# in tests/roms/cgb.cmake, held to SameBoy's D frame by frame (review of
# PR #294, S2).
foreach(rom m3_lcdc_obj_size_change_scx m3_wx_4_change_sprites)
  gb_sc_cgb_test(cgb-d sameboy_frames_mealybug_${rom}
    "^no difference in 600 frames"
    sameboy-compare frames
    --rom "${gb_sc_roms_dir}/mealybug-tearoom-tests/ppu/${rom}.gb"
    --frames 600 ${gb_sc_cgbd_args})
endforeach()
gb_sc_cgb_test(cgb-d sameboy_frames_objects-lcdc4
  "^frame 191 differs\n  0: 3 pixels differ, the first at column 76: SameBoy \\$0000, gb-c \\$6180\n(.|\n)*\n1509 of 1700 frames differ, 279160 pixels in all"
  sameboy-compare frames --synthetic objects-lcdc4 --frames 1700
  --every-frame ${gb_sc_cgbd_args})
gb_sc_cgb_test(cgb-d sameboy_frames_ds-objects-lcdc4
  "^frame 191 differs\n108: 4 pixels differ, the first at column 32: SameBoy \\$77BF, gb-c \\$184A\n(.|\n)*\n383 of 1700 frames differ, 4847 pixels in all"
  sameboy-compare frames --synthetic ds-objects-lcdc4 --frames 1700
  --every-frame ${gb_sc_cgbd_args})
# The noise ROMs write NR43 where H8 acts (docs/HACKS.md), and start CH4
# where H7 does in double speed: built without GB_HACKS each must report
# the first difference measured without them.
foreach(entry IN ITEMS "apu-noise:5925, frame 188"
    "apu-noise-ds:3031, frame 186" "apu-noise-rt:3039, frame 188")
  string(REGEX REPLACE ":.*" "" rom "${entry}")
  string(REGEX REPLACE "^[^:]*:" "" first "${entry}")
  set_property(TEST sameboy_audio_${rom}@cgb-d APPEND PROPERTY
    LABELS needs-hack)
  if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_audio_${rom}@cgb-d PROPERTIES
      PASS_REGULAR_EXPRESSION "^audio differs at change ${first}")
  endif()
endforeach()

# Step 17: the CGB-C against SameBoy's GB_MODEL_CGB_C (docs/research/
# phase-15.md, "Step 17 as built"), from cgb_boot.bin, as the D. Every
# comparison of the E was run once on the C as well (the dossier records
# the result); these are the D's, which hold the boot ROM, the handoff and
# the APU, and those that read what the C does apart from the D:
#
#   - the post-boot dumps, the D's but for the palette memories its
#     power-on draws leave, and the power-on RAM, whose early-family
#     pattern leaves some bytes at $00;
#   - SameSuite's channel_1_freq_change_timing-cgb0BC, whose PCM12 reads
#     go through the early family's mask, traced from $0000 to its end;
#   - AGE's six ROMs the C fails as SameBoy's C does (tests/roms), each
#     traced from $0000 to its end, and Mealybug's hdma_timing-C;
#   - Mealybug's four _cgb_c pictures that fail: the two SameBoy's C
#     misses too, held to it frame by frame, and the two of LCDC.4's byte
#     (step 13's one rule), held to their first differing frame;
#   - objects-lcdc4 and ds-objects-lcdc4, held to the E's difference.
set(gb_sc_cgbc_args --model cgb-c --boot-rom "${gb_sc_cgbd_boot_rom}")

gb_sc_cgb_test(cgb-c sameboy_power_on_ram "1/1 cases passed"
  test_power_on_ram "${gb_sc_cgbd_boot_rom}" cgb-c)
foreach(mode dmg cgb)
  if(mode STREQUAL "dmg")
    set(kind checksum-zero)
  else()
    set(kind cgb)
  endif()
  gb_sc_cgb_test(cgb-c sameboy_post_boot_cgbc_${mode} "identical to"
    "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
    -DSB_MODEL=cgb-c "-DBOOT_ROM=${gb_sc_cgbd_boot_rom}" -DKIND=${kind}
    "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-cgbc-${mode}.txt"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-cgbc-${mode}.txt"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
  if(NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_post_boot_cgbc_${mode}@cgb-c PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  endif()
endforeach()
foreach(kind checksum-zero checksum-nonzero cgb)
  gb_sc_cgb_test(cgb-c sameboy_compare_cgb-c_boot_rom_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic ${kind} --from 0000
    --max-instructions 2300000 ${gb_sc_cgbc_args})
endforeach()
# Step 21's repeated frame, which is every CGB's (sameboy_frames_
# lcd-repeat-cgb, above).
gb_sc_cgb_test(cgb-c sameboy_frames_lcd-repeat-cgb
  "^no difference in 760 frames"
  sameboy-compare frames --synthetic lcd-repeat-cgb --frames 760
  ${gb_sc_cgbc_args})
foreach(code 00 33zz 3302 3310)
  foreach(suffix "" -cgb)
    gb_sc_cgb_test(cgb-c sameboy_compare_licensee-${code}${suffix}
      "^no divergence in 1500 instructions"
      sameboy-compare compare --synthetic licensee-${code}${suffix}
      --max-instructions 1500 ${gb_sc_cgbc_args})
  endforeach()
endforeach()
gb_sc_cgb_test(cgb-c sameboy_compare_cpu_instrs
  "^no divergence in 100000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000 ${gb_sc_cgbc_args})
foreach(rom cgb-acid2/cgb-acid2.gbc dmg-acid2/dmg-acid2.gb)
  get_filename_component(name "${rom}" NAME_WE)
  gb_sc_cgb_test(cgb-c sameboy_frames_${name}
    "^no difference in 450 frames"
    sameboy-compare frames --rom "${gb_sc_roms_dir}/${rom}" --frames 450
    ${gb_sc_cgbc_args})
endforeach()
foreach(entry IN ITEMS "01-registers|250" "02-len ctr|800" "03-trigger|1200"
    "04-sweep|300" "05-sweep details|300" "06-overflow on trigger|250"
    "07-len sweep period sync|250" "08-len ctr during power|350"
    "09-wave read while on|250" "10-wave trigger while on|450"
    "11-regs after power|250" "12-wave|250")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  gb_sc_cgb_test(cgb-c sameboy_audio_blargg_cgb_sound_${number}
    "^no difference in ${frames} frames"
    sameboy-compare audio --rom "${gb_sc_cgb_sound_dir}/${rom}.gb"
    --frames ${frames} ${gb_sc_cgbc_args})
endforeach()
# Phase 8's synthetic ROMs in each speed and after a round trip, and the
# DIV writes around the frame sequencer's event, as on the E: in double
# speed they reach the early family's CH4 countdowns, CH1's sweep and
# start delay, and its envelopes, which step on the event itself.
foreach(entry IN ITEMS apu-pulse:780 apu-wave:450 apu-noise:700 apu-mix:360
    apu-div:380)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  foreach(speed IN ITEMS "" -ds -rt)
    set(n ${frames})
    if(rom STREQUAL "apu-div" AND speed STREQUAL "-ds")
      set(n 300)
    endif()
    gb_sc_cgb_test(cgb-c sameboy_audio_${rom}${speed}
      "^no difference in ${n} frames"
      sameboy-compare audio --synthetic ${rom}${speed} --frames ${n}
      ${gb_sc_cgbc_args})
  endforeach()
endforeach()
foreach(entry IN ITEMS
    "same-suite/apu/channel_1/channel_1_freq_change_timing-cgb0BC|1182488"
    "age-test-roms/lcd-align-ly/lcd-align-ly-cgbBC|2444017"
    "age-test-roms/speed-switch/spsw-ch2-lc-delay-cgbBCE|1373540"
    "age-test-roms/speed-switch/caution/spsw-interrupts-cgbBC|1201238"
    "age-test-roms/speed-switch/spsw-tima-cgbBC|1209917"
    "age-test-roms/stat-mode/stat-mode-dmgC-cgbBC|2220772"
    "age-test-roms/stat-mode/stat-mode-ncmBC|2221416"
    "mealybug-tearoom-tests/dma/hdma_timing-C|3000000")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 entries)
  get_filename_component(name "${rom}" NAME)
  gb_sc_cgb_test(cgb-c sameboy_compare_${name}
    "^no divergence in ${entries} instructions"
    sameboy-compare compare --rom "${gb_sc_roms_dir}/${rom}.gb" --from 0000
    --max-instructions 3000000 ${gb_sc_cgbc_args})
endforeach()
foreach(rom m3_lcdc_obj_size_change_scx m3_wx_4_change_sprites)
  gb_sc_cgb_test(cgb-c sameboy_frames_mealybug_${rom}
    "^no difference in 600 frames"
    sameboy-compare frames
    --rom "${gb_sc_roms_dir}/mealybug-tearoom-tests/ppu/${rom}.gb"
    --frames 600 ${gb_sc_cgbc_args})
endforeach()
foreach(entry IN ITEMS
    "m3_lcdc_tile_sel_change2| 24: 12 pixels differ, the first at column 17: SameBoy \\$6180, gb-c \\$0000"
    "m3_lcdc_tile_sel_win_change2| 40: 13 pixels differ, the first at column 16: SameBoy \\$7FFF, gb-c \\$1BEF")
  string(REPLACE "|" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 first)
  gb_sc_cgb_test(cgb-c sameboy_frames_mealybug_${rom}
    "^frame 192 differs\n${first}\n"
    sameboy-compare frames
    --rom "${gb_sc_roms_dir}/mealybug-tearoom-tests/ppu/${rom}.gb"
    --frames 600 ${gb_sc_cgbc_args})
endforeach()
# Gambatte's three pictures that fail by 8 pixels of a palette the ROM
# never writes (tests/roms/gambatte-cgb.cmake): EXPECT fail takes any
# wrong picture, so these hold the rest of the screen to SameBoy's.
foreach(rom scx_attrib_during_m3_spx2_ds scx_during_m3_spx2
        scx_during_m3_spx2_ds)
  gb_sc_cgb_test(cgb-c sameboy_frames_gambatte_${rom}
    "^no difference in 300 frames"
    sameboy-compare frames
    --rom "${gb_sc_roms_dir}/gambatte/scx_during_m3/${rom}.gbc"
    --frames 300 ${gb_sc_cgbc_args})
endforeach()
gb_sc_cgb_test(cgb-c sameboy_frames_objects-lcdc4
  "^frame 191 differs\n 72: 2 pixels differ, the first at column 59: SameBoy \\$1BEF, gb-c \\$0000\n(.|\n)*\n1218 of 1700 frames differ, 14698 pixels in all"
  sameboy-compare frames --synthetic objects-lcdc4 --frames 1700
  --every-frame ${gb_sc_cgbc_args})
gb_sc_cgb_test(cgb-c sameboy_frames_ds-objects-lcdc4
  "^frame 191 differs\n108: 4 pixels differ, the first at column 32: SameBoy \\$77BF, gb-c \\$184A\n(.|\n)*\n322 of 1700 frames differ, 2487 pixels in all"
  sameboy-compare frames --synthetic ds-objects-lcdc4 --frames 1700
  --every-frame ${gb_sc_cgbc_args})
# The noise ROMs in double speed start CH4 where H7 acts (docs/HACKS.md),
# which every CGB takes: built without GB_HACKS each must report the
# first difference measured without it, the E's. H3 and H8, the E's and
# the D's NR43 maps, do not reach the C, whose NR43 write is the DMG's.
foreach(entry IN ITEMS "ds:3031, frame 186" "rt:3039, frame 188")
  string(REGEX REPLACE ":.*" "" speed "${entry}")
  string(REGEX REPLACE "^[^:]*:" "" first "${entry}")
  set_property(TEST sameboy_audio_apu-noise-${speed}@cgb-c APPEND PROPERTY
    LABELS needs-hack)
  if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_audio_apu-noise-${speed}@cgb-c PROPERTIES
      PASS_REGULAR_EXPRESSION "^audio differs at change ${first}")
  endif()
endforeach()

# Step 18: the CGB-B, A and 0 against SameBoy's GB_MODEL_CGB_B, _A and
# _0 (docs/research/phase-15.md, "Step 18 as built"), the 0 from
# cgb0_boot.bin and the others from cgb_boot.bin. Every comparison of the
# E was run once on the three as well (the dossier records the result).
# These hold each one's boot ROM and handoff, and what they do apart from
# the C:
#
#   - dma-write, the CPU's write that meets the OAM DMA, where the B, and
#     the A and 0, each take their own;
#   - SameSuite's extra_length_clocking ROMs of CH1 to CH3 and its
#     channel_1_freq_change_timing-cgb0BC, and Mealybug's hdma_timing-C,
#     each traced from $0000 to its end;
#   - two differences from SameBoy, each held to its first entry: the
#     NR44 write that clocks CH4's length, which SameBoy leaves out, and
#     on the B the late stop of CH3 (H9, docs/HACKS.md);
#   - on the B, AGE's six ROMs it fails as SameBoy's B does (tests/roms),
#     Blargg's cpu_instrs, and phase 8's synthetic ROMs in each speed.
gb_rom_source_status(cgb0-boot-rom gb_sc_cgb0_boot_dir gb_sc_cgb0_boot_status)
set(gb_sc_cgbb_args --model cgb-b --boot-rom "${gb_sc_cgbd_boot_rom}")
set(gb_sc_cgba_args --model cgb-a --boot-rom "${gb_sc_cgbd_boot_rom}")
set(gb_sc_cgb0_args --model cgb-0
  --boot-rom "${gb_sc_cgb0_boot_dir}/cgb0_boot.bin")
foreach(model b a 0)
  set(args ${gb_sc_cgb${model}_args})
  list(GET args 3 boot_rom)
  gb_sc_cgb_test(cgb-${model} sameboy_power_on_ram "1/1 cases passed"
    test_power_on_ram "${boot_rom}" cgb-${model})
  foreach(mode dmg cgb)
    if(mode STREQUAL "dmg")
      set(kind checksum-zero)
    else()
      set(kind cgb)
    endif()
    set(dump post-boot-cgb${model}-${mode}.txt)
    set(test sameboy_post_boot_cgb${model}_${mode})
    gb_sc_cgb_test(cgb-${model} ${test} "identical to"
      "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
      -DSB_MODEL=cgb-${model} "-DBOOT_ROM=${boot_rom}" -DKIND=${kind}
      "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/${dump}"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${dump}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
    if(NOT gb_sc_cgb_missing)
      set_tests_properties(${test}@cgb-${model} PROPERTIES
        SKIP_REGULAR_EXPRESSION "skipped")
    endif()
  endforeach()
  foreach(kind checksum-zero checksum-nonzero cgb)
    gb_sc_cgb_test(cgb-${model} sameboy_compare_cgb-${model}_boot_rom_${kind}
      "^no divergence in 2300000 instructions"
      sameboy-compare compare --synthetic ${kind} --from 0000
      --max-instructions 2300000 ${args})
  endforeach()
  foreach(code 00 33zz 3302 3310)
    foreach(suffix "" -cgb)
      gb_sc_cgb_test(cgb-${model} sameboy_compare_licensee-${code}${suffix}
        "^no divergence in 1500 instructions"
        sameboy-compare compare --synthetic licensee-${code}${suffix}
        --max-instructions 1500 ${args})
    endforeach()
  endforeach()
  gb_sc_cgb_test(cgb-${model} sameboy_compare_dma-write
    "^no divergence in 4500000 instructions"
    sameboy-compare compare --synthetic dma-write --from 0000
    --max-instructions 4500000 ${args})
  # On the B, CH3's ROMs part from SameBoy at their first result, the
  # copy of NR52 after one write (H9), and CH4's on every model.
  set(entries
    "same-suite/apu/channel_1/channel_1_extra_length_clocking-cgb0B|1279685"
    "same-suite/apu/channel_1/channel_1_freq_change_timing-cgb0BC|1182488"
    "same-suite/apu/channel_2/channel_2_extra_length_clocking-cgb0B|1279685"
    "same-suite/apu/channel_3/channel_3_extra_length_clocking-cgb0|h9|1312658"
    "same-suite/apu/channel_3/channel_3_extra_length_clocking-cgbB|h9|1312756"
    "same-suite/apu/channel_4/channel_4_extra_length_clocking-cgb0B|nr44"
    "mealybug-tearoom-tests/dma/hdma_timing-C|3000000")
  if(model STREQUAL "b")
    list(APPEND entries
      "age-test-roms/lcd-align-ly/lcd-align-ly-cgbBC|2444017"
      "age-test-roms/speed-switch/spsw-ch2-lc-delay-cgbBCE|1373540"
      "age-test-roms/speed-switch/caution/spsw-interrupts-cgbBC|1201238"
      "age-test-roms/speed-switch/spsw-tima-cgbBC|1209917"
      "age-test-roms/stat-mode/stat-mode-dmgC-cgbBC|2220772"
      "age-test-roms/stat-mode/stat-mode-ncmBC|2221416")
  endif()
  set(late 0) # the 0's boot ROM is 79 instructions longer
  if(model STREQUAL "0")
    set(late 79)
  endif()
  math(EXPR first "1167625 + ${late}")
  foreach(entry IN LISTS entries)
    string(REPLACE "|" ";" entry "${entry}")
    list(GET entry 0 rom)
    list(GET entry 1 differs)
    list(GET entry -1 count)
    get_filename_component(name "${rom}" NAME)
    if(differs STREQUAL "nr44" OR (differs STREQUAL "h9"
        AND model STREQUAL "b" AND GB_HACKS))
      set(pass "^divergence at entry ${first}:")
    else()
      if(count LESS 3000000)
        math(EXPR count "${count} + ${late}")
      endif()
      set(pass "^no divergence in ${count} instructions")
    endif()
    gb_sc_cgb_test(cgb-${model} sameboy_compare_${name} "${pass}"
      sameboy-compare compare --rom "${gb_sc_roms_dir}/${rom}.gb"
      --from 0000 --max-instructions 3000000 ${args})
    if(differs STREQUAL "h9" AND model STREQUAL "b")
      set_property(TEST sameboy_compare_${name}@cgb-b APPEND PROPERTY
        LABELS needs-hack)
    endif()
  endforeach()
  # Its first NR44 write that empties CH4's counter with length disabled;
  # built without that clock the ROM shows no difference in 700 frames.
  set(first 81728)
  if(model STREQUAL "0")
    set(first 82068)
  endif()
  gb_sc_cgb_test(cgb-${model} sameboy_audio_apu-noise
    "^audio differs at change ${first}, frame 239"
    sameboy-compare audio --synthetic apu-noise --frames 700 ${args})
endforeach()
gb_sc_cgb_test(cgb-b sameboy_compare_cpu_instrs
  "^no divergence in 100000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000 ${gb_sc_cgbb_args})
foreach(entry IN ITEMS apu-pulse:780 apu-pulse-ds:780 apu-wave:450
    apu-wave-ds:450 apu-mix:360 apu-mix-ds:360 apu-div:380 apu-div-ds:300)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  gb_sc_cgb_test(cgb-b sameboy_audio_${rom}
    "^no difference in ${frames} frames"
    sameboy-compare audio --synthetic ${rom} --frames ${frames}
    ${gb_sc_cgbb_args})
endforeach()

# CH1's sweep and the NRx4 writes beside a duty step, on each CGB
# (apu_rom.h, apu-sweep and apu-nrx4; docs/research/phase-15.md, "Step
# 17 as built"). After a round trip SameBoy stamps
# CH1's stop by the sweep one sample, 2 clocks, later, which no read of
# NR52 sees: that ROM is compared by trace, not by audio.
foreach(model e d c)
  if(model STREQUAL "e")
    set(args ${gb_sc_cgb_args})
  elseif(model STREQUAL "d")
    set(args ${gb_sc_cgbd_args})
  else()
    set(args ${gb_sc_cgbc_args})
  endif()
  foreach(speed IN ITEMS "" -ds)
    gb_sc_cgb_test(cgb-${model} sameboy_audio_apu-sweep${speed}
      "^no difference in 570 frames"
      sameboy-compare audio --synthetic apu-sweep${speed} --frames 570
      ${args})
  endforeach()
  gb_sc_cgb_test(cgb-${model} sameboy_compare_apu-sweep-rt
    "^no divergence in 4000000 instructions"
    sameboy-compare compare --synthetic apu-sweep-rt --from 0000
    --max-instructions 4000000 ${args})
  # The NRx4 ROMs, which H6 answers (docs/HACKS.md); without GB_HACKS,
  # each at the first difference measured without it, but the C's after
  # a round trip, whose writes never meet the C's odd countdown.
  set(entries ":3032, frame 186" "-ds:3058, frame 189"
    "-rt:3039, frame 189")
  if(model STREQUAL "c")
    set(entries ":3033, frame 186" "-ds:3058, frame 189" "-rt:")
  endif()
  foreach(entry IN LISTS entries)
    string(REGEX REPLACE ":.*" "" speed "${entry}")
    string(REGEX REPLACE "^[^:]*:" "" first "${entry}")
    gb_sc_cgb_test(cgb-${model} sameboy_audio_apu-nrx4${speed}
      "^no difference in 300 frames"
      sameboy-compare audio --synthetic apu-nrx4${speed} --frames 300
      ${args})
    if(first STREQUAL "")
      continue()
    endif()
    set_property(TEST sameboy_audio_apu-nrx4${speed}@cgb-${model}
      APPEND PROPERTY LABELS needs-hack)
    if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
      set_tests_properties(sameboy_audio_apu-nrx4${speed}@cgb-${model}
        PROPERTIES PASS_REGULAR_EXPRESSION "^audio differs at change ${first}")
    endif()
  endforeach()
endforeach()

# The local programs (docs/research/phase-15.md, D22, "Step 20 as built"),
# from power-on on the CGB-E, the picture as 15-bit colours: named by their
# SHA-256, skipped without GB_LOCAL_ROMS (AGENTS.md, rule 10) and checked
# on the maintainer's machine.
if(GB_LOCAL_ROMS STREQUAL "")
  set(gb_sc_cgb_local "GB_LOCAL_ROMS-is-not-set")
else()
  set(gb_sc_cgb_local "${GB_LOCAL_ROMS}")
endif()

# The gate's game, on the picture and the sound, with a script that plays
# it (scripts/cgb-super-mario-bros-deluxe.txt, with its plan). The audio
# test also holds the number of the APU's changes and their hash, read in
# the run whose frames were looked at: a script whose presses miss gives
# others. The script is loaded over a synthetic ROM too, so a line the tool
# refuses is seen where the game is missing.
set(gb_sc_cgb_script --input-file
  "${CMAKE_CURRENT_SOURCE_DIR}/scripts/cgb-super-mario-bros-deluxe.txt")
set(gb_sc_cgb_game
  --rom "${gb_sc_cgb_local}/Super Mario Bros. Deluxe (Europe) (Rev 2).gbc"
  --rom-sha256
  c06af1a1c2a804e4169fd9bfd6eee7073545d88c97febc96c345dd10efd77547
  --frames 6000 ${gb_sc_cgb_script})
gb_sc_cgb_test(cgb-e sameboy_script_super_mario_bros_deluxe
  "^no difference in 1 frames"
  sameboy-compare frames --synthetic cgb --frames 1 ${gb_sc_cgb_script}
  ${gb_sc_cgb_args})
gb_sc_cgb_test(cgb-e sameboy_frames_super_mario_bros_deluxe
  "^no difference in 6000 frames"
  sameboy-compare frames ${gb_sc_cgb_game} ${gb_sc_cgb_args})
string(CONCAT gb_sc_cgb_game_audio "^no difference in 6000 frames\r?\n"
  "SameBoy: 330308 changes, hash D579DBDF89F8F26B\r?\n")
gb_sc_cgb_test(cgb-e sameboy_audio_super_mario_bros_deluxe
  "${gb_sc_cgb_game_audio}"
  sameboy-compare audio ${gb_sc_cgb_game} ${gb_sc_cgb_args})
set_property(TEST sameboy_frames_super_mario_bros_deluxe@cgb-e
  sameboy_audio_super_mario_bros_deluxe@cgb-e
  APPEND PROPERTY LABELS local)

# The held-out programs (D25), on the picture alone and with no input:
# disabled until the phase's closing, as gb_rom_test()'s held-out tests
# are. Their frame counts were chosen on SameBoy alone; gb-c has not run
# them on a CGB.
function(gb_sc_cgb_held_out name file sha frames)
  gb_sc_cgb_test(cgb-e sameboy_frames_${name}
    "^no difference in ${frames} frames"
    sameboy-compare frames --rom "${gb_sc_cgb_local}/${file}"
    --rom-sha256 ${sha} --frames ${frames} ${gb_sc_cgb_args})
  set_property(TEST sameboy_frames_${name}@cgb-e APPEND PROPERTY
    LABELS local held-out)
  if(GB_ACTIVE_PHASE EQUAL 15 AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(sameboy_frames_${name}@cgb-e PROPERTIES
      DISABLED TRUE)
  endif()
  set(gb_sc_cgb_tests ${gb_sc_cgb_tests} PARENT_SCOPE)
endfunction()
gb_sc_cgb_held_out(prehistorik_man "Prehistorik Man (USA, Europe).gb"
  b81ff42ea4168aed1f8da3b36a61d1c6d6d6a646268aebee0a7c75dc1c26814e 9000)
gb_sc_cgb_held_out(demotronic "test/mb-dtrnc.gbc"
  72c96a1a488e29c031cc4e3dd69537fdc29f4d547790da0965b5675b32d9ae30 18000)
gb_sc_cgb_held_out(gbvideoplayer "test/video/video.gbc"
  24c5f7f835074ba86438c265a9cd88d3678d0e40b56888ee73f356da51e9bd27 4000)
gb_sc_cgb_held_out(gbvideoplayer2 "test/mezase.gbc"
  260cb096e102230b607688cf2d25cbe9bb9e06f4de5bce9bff4ec5d5aa34d47d 5600)

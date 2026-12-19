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
# mid-line; the DMG ROMs that write a register mid-line are step 7's, a
# CGB's write landings. The frame counts are the DMG-B's, past the boot
# ROM's 190 frames.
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
# with nothing written mid-line (step 6; review of PR #269, B1): held
# below to its first difference, SCX % 8 = 4.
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
# 0 with SCX % 8 > 0, both step 7's (CGB writes in mode 3 and the
# fetcher's cases): each is held below to the first difference it shows
# now. The frame counts are the DMG-B's. Step 6's line (the locks, the
# first line after the LCD turns on, the window comparator holding the
# fetcher at WX = 0 and a CGB's map column) made cgb-window-wx0-1 show no
# difference and moved three of those first differences later:
# cgb-window-sweep-8 from frame 358 to 862, and line 0 of
# cgb-objects-lcdc3 and -scy. cgb-window-wx0-static, the window at WX = 0
# against every SCX % 8 with only OBP1 written, is held to its first
# difference too, SCX % 8 = 4 (review of PR #269, B1): step 7 starts
# from it.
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

# The third step landed the CGB-E (D17). What stays pending is each
# comparison that reaches a mechanism of a later step, held to the first
# difference it reports now, so that anything else turns it red:
#
#   - cpu_instrs writes KEY1 and runs STOP, the speed switch (step 12):
#     SameBoy runs on, gb-c's CPU stops.
#   - step 4's synthetic ROMs that write a register in mode 3 or start
#     the window at WX = 0 with SCX % 8 > 0 (step 7).
#
# The boot ROM from $0000 diverged where it starts a general transfer at
# $020C (HDMA5, $FF55), which holds the CPU for 612 clocks: the fifth step
# runs it, and no comparison of the boot ROM diverges now.
#
# cgb-acid2 was disabled until step 4, which gives a CGB's frame with the
# LCD off SameBoy's white, $7FFF, and the palettes and attributes that
# draw the rest: its 450 frames, the boot ROM's included, show no
# difference (docs/research/phase-15.md, step 4).
set(gb_sc_cgb_pending
  "sameboy_compare_cpu_instrs@cgb-e|^divergence at entry 1668686: missing"
  "sameboy_frames_cgb-objects-lcdc0-1@cgb-e|^frame 191 differs\n 72: 1 pixels differ, the first at column 43: SameBoy \\$06B7, gb-c \\$4A9C"
  "sameboy_frames_cgb-objects-lcdc0-2@cgb-e|^frame 191 differs\n107: 2 pixels differ, the first at column 83: SameBoy \\$2A5A, gb-c \\$25A7"
  "sameboy_frames_cgb-objects-lcdc0-3@cgb-e|^frame 191 differs\n 76: 1 pixels differ, the first at column 66: SameBoy \\$4A94, gb-c \\$3304"
  "sameboy_frames_cgb-objects-lcdc1-1@cgb-e|^frame 191 differs\n 77: 1 pixels differ, the first at column 44: SameBoy \\$610C, gb-c \\$0146"
  "sameboy_frames_cgb-objects-lcdc1-2@cgb-e|^frame 191 differs\n 73: 1 pixels differ, the first at column 50: SameBoy \\$78CE, gb-c \\$54E1"
  "sameboy_frames_cgb-objects-lcdc1-3@cgb-e|^frame 191 differs\n 72: 1 pixels differ, the first at column 60: SameBoy \\$0675, gb-c \\$5CED"
  "sameboy_frames_cgb-objects-lcdc3@cgb-e|^frame 191 differs\n 78: 3 pixels differ, the first at column 58: SameBoy \\$61CA, gb-c \\$3D3F"
  "sameboy_frames_cgb-objects-scy@cgb-e|^frame 191 differs\n  0: 4 pixels differ, the first at column 74: SameBoy \\$3CAB, gb-c \\$1800"
  "sameboy_frames_cgb-objects-tall@cgb-e|^frame 191 differs\n 52: 1 pixels differ, the first at column 9: SameBoy \\$3CAB, gb-c \\$6E3F"
  "sameboy_frames_cgb-objects-window-1@cgb-e|^frame 191 differs\n110: 1 pixels differ, the first at column 89: SameBoy \\$06B7, gb-c \\$5423"
  "sameboy_frames_cgb-objects-window-2@cgb-e|^frame 191 differs\n 72: 1 pixels differ, the first at column 42: SameBoy \\$5423, gb-c \\$610C"
  "sameboy_frames_cgb-window-lcdc5-1@cgb-e|^frame 192 differs\n 16: 8 pixels differ, the first at column 91: SameBoy \\$6180, gb-c \\$6A18"
  "sameboy_frames_cgb-window-sweep-8@cgb-e|^frame 862 differs\n 16: 3 pixels differ, the first at column 0: SameBoy \\$0146, gb-c \\$6F27"
  "sameboy_frames_cgb-window-wx-1@cgb-e|^frame 526 differs\n 16: 71 pixels differ, the first at column 89: SameBoy \\$69CE, gb-c \\$334E"
  "sameboy_frames_cgb-window-wx-conflict-1@cgb-e|^frame 191 differs\n 23: 1 pixels differ, the first at column 159: SameBoy \\$6A18, gb-c \\$69CE"
  "sameboy_frames_cgb-window-wx0-static@cgb-e|^frame 194 differs\n 16: 3 pixels differ, the first at column 0: SameBoy \\$0146, gb-c \\$6F27"
  "sameboy_frames_window-wx0-static@cgb-e|^frame 193 differs\n 16: 3 pixels differ, the first at column 0: SameBoy \\$7FFF, gb-c \\$0000")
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

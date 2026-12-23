# Phase 13: the SGB and the SGB2 against SameBoy's
# GB_MODEL_SGB_NTSC_NO_SFC and GB_MODEL_SGB2_NO_SFC.
#
# docs/research/phase-13.md, D5, D6, D12, D22 and "Test lists": both cores
# run as the model (--model sgb or sgb2) with its boot ROM, SameBoy as its
# _NO_SFC model, the Game Boy side alone, as gb-c's core is (D12, amended;
# tools/sameboy-compare/sameboy_side.c). What this list holds is the part
# of the gate the bench of earlier phases already judges:
#
#   - the power-on RAM of each (M2; the SGB2's WRAM is its own, D22);
#   - each boot ROM from $0000, with a zero and a non-zero header
#     checksum, as phases 4 and 12 did for the DMG-B and the MGB;
#   - Blargg's cpu_instrs from the $0100 handoff on the SGB;
#   - phase 5's synthetic OAM sweeps on both: the SGB2's OAM corruption
#     reads differ from the DMG-B's and the SGB's do not (M3; D22).
#
# The second step (D17) landed the three models in the core, with the
# post-boot dumps of both, regenerated here from SameBoy and compared as
# the DMG-B's and the MGB's are (check_dump.cmake); test_post_boot holds
# gb_reset() to them and test_boot_handoff@sgb, @sgb-pal and @sgb2
# (CMakeLists.txt) to gb-c's own run of each boot ROM. The third step
# landed the SGB2's OAM corruption reads (M3, i), which the read sweeps
# here hold: each of its three formulas turns one of them red when it is
# taken out (docs/research/phase-13.md, "Step 3 as built").
#
# The fourth step made the ICD interface live (D7), and the bench its
# host on both cores ("Step 4 as built"): `frames` on an SGB model compares
# the picture the interface hands over, a pixel at the column and row the
# two resets count and a frame at the 144th horizontal reset, and a run
# with an input script drives P10-P13 with GB_icd_set_joyp() on SameBoy
# and gb_icd_set_joyp() on gb-c (tools/common/script.h). Registered here:
#
#   - the joypad through the host: joypad-dispatch-select, the interrupt
#     on a falling line, running and halted; joypad-select, the lines
#     after every selection change, with no switch delay; stop-wake;
#   - the picture on the synthetic ROMs of earlier phases that already
#     agree: the window's WX and WY ROMs, objects-scy, LCDC.2, .3, .4 and
#     .6 in mode 3, and the OAM DMA against the PPU.
#
# The third step's second part landed M3's cases a, b and e, and with them
# the picture on the synthetic ROMs that differed until then ("Step 3b as
# built"): palette and LCDC writes in mode 3 (palette-*, objects-bgp,
# -obp0, -obp1, objects-lcdc0-*, -lcdc1-*, objects-tall), the window
# started a pixel late or turned off (window-sweep-*, window-lcdc5-*,
# objects-window-*), and icd-lcd-off, the LCD turned off at every M-cycle
# of a line.
# The third part landed the SGB's frame, which its count of lines ends
# ("Step 3 as built, third part"): from it on the frame comparison also
# compares the frames each core ends, and icd-lcd-wait sweeps those an SGB
# ends with the LCD off, at the write that turns it off and at the one
# that turns it on.
# The sixth step's first part brought the composed 256x224 picture
# (`picture`, below); D13's ROMs and the commercial ones follow.
#
# The instruction counts are the DMG-B's budgets. A missing ROM or boot
# ROM exits 77 (skipped).
#
# Included twice by CMakeLists.txt: with SameBoy built, and with
# gb_sc_sgb_missing set when it was not downloaded, where every test is
# listed and skipped as the DMG-B's are.
gb_rom_source_status(game-boy-test-roms gb_sc_roms_dir gb_sc_roms_status)
set(gb_sc_sgb_tests "")

# Registers one comparison on an SGB model: the model, the test's name,
# the output that passes it, then the command and its arguments.
function(gb_sc_sgb_test model name pass)
  if(gb_sc_sgb_missing)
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
    LABELS phase13 sameboy-compare gate model-${model})
  set(gb_sc_sgb_tests ${gb_sc_sgb_tests} ${name}@${model} PARENT_SCOPE)
endfunction()

foreach(model sgb sgb2)
  gb_rom_source_status(${model}-boot-rom gb_sc_sgb_boot_dir
                       gb_sc_sgb_boot_status)
  set(gb_sc_sgb_boot_rom "${gb_sc_sgb_boot_dir}/${model}_boot.bin")
  set(gb_sc_sgb_args --model ${model} --boot-rom "${gb_sc_sgb_boot_rom}")

  gb_sc_sgb_test(${model} sameboy_power_on_ram "1/1 cases passed"
    test_power_on_ram "${gb_sc_sgb_boot_rom}" ${model})
  foreach(kind zero nonzero)
    set(gb_sc_sgb_dump post-boot-${model}-checksum-${kind}.txt)
    gb_sc_sgb_test(${model} sameboy_post_boot_${model}_checksum_${kind}
      "identical to"
      "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
      -DSB_MODEL=${model} "-DBOOT_ROM=${gb_sc_sgb_boot_rom}"
      -DKIND=checksum-${kind}
      "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/${gb_sc_sgb_dump}"
      "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/${gb_sc_sgb_dump}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
    if(NOT gb_sc_sgb_missing)
      set_tests_properties(sameboy_post_boot_${model}_checksum_${kind}@${model}
        PROPERTIES SKIP_REGULAR_EXPRESSION "skipped")
    endif()
    gb_sc_sgb_test(${model} sameboy_compare_${model}_boot_rom_checksum_${kind}
      "^no divergence in 2300000 instructions"
      sameboy-compare compare --synthetic checksum-${kind} --from 0000
      --max-instructions 2300000 ${gb_sc_sgb_args})
  endforeach()
  if(model STREQUAL "sgb")
    gb_sc_sgb_test(sgb sameboy_compare_cpu_instrs
      "^no divergence in 100000000 instructions"
      sameboy-compare compare
      --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
      --max-instructions 100000000 ${gb_sc_sgb_args})
  endif()
  # The joypad through the ICD interface's lines (D7).
  gb_sc_sgb_test(${model} sameboy_compare_joypad-dispatch-select
    "^no divergence in 3000 instructions"
    sameboy-compare compare --synthetic joypad-dispatch-select
    --max-instructions 3000
    --input ld-b-b:a:press --input ld-c-c:a:release
    --input 100000:down:press --input 150000:down:release
    --input 200000:start:press ${gb_sc_sgb_args})
  gb_sc_sgb_test(${model} sameboy_compare_joypad-select
    "^no divergence in 3000 instructions"
    sameboy-compare compare --synthetic joypad-select
    --max-instructions 3000
    --input ld-b-b:a:press --input ld-b-b:left:press
    --input ld-b-b:start:press --input ld-b-b:start:release
    --input ld-b-b:left:release --input ld-b-b:left:press ${gb_sc_sgb_args})
  gb_sc_sgb_test(${model} sameboy_compare_stop-wake
    "^no divergence in 30000 instructions"
    sameboy-compare compare --synthetic stop-wake --max-instructions 30000
    --input 20001:a:press --input 60000:a:release
    --input 123457:a:press --input 200000:a:release
    --input 300003:a:press ${gb_sc_sgb_args})
  # The picture the ICD interface hands over (D7).
  foreach(rom IN ITEMS window-wx-1 window-wx-2 window-wx-3 window-wx-4
          window-wy-1 window-wy-2 window-wy-3
          window-wx-conflict-1 window-wx-conflict-2
          window-wx0-1 window-wx0-2 window-wx0-3
          objects-scy objects-lcdc2 objects-lcdc3 objects-lcdc4 objects-lcdc6
          palette-bgp-1 palette-bgp-2 palette-bgp-window
          objects-bgp objects-obp0 objects-obp1
          objects-lcdc0-1 objects-lcdc0-2 objects-lcdc0-3 objects-tall
          objects-lcdc1-1 objects-lcdc1-2 objects-lcdc1-3
          objects-lcdc1-e14 objects-lcdc1-e15 objects-lcdc1-e16
          objects-lcdc1-e17 objects-lcdc1-e18 objects-lcdc1-e19
          objects-lcdc1-e20 objects-lcdc1-p21 objects-lcdc1-p22
          objects-lcdc1-p23 objects-lcdc1-p24 objects-lcdc1-p25
          objects-lcdc1-p26 objects-lcdc1-p27 objects-lcdc1-p28
          objects-lcdc1-p29 objects-lcdc1-p30
          window-sweep-8 window-sweep-9 window-sweep-10 window-sweep-11
          window-lcdc5-1 window-lcdc5-2 window-lcdc5-3 window-lcdc5-4
          window-lcdc5-5 window-lcdc5-6
          objects-window-1 objects-window-2 objects-window-wx
          objects-window-lcdc5)
    gb_sc_sgb_test(${model} sameboy_frames_${rom}
      "^no difference in 1700 frames"
      sameboy-compare frames --synthetic ${rom} --frames 1700
      ${gb_sc_sgb_args})
  endforeach()
  gb_sc_sgb_test(${model} sameboy_frames_icd-lcd-off
    "^no difference in 400 frames"
    sameboy-compare frames --synthetic icd-lcd-off --frames 400
    ${gb_sc_sgb_args})
  gb_sc_sgb_test(${model} sameboy_frames_icd-lcd-wait
    "^no difference in 700 frames"
    sameboy-compare frames --synthetic icd-lcd-wait --frames 700
    ${gb_sc_sgb_args})
  foreach(rom IN LISTS gb_sc_dma_ppu_roms)
    gb_sc_sgb_test(${model} sameboy_frames_${rom}
      "^no difference in 520 frames"
      sameboy-compare frames --synthetic ${rom} --frames 520
      ${gb_sc_sgb_args})
  endforeach()
  # The composed picture (D12; "Step 6 as built, first part"): SameBoy's
  # HLE model against the core with the Super Game Boy library, 256x224
  # colours a frame from the 210th on, the first the console shows (D20).
  # The console holds the CPU for 106 frames first, so a ROM is 106 frames
  # behind its `frames` run. One ROM of each kind that draws all four
  # shades, and icd-lcd-wait for the frames with no whole picture.
  foreach(rom IN ITEMS palette-bgp-1 objects-obp0 window-lcdc5-1)
    gb_sc_sgb_test(${model} sameboy_picture_${rom}
      "^no difference in 500 frames"
      sameboy-compare picture --synthetic ${rom} --frames 500
      ${gb_sc_sgb_args})
  endforeach()
  gb_sc_sgb_test(${model} sameboy_picture_icd-lcd-wait
    "^no difference in 800 frames"
    sameboy-compare picture --synthetic icd-lcd-wait --frames 800
    ${gb_sc_sgb_args})
  # The library's commands, a ROM for each group (D13;
  # tools/sameboy-compare/sgb_rom.c), run to the end of its packets.
  foreach(rom_frames IN ITEMS sgb-palettes:300 sgb-attributes:470
      sgb-mask:470 sgb-transfers:450 sgb-border:680 sgb-title-zelda:270
      sgb-title-kirby:270 sgb-title-none:270)
    string(REPLACE ":" ";" rom_frames "${rom_frames}")
    list(GET rom_frames 0 rom)
    list(GET rom_frames 1 frames)
    # Both sides start with the library's default border (D37), SameBoy
    # handed gb-c's. sgb-palettes sends none, so its last frame still has
    # it, and that frame's digest is pinned: with a black frame on both
    # sides the pictures would still match, and the digest would not.
    set(last "")
    if(rom STREQUAL "sgb-palettes")
      set(last ", last frame 96004978ce095be8")
    endif()
    gb_sc_sgb_test(${model} sameboy_picture_${rom}
      "^no difference in ${frames} frames${last}"
      sameboy-compare picture --synthetic ${rom} --frames ${frames}
      ${gb_sc_sgb_args})
  endforeach()
  # A known difference between SameBoy's two SGB models (phase-13.md,
  # "Step 6 as built, first part"): a line cut short by turning the LCD
  # off. Pinned to its first frame, so a change that moves it or removes
  # it shows.
  gb_sc_sgb_test(${model} sameboy_picture_icd-lcd-off "^frame 214 differs"
    sameboy-compare picture --synthetic icd-lcd-off --frames 500
    ${gb_sc_sgb_args})
  # The OAM sweeps on both: the SGB2 has reads of its own, and the SGB
  # reads as the DMG-B, which they hold too (M3, i).
  foreach(rom IN LISTS gb_sc_oam_bug_synthetic_roms)
    gb_sc_sgb_test(${model} sameboy_compare_${rom}
      "^no divergence in ${gb_sc_oam_bug_synthetic_instructions} instructions"
      sameboy-compare compare --synthetic ${rom}
      --max-instructions ${gb_sc_oam_bug_synthetic_instructions}
      ${gb_sc_sgb_args})
  endforeach()
endforeach()

# The borrowed border (D25): the one the player's loop borrows for a model
# that is not an SGB, with the SGB's boot ROM and with none, is the one
# SameBoy borrows for its DMG-B, around the screen; and neither borrows
# one for a ROM that sends none or that declares no SGB functions
# (tools/sameboy-compare/border_main.c).
gb_rom_source_status(sgb-boot-rom gb_sc_sgb_boot_dir gb_sc_sgb_boot_status)
foreach(rom_pass IN ITEMS "sgb-border:no difference in the borrowed border"
    "sgb-palettes:no border borrowed by either"
    "sgb-title-zelda:no border borrowed by either")
  string(REPLACE ":" ";" rom_pass "${rom_pass}")
  list(GET rom_pass 0 rom)
  list(GET rom_pass 1 pass)
  gb_sc_sgb_test(sgb sameboy_border_${rom} "${pass}"
    sameboy-border "${gb_sc_sgb_boot_dir}/sgb_boot.bin" ${rom})
endforeach()
# And on a CGB, for a game with both functions (docs/research/phase-15.md,
# the addendum of D16, P5).
gb_sc_sgb_test(sgb sameboy_border_sgb-border-dual_cgb-e
  "no difference in the borrowed border"
  sameboy-border "${gb_sc_sgb_boot_dir}/sgb_boot.bin" sgb-border-dual cgb-e)

# The gate's five commercial ROMs (D24), each from power-on with an input
# script that plays it (scripts/sgb-*.txt, each with its plan): the
# composed picture of every frame against SameBoy's HLE SGB, border and
# palettes included, the default border of the start among them. Local ROMs named by their SHA-256, skipped without
# GB_LOCAL_ROMS (AGENTS.md, rule 10); the frame counts were fixed on the
# maintainer's machine ("Closing review").
if(GB_LOCAL_ROMS STREQUAL "")
  set(gb_sc_sgb_local "GB_LOCAL_ROMS-is-not-set")
else()
  set(gb_sc_sgb_local "${GB_LOCAL_ROMS}")
endif()
function(gb_sc_sgb_local_picture name file sha frames digest)
  # The digest is of the last frame, the one a person looked at to see the
  # script had the game in play: a script whose presses miss ends on
  # another picture. A sixth argument, held-out, makes it one of the
  # phase's held-out tests: disabled while the phase was developed, as
  # gb_rom_test()'s are, and a gate test since it closed. The script is also loaded over a synthetic ROM,
  # so a line the tool refuses is seen where the game is missing.
  string(REPLACE "_" "-" script "${name}")
  gb_sc_sgb_test(sgb sameboy_script_${name} "^no difference in 1 frames"
    sameboy-compare picture --model sgb
    --boot-rom "${gb_sc_sgb_boot_dir}/sgb_boot.bin"
    --synthetic sgb-border --frames 1
    --input-file "${CMAKE_CURRENT_SOURCE_DIR}/scripts/sgb-${script}.txt")
  gb_sc_sgb_test(sgb sameboy_picture_${name}
    "^no difference in ${frames} frames, last frame ${digest}"
    sameboy-compare picture --model sgb
    --boot-rom "${gb_sc_sgb_boot_dir}/sgb_boot.bin"
    --rom "${gb_sc_sgb_local}/${file}" --rom-sha256 ${sha}
    --frames ${frames}
    --input-file "${CMAKE_CURRENT_SOURCE_DIR}/scripts/sgb-${script}.txt")
  set_property(TEST sameboy_picture_${name}@sgb APPEND PROPERTY
    LABELS local ${ARGN})
  if("held-out" IN_LIST ARGN AND GB_ACTIVE_PHASE EQUAL 13
     AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(sameboy_picture_${name}@sgb PROPERTIES
      DISABLED TRUE)
  endif()
  set(gb_sc_sgb_tests ${gb_sc_sgb_tests} PARENT_SCOPE)
endfunction()
gb_sc_sgb_local_picture(donkey_kong
  "Donkey Kong (World) (Rev 1) (SGB Enhanced).gb"
  b490c89efe718633b07381def66ce0ed58a5075aabe40c6e644baf2b408a76f4 6000
  611a259d3427b52c)
gb_sc_sgb_local_picture(kirby_dream_land_2
  "Kirby's Dream Land 2 (USA, Europe) (SGB Enhanced).gb"
  08ddc36709d551b6c2b768e8280e0213ebe89a5088b34e1cc6c0e14977b8e312 6000
  3aabe5c7dc3162d6)
gb_sc_sgb_local_picture(pokemon_azul
  "Pokemon - Edicion Azul (Spain) (SGB Enhanced).gb"
  31317f74fed2935dfc5fbb6ada766cf8515949c85c6c6e8d32d0f752b85b8f9e 8000
  f05bedb79f400756)
gb_sc_sgb_local_picture(wario_blast
  "Wario Blast Featuring Bomberman! (USA, Europe) (SGB Enhanced).gb"
  1af2d4b29552fb2cf141955e1d77f8dd99e856b1f04fbff5240d5a1c3c2c41bf 6000
  f04f5f568ab1e7d0)
gb_sc_sgb_local_picture(tetris
  "Tetris (W) (V1.1) [!].gb"
  0d6535aef23969c7e5af2b077acaddb4a445b3d0df7bf34c8acef07b51b015c3 6000
  6151b429fb9bd729)

# The held-out six (D24), run at closing ("Held-out run") and gate tests
# since: each matched
# SameBoy on its first run, with no input, with phase 10's generic script
# and with the script registered here, which plays it. Street Fighter II
# crosses three changes of border and Space Invaders one.
gb_sc_sgb_local_picture(marios_picross
  "Mario's Picross (USA, Europe) (SGB Enhanced).gb"
  0d479d68a4ac800ab9fde8b3db016af718c13a979163b3eb34b00af96550cd3e 7500
  ebc9c35c3c5f3757
  held-out)
gb_sc_sgb_local_picture(street_fighter_ii
  "Street Fighter II (USA, Europe) (Rev 1) (SGB Enhanced).gb"
  8730c69cb2aa82260ac07257e0e29d61f598de2f8fa3e65da1d694790fa5db16 20000
  77eeb97024bbe66a
  held-out)
gb_sc_sgb_local_picture(killer_instinct
  "Killer Instinct (USA, Europe) (SGB Enhanced).gb"
  4a091956a579de541aa2eef831e6d0c07d8324255cff7cc889c8ed9b70847769 6000
  cdd168c3c4192fc8
  held-out)
gb_sc_sgb_local_picture(mega_man_v
  "Mega Man V (Europe) (SGB Enhanced).gb"
  8afe020205dedf6834a418d17d34cc045044daf3dc35af33081628b2daaaeec3 6000
  3663a85bc99a3f3d
  held-out)
gb_sc_sgb_local_picture(mole_mania
  "Mole Mania (USA, Europe) (SGB Enhanced).gb"
  1c8b436fa73bf7f7053858c3a75f8c3995f22d7b3fdc2f232f54984f1e0d8401 6000
  16587dad22bbd392
  held-out)
gb_sc_sgb_local_picture(space_invaders
  "Space Invaders (Europe) (SGB Enhanced).gb"
  60abd0f2509c1a40132a9a18abf8c7a7f1ef33ebfc5da22d4fcec2901a8d1a73 6000
  dac4650828036606
  held-out)

# The SGB on a PAL Super NES runs the SGB's boot ROM and differs from it
# only in its rate, which nothing in the core reads but the cartridge
# clocks: one trace of the boot ROM holds that to SameBoy's PAL model.
gb_rom_source_status(sgb-boot-rom gb_sc_sgb_boot_dir gb_sc_sgb_boot_status)
foreach(kind zero nonzero)
  gb_sc_sgb_test(sgb-pal sameboy_compare_sgb-pal_boot_rom_checksum_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic checksum-${kind} --from 0000
    --max-instructions 2300000 --model sgb-pal
    --boot-rom "${gb_sc_sgb_boot_dir}/sgb_boot.bin")
endforeach()

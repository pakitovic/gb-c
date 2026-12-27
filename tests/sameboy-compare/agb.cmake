# Phase 16: the AGB-A against SameBoy's GB_MODEL_AGB_A (docs/research/
# phase-16.md, D8), from cgb_agb_boot.bin (tests/roms/bootroms.cmake).
# Included after cgb.cmake, whose gb_sc_cgb_test() it registers with.
#
# Step 2, the boot ROM and the state it leaves (M1):
#
#   - the power-on RAM and the two post-boot dumps, which test_post_boot
#     holds gb_reset() to;
#   - the boot ROM from $0000 with a DMG and a CGB cartridge, and with a
#     CGB one the AGB-0's too, which runs on the same model (D2);
#   - the handoff's DIV after each kind of licensee comparison, without a
#     boot ROM on gb-c's side;
#   - dispatch-vector from the same handoff: the clock at which its first
#     HALT wakes, as a line's mode 2 starts, pins the PPU's dot, which
#     SameBoy's dump does not carry; and dispatch-vector-cgb, since the
#     boot ROM's CGB path hands over on another line;
#   - Blargg's cpu_instrs from the $0100 handoff;
#   - whichboot, which prints the registers, LY and DIV at the handoff, by
#     its picture from each boot ROM.
#
# Step 3: the gbc-hw-tests ROMs that fail against a Game Boy Advance SP's
# dump as SameBoy's AGB does (tests/roms/gbc-hw-tests.cmake), from the
# handoff to where each ROM ends, or for 8,000,000 instructions, so that
# their EXPECT fail stays SameBoy's failure. Not the five of the SP's TAC
# glitch: SameBoy has none and gb-c has the GBA's since step 7, so they are
# held to their bytes in gbc-hw-tests.cmake. And
# joy_interrupt_manual_delay, with the button its ROM waits for, held to
# where SameBoy parts from the hardware and gb-c: it takes the joypad
# interrupt right after the write to P1 that asks for it, with no filter
# on the lines (docs/research/phase-6.md, D16).
#
# Step 4, the APU (M3): ROMs that read wave RAM while CH3 plays, which an
# AGB answers with $FF. Blargg's two and SameSuite's three are written for
# a CGB, so none passes on an AGB, SameBoy's or gb-c's; what is checked is
# that both fail them alike, to where each SameSuite ROM ends.
#
# Step 5, the digital mix (M2): what the mixer sees, change by change, the
# bias and the mask of DACs included, on Blargg's cgb_sound singles and on
# the synthetic ROMs of the APU. apu-wave is left out, since what it meets
# on an AGB stays different by decision: CH3 stopped by its length ("Step 4
# as built"). apu-noise is held to where it parts since step 10 (below).
# Step 6, the DMA and the repeated frame (M5, M7): the CGB-E's synthetic
# ROMs of steps 9, 10, 14 and 21 of phase 15 (cgb.cmake), at both speeds.
# Nothing may differ, but for hdma-lcd-off since step 8 (below). dma-write
# shows the byte a taken write leaves in OAM and the write that goes on
# below $A000, and lcd-repeat-cgb the clocks the AGB keeps its picture for.
function(gb_sc_agb_test name pass)
  gb_sc_cgb_test(agb-a ${name} "${pass}" ${ARGN})
  set_property(TEST ${name}@agb-a PROPERTY
    LABELS phase16 sameboy-compare gate model-agb-a)
endfunction()

gb_rom_source_status(agb-boot-rom gb_sc_agb_boot_dir gb_sc_agb_boot_status)
gb_rom_source_status(agb0-boot-rom gb_sc_agb0_boot_dir gb_sc_agb0_boot_status)
set(gb_sc_agb_boot_rom "${gb_sc_agb_boot_dir}/cgb_agb_boot.bin")
set(gb_sc_agb0_boot_rom "${gb_sc_agb0_boot_dir}/cgb_agb0_boot.bin")
set(gb_sc_agb_args --model agb-a --boot-rom "${gb_sc_agb_boot_rom}")
set(gb_sc_agb0_args --model agb-a --boot-rom "${gb_sc_agb0_boot_rom}")

gb_sc_agb_test(sameboy_power_on_ram "1/1 cases passed"
  test_power_on_ram "${gb_sc_agb_boot_rom}" agb-a)
foreach(mode dmg cgb)
  if(mode STREQUAL "dmg")
    set(kind checksum-zero)
  else()
    set(kind cgb)
  endif()
  gb_sc_agb_test(sameboy_post_boot_agb_${mode} "identical to"
    "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:sameboy-compare>"
    -DSB_MODEL=agb-a "-DBOOT_ROM=${gb_sc_agb_boot_rom}" -DKIND=${kind}
    "-DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/post-boot-agb-${mode}.txt"
    "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/post-boot-agb-${mode}.txt"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/check_dump.cmake")
  if(NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_post_boot_agb_${mode}@agb-a PROPERTIES
      SKIP_REGULAR_EXPRESSION "skipped")
  endif()
endforeach()
foreach(kind checksum-zero checksum-nonzero cgb)
  gb_sc_agb_test(sameboy_compare_agb-a_boot_rom_${kind}
    "^no divergence in 2300000 instructions"
    sameboy-compare compare --synthetic ${kind} --from 0000
    --max-instructions 2300000 ${gb_sc_agb_args})
endforeach()
gb_sc_agb_test(sameboy_compare_agb-0_boot_rom_cgb
  "^no divergence in 2300000 instructions"
  sameboy-compare compare --synthetic cgb --from 0000
  --max-instructions 2300000 ${gb_sc_agb0_args})
foreach(code 00 33zz 3302 3310)
  foreach(suffix "" -cgb)
    gb_sc_agb_test(sameboy_compare_licensee-${code}${suffix}
      "^no divergence in 1500 instructions"
      sameboy-compare compare --synthetic licensee-${code}${suffix}
      --max-instructions 1500 ${gb_sc_agb_args})
  endforeach()
endforeach()
foreach(rom dispatch-vector dispatch-vector-cgb)
  gb_sc_agb_test(sameboy_compare_${rom}
    "^no divergence in 20000 instructions"
    sameboy-compare compare --synthetic ${rom}
    --max-instructions 20000 ${gb_sc_agb_args})
endforeach()
gb_sc_agb_test(sameboy_compare_cpu_instrs
  "^no divergence in 100000000 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/blargg/cpu_instrs/cpu_instrs.gb"
  --max-instructions 100000000 ${gb_sc_agb_args})
gb_rom_source_status(nitro2k01-whichboot gb_sc_whichboot_dir
                     gb_sc_whichboot_status)
foreach(boot agb agb0)
  gb_sc_agb_test(sameboy_frames_whichboot-${boot}
    "^no difference in 600 frames"
    sameboy-compare frames --rom "${gb_sc_whichboot_dir}/whichboot.gb"
    --frames 600 ${gb_sc_${boot}_args})
endforeach()

gb_rom_source_status(gbc-hw-tests gb_sc_gbc_hw_dir gb_sc_gbc_hw_status)
set(gb_sc_mode1 lcd/lcd_frame_timings/mode1)
foreach(case
    "${gb_sc_mode1}/mode1_disablestat_end_dmg_mode;mode1_disableint_dmg;8000000"
    "${gb_sc_mode1}/mode1_disablestat_end_gbc_mode;mode1_disableint_gbc;8000000"
    "serial/sc_change_freq_gbc;sc_change_freq_gbc;5310488"
    "serial/sio_irq_delay;sio_irq_delay;110329")
  list(GET case 0 dir)
  list(GET case 1 rom)
  list(GET case 2 instructions)
  get_filename_component(name "${dir}" NAME)
  string(REPLACE "_" "-" name "${name}")
  gb_sc_agb_test(sameboy_compare_gbc-hw-${name}
    "^no divergence in ${instructions} instructions"
    sameboy-compare compare
    --rom "${gb_sc_gbc_hw_dir}/${dir}/${rom}.gbc"
    --max-instructions 8000000 ${gb_sc_agb_args})
endforeach()

gb_sc_agb_test(sameboy_compare_gbc-hw-joy-interrupt-manual-delay
  "^divergence at entry 1005799: SP PC PCMEM CY"
  sameboy-compare compare
  --rom "${gb_sc_gbc_hw_dir}/interrupts/joy_interrupt_manual_delay/joy_interrupt_manual_delay.gbc"
  --max-instructions 3000000 --input 1500000:a:press ${gb_sc_agb_args})

foreach(rom "09-wave read while on" "12-wave")
  string(REGEX MATCH "^[0-9]+" number "${rom}")
  gb_sc_agb_test(sameboy_compare_cgb_sound_${number}
    "^no divergence in 1000000 instructions"
    sameboy-compare compare --rom "${gb_sc_cgb_sound_dir}/${rom}.gb"
    --max-instructions 1000000 ${gb_sc_agb_args})
endforeach()
foreach(case "restart_during_delay;59023" "wave_ram_locked_write;36278"
    "wave_ram_sync;43189")
  list(GET case 0 rom)
  list(GET case 1 instructions)
  string(REPLACE "_" "-" name "${rom}")
  gb_sc_agb_test(sameboy_compare_same-suite-ch3-${name}
    "^no divergence in ${instructions} instructions"
    sameboy-compare compare
    --rom "${gb_sc_roms_dir}/same-suite/apu/channel_3/channel_3_${rom}.gb"
    --max-instructions 1000000 ${gb_sc_agb_args})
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
  gb_sc_agb_test(sameboy_audio_blargg_cgb_sound_${number}
    "^no difference in ${frames} frames"
    sameboy-compare audio --rom "${gb_sc_cgb_sound_dir}/${rom}.gb"
    --frames ${frames} ${gb_sc_agb_args})
endforeach()
foreach(entry IN ITEMS apu-pulse:780 apu-pulse-ds:780 apu-pulse-rt:780
    apu-mix:360 apu-mix-ds:360 apu-div:380 apu-div-ds:300)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  gb_sc_agb_test(sameboy_audio_${rom} "^no difference in ${frames} frames"
    sameboy-compare audio --synthetic ${rom} --frames ${frames}
    ${gb_sc_agb_args})
endforeach()
gb_sc_agb_test(sameboy_audio_apu-stop "^no difference in 360 frames"
  sameboy-compare audio --synthetic apu-stop --frames 360
  --input 100000:a:press --input 200000:a:release
  --input 400000:a:press --input 500000:a:release ${gb_sc_agb_args})

foreach(entry IN ITEMS dma-read:1400000 dma-write:4500000
    dma-restart:2500000 dma-halt:1350000 dma-halt-ime:1260000
    dma-fetch:1260000 dma-bus:2500000 dma-stat:1300000 dma-stat-ds:1500000
    hdma-gdma:1400000 hdma-gdma-line:1400000 hdma-hblank:1400000
    hdma-halt:1400000 hdma-halt-ime:1400000 hdma-irq:1400000
    hdma-dma:1400000 hdma-dma-vram:1400000
    hdma-gdma-ds:1400000 hdma-gdma-line-ds:1400000 hdma-hblank-ds:1400000
    hdma-halt-ds:1400000 hdma-halt-ime-ds:1400000 hdma-irq-ds:1400000
    hdma-lcd-off-ds:1400000 hdma-dma-ds:1400000 hdma-dma-vram-ds:1400000)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 budget)
  gb_sc_agb_test(sameboy_compare_${rom}
    "^no divergence in ${budget} instructions"
    sameboy-compare compare --synthetic ${rom} --from 0000
    --max-instructions ${budget} ${gb_sc_agb_args})
endforeach()

# Step 8, the LCD turned off (M9, "Step 8 as built"): in single speed
# gb-c's AGB keeps the LCD on for 2 T-cycles after LCDC.7 is cleared, as
# a GBA's dumps ask, and SameBoy's turns it off at once. hdma-lcd-off
# sweeps the write over a line, and turning the LCD off outside mode 0
# starts a block, so the two part where the late clear finds another
# mode. The first such write is one that lands in mode 0 on SameBoy and
# in the next line's mode 2 on gb-c, which copies a block: HDMA5 reads $01
# where SameBoy's reads $02. It is held to that entry, with nothing
# differing before it. A comparison stops there, so test_hdma_hblank holds
# the other edge, the end of mode 3. In double speed nothing differs
# (hdma-lcd-off-ds, above).
gb_sc_agb_test(sameboy_compare_hdma-lcd-off
  "^divergence at entry 1158730: A CY"
  sameboy-compare compare --synthetic hdma-lcd-off --from 0000
  --max-instructions 1400000 ${gb_sc_agb_args})
foreach(entry IN ITEMS dma-ppu-rom:520 dma-ppu-wram:520 dma-ppu-vram:520
    dma-ppu-halt:520 dma-ppu-halt-vram:520 dma-ppu-halt-ime:520
    dma-ppu-rom-ds:520 dma-ppu-wram-ds:520 dma-ppu-vram-ds:520
    dma-ppu-halt-ds:520 lcd-repeat-cgb:760)
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 frames)
  gb_sc_agb_test(sameboy_frames_${rom} "^no difference in ${frames} frames"
    sameboy-compare frames --synthetic ${rom} --frames ${frames}
    ${gb_sc_agb_args})
endforeach()

# Step 10, the gate's game (Q5), as the CGB-E's in cgb.cmake: local, from
# power-on, with a script that plays it (scripts/agb-shantae.txt, with its
# plan), on the picture and on the sound, whose number of changes and hash
# are held too. The script is loaded over a synthetic ROM as well, so a
# line the tool refuses is seen where the game is missing. Its noise
# writes NR43 with bit 7 clear, which an AGB passes through two selections
# on the way (test_agb_apu, nr43_passes).
#
# apu-noise writes NR43 with bit 7 clear and set. Each ROM is held to its
# first difference, which a write of the second kind causes: there gb-c's
# AGB keeps the CGB's one selection on the way, and SameBoy's has two and
# the CGB-E's tables (Q4). Without the first kind's rule they part sooner.
foreach(entry IN ITEMS "apu-noise:5977, frame 188"
    "apu-noise-ds:4295, frame 188" "apu-noise-rt:6375, frame 190")
  string(REPLACE ":" ";" entry "${entry}")
  list(GET entry 0 rom)
  list(GET entry 1 first)
  gb_sc_agb_test(sameboy_audio_${rom} "^audio differs at change ${first}"
    sameboy-compare audio --synthetic ${rom} --frames 700
    ${gb_sc_agb_args})
endforeach()
# SameSuite's channel_4_freq_change writes the first kind alone. It is
# verified on no AGB and fails on SameBoy's; gb-c's fails it alike, to
# where it ends, and parted at entry 14,719 without the rule.
gb_sc_agb_test(sameboy_compare_same-suite-ch4-freq-change
  "^no divergence in 34036 instructions"
  sameboy-compare compare
  --rom "${gb_sc_roms_dir}/same-suite/apu/channel_4/channel_4_freq_change.gb"
  --max-instructions 1000000 ${gb_sc_agb_args})

# In double speed, and after it, CH4 also starts on the alignment of H7:
# without GB_HACKS those two part at the first such start.
foreach(entry IN ITEMS "ds:3043, frame 186" "rt:3041, frame 188")
  string(REGEX REPLACE ":.*" "" speed "${entry}")
  string(REGEX REPLACE "^[^:]*:" "" first "${entry}")
  set_property(TEST sameboy_audio_apu-noise-${speed}@agb-a APPEND PROPERTY
    LABELS needs-hack)
  if(NOT GB_HACKS AND NOT gb_sc_cgb_missing)
    set_tests_properties(sameboy_audio_apu-noise-${speed}@agb-a PROPERTIES
      PASS_REGULAR_EXPRESSION "^audio differs at change ${first}")
  endif()
endforeach()
set(gb_sc_agb_script --input-file
  "${CMAKE_CURRENT_SOURCE_DIR}/scripts/agb-shantae.txt")
set(gb_sc_agb_game --rom "${gb_sc_cgb_local}/Shantae (USA).gbc"
  --rom-sha256
  1b92e22d5510c51bab97d23074e4aad7464d93eb15f7596ef7da0a5efa27a19d
  --frames 9000 ${gb_sc_agb_script})
gb_sc_agb_test(sameboy_script_shantae "^no difference in 1 frames"
  sameboy-compare frames --synthetic cgb --frames 1 ${gb_sc_agb_script}
  ${gb_sc_agb_args})
gb_sc_agb_test(sameboy_frames_shantae "^no difference in 9000 frames"
  sameboy-compare frames ${gb_sc_agb_game} ${gb_sc_agb_args})
string(CONCAT gb_sc_agb_game_audio "^no difference in 9000 frames\r?\n"
  "SameBoy: 3283392 changes, hash 236B234C273A4D89\r?\n")
gb_sc_agb_test(sameboy_audio_shantae "${gb_sc_agb_game_audio}"
  sameboy-compare audio ${gb_sc_agb_game} ${gb_sc_agb_args})
set_property(TEST sameboy_frames_shantae@agb-a sameboy_audio_shantae@agb-a
  APPEND PROPERTY LABELS local)

# Held out (Q5), one of the two Zelda Oracle games, whose Advance Shop only
# opens on a GBA (zeldadungeon.net/wiki/Advance_Shop): local, disabled
# until the phase's closing, with the script and the count of frames chosen
# on SameBoy alone. gb-c has not run it on an AGB. Only the loading of the
# script, over a synthetic ROM, is not held out. The script does not get as
# far as the shop. The sound also holds the number of changes and the hash
# of SameBoy's side, so a press that misses turns it red.
set(gb_sc_agb_script --input-file
  "${CMAKE_CURRENT_SOURCE_DIR}/scripts/agb-oracle-of-seasons.txt")
string(CONCAT gb_sc_agb_oracle "${gb_sc_cgb_local}/Legend of Zelda, The - "
  "Oracle of Seasons (Europe) (En,Fr,De,Es,It).gbc")
gb_sc_agb_test(sameboy_script_oracle_of_seasons "^no difference in 1 frames"
  sameboy-compare frames --synthetic cgb --frames 1 ${gb_sc_agb_script}
  ${gb_sc_agb_args})
string(CONCAT gb_sc_agb_oracle_audio "^no difference in 9000 frames\r?\n"
  "SameBoy: 528083 changes, hash 84620B94B717BAAE\r?\n")
set(gb_sc_agb_oracle_frames "^no difference in 9000 frames")
foreach(what frames audio)
  set(name sameboy_${what}_oracle_of_seasons)
  gb_sc_agb_test(${name} "${gb_sc_agb_oracle_${what}}"
    sameboy-compare ${what} --rom "${gb_sc_agb_oracle}" --rom-sha256
    35fd809a21df04c7dac16cf76f7cc5d04017e3beabca102d2e378912a48539d9
    --frames 9000 ${gb_sc_agb_script} ${gb_sc_agb_args})
  set_property(TEST ${name}@agb-a PROPERTY
    LABELS phase16 sameboy-compare local held-out model-agb-a)
  if(GB_ACTIVE_PHASE EQUAL 16 AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(${name}@agb-a PROPERTIES DISABLED TRUE)
  endif()
endforeach()

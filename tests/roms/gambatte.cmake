# Gambatte's sound test ROMs (docs/research/phase-8.md, "ROM test lists",
# D19, D21, D23), from c-sp's v7.0 archive (sources.cmake).
#
# Gambatte names each ROM after its expected result on each console
# (c-sp v7.0, gambatte/game-boy-test-roms-howto.md; gambatte-core
# d819bad196, test/testrunner.cpp, main()): "dmg08" is a DMG, "cgb04c" a
# CGB, and the result follows "out". A ROM whose name says nothing for the
# DMG is not registered, nor is a DMG result marked "xout" (not
# checked); a CGB "xout" does not matter here. Gambatte's DMG is a
# DMG-CPU-08 of unknown revision, so a failure is compared with SameBoy
# first (AGENTS.md).
#
# Runner (testrunner.cpp, runTestRom()): the boot ROM, 334 frames, then 15
# frames, and the result judged on the last one. gb-c's frames are counted
# from power-on, as Gambatte's are.
#
# Gate: the 89 ROMs with a DMG audio result, *_outaudio0 (silence over the
# last frame) and *_outaudio1 (sound), judged on the core's mix with the
# outaudio detector (tools/gb-romtest/detect.h; D21). Each runs twice
# (D23):
#   - from the post-boot state for 15 frames, which D15 makes the state
#     the boot ROM leaves; this is the cheap run every job makes;
#   - with the boot ROM for 349 frames, as Gambatte runs it, labelled
#     boot-variant: the QEMU jobs leave it out (.github/workflows/ci.yml),
#     the native ones run it, so D15 is proved on these ROMs.
#
# SameBoy (DMG-B, judged with the same detector, 349 frames with the boot
# ROM) fails three, one-cycle edges of when a trigger resets the sweep and
# envelope counters against the DIV-APU step, whose neighbours pass:
# EXPECT fail, as SameBoy fails them (D19).
#
# PHASE 8: pending (pending.cmake) until each mechanism lands (D22).
#
# Held-out (D10 of the roadmap, maintainer's decision of 2026-12-07): the
# 50 ROMs with a DMG hexadecimal result, *_out<hex>, judged on the last
# complete frame with the gambatte-hex detector, with the boot ROM as
# Gambatte runs them. Disabled until phase 8 closes (GB_RUN_HELD_OUT=ON).

# SameBoy's three (D19).
set(gb_gambatte_known_fail
  ch1_init_reset_sweep_counter_timing_4
  ch2_init_reset_env_counter_timing_11
  ch2_init_reset_env_counter_timing_5)

# <ROM file>, under gambatte/sound/.
set(gb_gambatte_outaudio
  ch1_duty0_pattern_pos0_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos1_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos2_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos3_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos4_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos5_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos6_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pattern_pos7_dmg08_cgb04c_outaudio1.gbc
  ch1_duty0_pattern_pos8_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pos6_to_pos7_timing_1_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_pos6_to_pos7_timing_2_dmg08_cgb04c_outaudio1.gbc
  ch1_duty0_to_duty3_pos3_0_dmg08_cgb04c_outaudio1.gbc
  ch1_duty0_to_duty3_pos3_2_dmg08_cgb04c_outaudio0.gbc
  ch1_duty0_to_duty3_pos3_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos0_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos1_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos2_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos3_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos4_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos5_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos6_dmg08_cgb04c_outaudio0.gbc
  ch1_duty1_pattern_pos7_dmg08_cgb04c_outaudio1.gbc
  ch1_duty1_pattern_pos8_dmg08_cgb04c_outaudio1.gbc
  ch1_duty2_pattern_pos0_dmg08_cgb04c_outaudio0.gbc
  ch1_duty2_pattern_pos1_dmg08_cgb04c_outaudio0.gbc
  ch1_duty2_pattern_pos2_dmg08_cgb04c_outaudio0.gbc
  ch1_duty2_pattern_pos3_dmg08_cgb04c_outaudio0.gbc
  ch1_duty2_pattern_pos4_dmg08_cgb04c_outaudio0.gbc
  ch1_duty2_pattern_pos5_dmg08_cgb04c_outaudio1.gbc
  ch1_duty2_pattern_pos6_dmg08_cgb04c_outaudio1.gbc
  ch1_duty2_pattern_pos7_dmg08_cgb04c_outaudio1.gbc
  ch1_duty2_pattern_pos8_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos0_dmg08_cgb04c_outaudio0.gbc
  ch1_duty3_pattern_pos1_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos2_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos3_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos4_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos5_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos6_dmg08_cgb04c_outaudio1.gbc
  ch1_duty3_pattern_pos7_dmg08_cgb04c_outaudio0.gbc
  ch1_duty3_pattern_pos8_dmg08_cgb04c_outaudio0.gbc
  ch1_init_pos_1_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch1_init_pos_2_dmg08_cgb04c_outaudio1.gbc
  ch1_init_pos_3_dmg08_cgb04c_outaudio1.gbc
  ch1_init_pos_4_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch1_init_pos_5_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch1_init_pos_6_dmg08_cgb04c_outaudio0.gbc
  ch1_init_pos_7_dmg08_cgb04c_outaudio0.gbc
  ch1_init_pos_8_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch1_init_reset_sweep_counter_timing_10_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch1_init_reset_sweep_counter_timing_11_dmg08_outaudio0_cgb_xoutaudio1lowpitch.gbc
  ch1_init_reset_sweep_counter_timing_12_dmg08_cgb04c_outaudio0.gbc
  ch1_init_reset_sweep_counter_timing_1_dmg08_cgb04c_outaudio1.gbc
  ch1_init_reset_sweep_counter_timing_3_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch1_init_reset_sweep_counter_timing_4_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch1_init_reset_sweep_counter_timing_6_dmg08_cgb04c_outaudio0.gbc
  ch1_init_reset_sweep_counter_timing_7_dmg08_cgb04c_outaudio1.gbc
  ch1_init_reset_sweep_counter_timing_8_dmg08_outaudio1_cgb_xoutaudio1lowpitch.gbc
  ch1_init_reset_sweep_counter_timing_9_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_env_counter_timing_1_dmg08_cgb04c_outaudio0.gbc
  ch2_init_env_counter_timing_2_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_env_counter_timing_3_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_env_counter_timing_4_dmg08_cgb04c_outaudio1.gbc
  ch2_init_pos_1_dmg08_cgb04c_outaudio0.gbc
  ch2_init_pos_2_dmg08_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_10_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_11_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_12_dmg08_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_13_dmg08_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_14_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_15_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_16_dmg08_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_1_dmg08_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_2_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_3_dmg08_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_4_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_5_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_6_dmg08_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_7_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_reset_env_counter_timing_8_dmg08_cgb04c_outaudio1.gbc
  ch2_init_reset_env_counter_timing_9_dmg08_cgb04c_outaudio0.gbc
  ch2_init_reset_length_counter_timing_1_dmg08_cgb04c_outaudio1.gbc
  ch2_init_reset_length_counter_timing_2_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch2_init_reset_length_counter_timing_3_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_reset_length_counter_timing_4_dmg08_cgb04c_outaudio0.gbc
  ch2_init_reset_length_counter_timing_5_dmg08_cgb04c_outaudio1.gbc
  ch2_init_reset_length_counter_timing_6_dmg08_outaudio1_cgb04c_outaudio0.gbc
  ch2_init_reset_length_counter_timing_7_dmg08_outaudio0_cgb04c_outaudio1.gbc
  ch2_init_reset_length_counter_timing_8_dmg08_cgb04c_outaudio0.gbc)

foreach(rom IN LISTS gb_gambatte_outaudio)
  string(REGEX REPLACE "_dmg08.*$" "" stem "${rom}")
  string(REGEX MATCH "dmg08_(cgb04c_)?outaudio([01])" result "${rom}")
  set(sound ${CMAKE_MATCH_2})
  string(REPLACE "_" "-" name "${stem}")
  set(expect "")
  set(labels gate)
  if(stem IN_LIST gb_gambatte_known_fail)
    set(expect EXPECT fail)
    set(labels "")
  endif()
  gb_rom_test(gambatte-${name} PHASE 8
    SOURCE game-boy-test-roms ROM "gambatte/sound/${rom}"
    DETECTOR outaudio SOUND ${sound} STOP frame BUDGET_FRAMES 15
    ${expect} LABELS ${labels})
  gb_rom_test(gambatte-${name}-boot PHASE 8
    SOURCE game-boy-test-roms ROM "gambatte/sound/${rom}"
    BOOT_ROM dmg-boot-rom
    DETECTOR outaudio SOUND ${sound} STOP frame BUDGET_FRAMES 349
    ${expect} LABELS ${labels} boot-variant)
endforeach()

# Held-out: <ROM file>, under gambatte/sound/.
set(gb_gambatte_out_hex
  ch1_div_write_reset_length_counter_timing_nr52_1_dmg08_cgb04c_outF1.gbc
  ch1_div_write_reset_length_counter_timing_nr52_2_dmg08_cgb04c_outF0.gbc
  ch1_init_reset_sweep_counter_timing_nr52_1_dmg08_cgb04c_out1.gbc
  ch1_init_reset_sweep_counter_timing_nr52_2_dmg08_out0_cgb04c_out1.gbc
  ch1_init_reset_sweep_counter_timing_nr52_3_dmg08_out0_cgb04c_out1.gbc
  ch1_init_reset_sweep_counter_timing_nr52_4_dmg08_cgb04c_out0.gbc
  ch1_late_div_write_nr52_1a_dmg08_cgb04c_outF1.gbc
  ch1_late_div_write_nr52_1b_dmg08_cgb04c_outF0.gbc
  ch1_late_div_write_nr52_2a_dmg08_cgb04c_outF1.gbc
  ch1_late_div_write_nr52_2b_dmg08_cgb04c_outF0.gbc
  ch2_div_write_reset_length_counter_timing_nr52_1_dmg08_cgb04c_outF2.gbc
  ch2_div_write_reset_length_counter_timing_nr52_2_dmg08_cgb04c_outF0.gbc
  ch2_init_reset_length_counter_timing_nr52_1_dmg08_out2_cgb04c_out0.gbc
  ch2_init_reset_length_counter_timing_nr52_2_dmg08_cgb04c_out0.gbc
  ch2_init_reset_length_counter_timing_nr52_3_dmg08_cgb04c_out2.gbc
  ch2_init_reset_length_counter_timing_nr52_4_dmg08_out2_cgb04c_out0.gbc
  ch2_late_div_write_nr52_1a_dmg08_cgb04c_outF2.gbc
  ch2_late_div_write_nr52_1b_dmg08_cgb04c_outF0.gbc
  ch2_late_div_write_nr52_2a_dmg08_cgb04c_outF2.gbc
  ch2_late_div_write_nr52_2b_dmg08_cgb04c_outF0.gbc
  ch2_late_reset_nr52_1a_dmg08_cgb04c_out2.gbc
  ch2_late_reset_nr52_1b_dmg08_cgb04c_out0.gbc
  ch2_late_reset_nr52_2a_dmg08_cgb04c_out2.gbc
  ch2_late_reset_nr52_2b_dmg08_cgb04c_out0.gbc
  ch3_div_write_reset_length_counter_timing_nr52_1_dmg08_cgb04c_outF4.gbc
  ch3_div_write_reset_length_counter_timing_nr52_2_dmg08_cgb04c_outF0.gbc
  ch3_late_div_write_nr52_1a_dmg08_cgb04c_outF4.gbc
  ch3_late_div_write_nr52_1b_dmg08_cgb04c_outF0.gbc
  ch3_late_div_write_nr52_2a_dmg08_cgb04c_outF4.gbc
  ch3_late_div_write_nr52_2b_dmg08_cgb04c_outF0.gbc
  ch3_reset_nr4init_freq7fd_read_ff30_1_dmg08_cgb04c_out10.gbc
  ch3_reset_nr4init_freq7fd_read_ff30_2_dmg08_outFF_cgb04c_out10.gbc
  ch3_reset_nr4init_freq7fd_read_ff30_3_dmg08_outFF_cgb04c_out32.gbc
  ch3_reset_nr4init_freq7fd_read_ff30_4_dmg08_cgb04c_out32.gbc
  ch3_reset_nr4init_freq7fd_write_ff30_1_dmg08_cgb04c_out32.gbc
  ch3_reset_nr4init_freq7fd_write_ff30_2_dmg08_out32_cgb04c_out00.gbc
  ch3_reset_nr4init_freq7fd_write_ff30_3_dmg08_cgb04c_out00.gbc
  ch3_reset_nr4init_freq7fd_write_ff30_4_dmg08_out32_cgb04c_out00.gbc
  ch3_reset_nr4init_freq7fe_read_ff30_1_dmg08_outFF_cgb04c_out10.gbc
  ch3_reset_nr4init_freq7fe_read_ff30_2_dmg08_outFF_cgb04c_out32.gbc
  ch3_reset_nr4init_freq7fe_read_ff30_3_dmg08_outFF_cgb04c_out32.gbc
  ch3_reset_nr4init_freq7fe_read_ff30_4_dmg08_outFF_cgb04c_out54.gbc
  ch3_reset_nr4init_freq7ff_read_ff30_1_dmg08_cgb04c_out32.gbc
  ch3_reset_nr4init_freq7ff_read_ff30_2_dmg08_cgb04c_out54.gbc
  ch4_div_write_reset_length_counter_timing_nr52_1_dmg08_cgb04c_outF8.gbc
  ch4_div_write_reset_length_counter_timing_nr52_2_dmg08_cgb04c_outF0.gbc
  ch4_late_div_write_nr52_1a_dmg08_cgb04c_outF8.gbc
  ch4_late_div_write_nr52_1b_dmg08_cgb04c_outF0.gbc
  ch4_late_div_write_nr52_2a_dmg08_cgb04c_outF8.gbc
  ch4_late_div_write_nr52_2b_dmg08_cgb04c_outF0.gbc)

# The held-out run at closing (docs/research/phase-8.md, "Held-out run"):
# 49 of the 50 pass. ch2_late_reset_nr52_2b fails as SameBoy fails it,
# gb-c and SameBoy giving the same audio stream, the same picture and the
# same 5,000,000 instructions from power-on: a one-cycle edge of the
# length clock after NR52 is turned on, one M-cycle past its neighbour 2a,
# which passes, measured on a DMG-CPU-08 of unknown revision. Kept EXPECT
# fail, as SameBoy fails it (maintainer's decision, D32).
set(gb_gambatte_held_out_known_fail ch2_late_reset_nr52_2b)

foreach(rom IN LISTS gb_gambatte_out_hex)
  string(REGEX REPLACE "_dmg08.*$" "" stem "${rom}")
  string(REGEX MATCH "dmg08_(cgb04c_)?out([0-9A-F]+)[_.]" result "${rom}")
  set(digits ${CMAKE_MATCH_2})
  string(REPLACE "_" "-" name "${stem}")
  set(expect "")
  if(stem IN_LIST gb_gambatte_held_out_known_fail)
    set(expect EXPECT fail)
  endif()
  gb_rom_test(gambatte-${name} PHASE 8
    SOURCE game-boy-test-roms ROM "gambatte/sound/${rom}"
    BOOT_ROM dmg-boot-rom
    DETECTOR gambatte-hex HEX ${digits} STOP frame BUDGET_FRAMES 349
    ${expect} LABELS held-out)
endforeach()

# --- The picture tests, for the gambatte ROM report ---

# The ROMs of gambatte's report (tests/roms/reports/gambatte.toml) that
# Gambatte judges on a DMG by a picture, <ROM>_dmg08.png beside the ROM
# (testrunner.cpp, main()), registered on 2026-12-14 so the report measures
# them: no gate names them, so they carry no label of their own, as
# gbmicrotest's (gbmicrotest.cmake). PHASE 4: they need the PPU alone.
#
# From the post-boot state for 15 frames, judged on the last one, as the
# cheap run of the sound ROMs above. Measured with the boot ROM for 349
# frames, as Gambatte runs them, every one of the 133 gives the same
# verdict. The palette is the suite's (c-sp v7.0,
# gambatte/game-boy-test-roms-howto.md, "Screenshot Colors").
#
# Not registered: the report's 18 DMG rows whose ROM has only <ROM>.png
# (halt/lycint_dmgpalette_during_m3_*, scx_during_m3/old/). Gambatte's
# runner judges no DMG on that picture, and it is not a DMG's: where a ROM
# has both, as dmgpalette_during_m3_1.gb, the two differ, and its
# siblings are <ROM>_gba.png and the double-speed ROMs' pictures. gb-c's
# picture of each is SameBoy's (below).
#
# Known failures, registered EXPECT fail: green while their verdict is
# fail, red the day they stop failing. Measured on 2026-12-14 against
# SameBoy ea667ad7 (GB_MODEL_DMG_B): sameboy-compare frames finds no
# differing frame in 349 frames from power-on on 31 of the 32, so SameBoy
# fails them as gb-c does. Gambatte's DMG is a DMG-CPU-08 of unknown
# revision, so a failure SameBoy shares is not read as a gb-c fault
# (AGENTS.md, "The DMG is a DMG-B").
#  - bgtiledata_spx08_* and _spx0A_*, bgtilemap_spx0A_* and
#    scy_during_m3_spx08_2 and _spx0A_* (16): LCDC.4, LCDC.3 and SCY
#    written in mode 3. All 16 pass on gb-c's DMG-C, whose LCDC first step
#    carries bits 2, 3, 4 and 6 and whose SCY lands with SCX
#    (docs/research/phase-12.md, M5, D13): Gambatte's console lands these
#    writes as the DMG-C does, where the DMG-B follows SameBoy. A revision
#    difference, explained.
#  - dmgpalette_during_m3_scx1_4: one pixel, (4,0). It differs from SameBoy
#    in column 0 only, the first pixel's rule (phase-12.md, D19); with
#    --skip-columns 1 no frame differs.
#  - the other seven dmgpalette_during_m3 ROMs (1 to 144 pixels, a BGP
#    write one column from where the picture has it) fail on gb-c's
#    DMG-0, DMG-C and MGB too: a variation between units, not a mechanism
#    (docs/research/dmg-revisions.md, 5).
#  - scx_0761c0/scx_during_m3_2 and _3 (2): SCX written on the first dot
#    the pixel pipeline throws a pixel away. They pass on gb-c's DMG-C,
#    whose SCX lands in two steps, bits 3 to 7 and then bits 0 to 2 a
#    clock later (dmg-revisions.md, 8).
#  - the six window/on_screen wxA6 ROMs: the window at WX = $A6 turned
#    off and on again. They pass on gb-c's DMG-C, where the match leaves
#    a request that the next mode 3 reads LCDC.5 for (dmg-revisions.md,
#    9).
#
# The 16 of the first group above and the 8 of the last two pass on
# gb-c's DMG-C, and are registered there too, as <name>@dmg-c, so the
# report shows them on that model (maintainer's decisions, 2026-12-14 and
# 2026-12-21). Gambatte's DMG-CPU-08 is of an unknown revision, so this
# is no claim that it is a DMG-C: only that it lands LCDC.3, LCDC.4, SCY
# and SCX and carries the window at WX = $A6 as gb-c's DMG-C does
# (phase-12.md, M5; dmg-revisions.md, 8 and 9). The DMG-B follows
# SameBoy, which fails all 24.
set(gb_gambatte_picture_dmg_c
  bgtiledata/bgtiledata_spx08_1
  bgtiledata/bgtiledata_spx08_2
  bgtiledata/bgtiledata_spx08_3
  bgtiledata/bgtiledata_spx08_4
  bgtiledata/bgtiledata_spx0A_1
  bgtiledata/bgtiledata_spx0A_2
  bgtiledata/bgtiledata_spx0A_3
  bgtiledata/bgtiledata_spx0A_4
  bgtilemap/bgtilemap_spx0A_1
  bgtilemap/bgtilemap_spx0A_2
  bgtilemap/bgtilemap_spx0A_3
  bgtilemap/bgtilemap_spx0A_4
  scy/scy_during_m3_spx08_2
  scy/scy_during_m3_spx0A_1
  scy/scy_during_m3_spx0A_2
  scy/scy_during_m3_spx0A_3
  scx_during_m3/scx_0761c0/scx_during_m3_2
  scx_during_m3/scx_0761c0/scx_during_m3_3
  window/on_screen/wxA6_late_we_reenable_1
  window/on_screen/wxA6_late_we_reenable_2
  window/on_screen/wxA6_late_we_reenable_3
  window/on_screen/wxA6_weoff_at_xposA6
  window/on_screen/wxA6_wy01_weoff_ly02
  window/on_screen/wxA6_wy01_weoff_ly02_weon_ly60)

# One ROM passes and leaves SameBoy: dmgpalette_during_m3_scx2_1. From
# frame 334 gb-c draws column 159 of rows 1 to 143 in colour 3, as the
# console's picture has it, and SameBoy (DMG-B and MGB) in colour 0. The
# review of this list traced it to SameBoy's shortcut that draws a whole
# mode 3 in one batch (mode3_batching_length, Core/display.c): with the
# shortcut off no frame differs in 349. A difference internal to SameBoy,
# its bookkeeping, and not one that takes gb-c from the hardware; it is
# not a third place where the DMG-B's model leaves SameBoy's (AGENTS.md).
set(gb_gambatte_picture_known_fail
  bgtiledata/bgtiledata_spx08_1
  bgtiledata/bgtiledata_spx08_2
  bgtiledata/bgtiledata_spx08_3
  bgtiledata/bgtiledata_spx08_4
  bgtiledata/bgtiledata_spx0A_1
  bgtiledata/bgtiledata_spx0A_2
  bgtiledata/bgtiledata_spx0A_3
  bgtiledata/bgtiledata_spx0A_4
  bgtilemap/bgtilemap_spx0A_1
  bgtilemap/bgtilemap_spx0A_2
  bgtilemap/bgtilemap_spx0A_3
  bgtilemap/bgtilemap_spx0A_4
  dmgpalette_during_m3/dmgpalette_during_m3_3
  dmgpalette_during_m3/dmgpalette_during_m3_4
  dmgpalette_during_m3/dmgpalette_during_m3_5
  dmgpalette_during_m3/dmgpalette_during_m3_scx1_4
  dmgpalette_during_m3/lycint_dmgpalette_during_m3_3
  dmgpalette_during_m3/lycint_dmgpalette_during_m3_4
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_4
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_5
  scx_during_m3/scx_0761c0/scx_during_m3_2
  scx_during_m3/scx_0761c0/scx_during_m3_3
  scy/scy_during_m3_spx08_2
  scy/scy_during_m3_spx0A_1
  scy/scy_during_m3_spx0A_2
  scy/scy_during_m3_spx0A_3
  window/on_screen/wxA6_late_we_reenable_1
  window/on_screen/wxA6_late_we_reenable_2
  window/on_screen/wxA6_late_we_reenable_3
  window/on_screen/wxA6_weoff_at_xposA6
  window/on_screen/wxA6_wy01_weoff_ly02
  window/on_screen/wxA6_wy01_weoff_ly02_weon_ly60)

# <ROM file>, under gambatte/.
set(gb_gambatte_picture
  bgtiledata/bgtiledata_spx08_1.gbc
  bgtiledata/bgtiledata_spx08_2.gbc
  bgtiledata/bgtiledata_spx08_3.gbc
  bgtiledata/bgtiledata_spx08_4.gbc
  bgtiledata/bgtiledata_spx09_1.gbc
  bgtiledata/bgtiledata_spx09_2.gbc
  bgtiledata/bgtiledata_spx09_3.gbc
  bgtiledata/bgtiledata_spx09_4.gbc
  bgtiledata/bgtiledata_spx0A_1.gbc
  bgtiledata/bgtiledata_spx0A_2.gbc
  bgtiledata/bgtiledata_spx0A_3.gbc
  bgtiledata/bgtiledata_spx0A_4.gbc
  bgtiledata/bgtiledata_spx0B_1.gbc
  bgtiledata/bgtiledata_spx0B_2.gbc
  bgtiledata/bgtiledata_spx0B_3.gbc
  bgtiledata/bgtiledata_spx0B_4.gbc
  bgtilemap/bgtilemap_spx08_1.gbc
  bgtilemap/bgtilemap_spx08_2.gbc
  bgtilemap/bgtilemap_spx08_3.gbc
  bgtilemap/bgtilemap_spx08_4.gbc
  bgtilemap/bgtilemap_spx09_1.gbc
  bgtilemap/bgtilemap_spx09_2.gbc
  bgtilemap/bgtilemap_spx09_3.gbc
  bgtilemap/bgtilemap_spx09_4.gbc
  bgtilemap/bgtilemap_spx0A_1.gbc
  bgtilemap/bgtilemap_spx0A_2.gbc
  bgtilemap/bgtilemap_spx0A_3.gbc
  bgtilemap/bgtilemap_spx0A_4.gbc
  bgtilemap/bgtilemap_spx0B_1.gbc
  bgtilemap/bgtilemap_spx0B_2.gbc
  bgtilemap/bgtilemap_spx0B_3.gbc
  bgtilemap/bgtilemap_spx0B_4.gbc
  dmgpalette_during_m3/dmgpalette_during_m3_1.gb
  dmgpalette_during_m3/dmgpalette_during_m3_2.gb
  dmgpalette_during_m3/dmgpalette_during_m3_3.gb
  dmgpalette_during_m3/dmgpalette_during_m3_4.gb
  dmgpalette_during_m3/dmgpalette_during_m3_5.gb
  dmgpalette_during_m3/dmgpalette_during_m3_scx1_1.gb
  dmgpalette_during_m3/dmgpalette_during_m3_scx1_4.gb
  dmgpalette_during_m3/dmgpalette_during_m3_scx2_1.gb
  dmgpalette_during_m3/lycint_dmgpalette_during_m3_1.gb
  dmgpalette_during_m3/lycint_dmgpalette_during_m3_2.gb
  dmgpalette_during_m3/lycint_dmgpalette_during_m3_3.gb
  dmgpalette_during_m3/lycint_dmgpalette_during_m3_4.gb
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_1.gb
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_2.gb
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_3.gb
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_4.gb
  dmgpalette_during_m3/scx3/dmgpalette_during_m3_5.gb
  scx_during_m3/scx1_scx0_during_m3_1.gbc
  scx_during_m3/scx2_scx0_during_m3_1.gbc
  scx_during_m3/scx2_scx1_during_m3_1.gbc
  scx_during_m3/scx_0060c0/scx_during_m3_1.gbc
  scx_during_m3/scx_0060c0/scx_during_m3_2.gbc
  scx_during_m3/scx_0060c0/scx_during_m3_3.gbc
  scx_during_m3/scx_0060c0/scx_during_m3_4.gbc
  scx_during_m3/scx_0060c0/scx_during_m3_5.gbc
  scx_during_m3/scx_0060c0/scx_during_m3_6.gbc
  scx_during_m3/scx_0063c0/scx_during_m3_1.gbc
  scx_during_m3/scx_0063c0/scx_during_m3_2.gbc
  scx_during_m3/scx_0063c0/scx_during_m3_3.gbc
  scx_during_m3/scx_0063c0/scx_during_m3_4.gbc
  scx_during_m3/scx_0063c0/scx_during_m3_5.gbc
  scx_during_m3/scx_0063c0/scx_during_m3_6.gbc
  scx_during_m3/scx_0360c0/scx_during_m3_1.gbc
  scx_during_m3/scx_0360c0/scx_during_m3_2.gbc
  scx_during_m3/scx_0360c0/scx_during_m3_3.gbc
  scx_during_m3/scx_0360c0/scx_during_m3_4.gbc
  scx_during_m3/scx_0360c0/scx_during_m3_5.gbc
  scx_during_m3/scx_0360c0/scx_during_m3_6.gbc
  scx_during_m3/scx_0363c0/scx_during_m3_1.gbc
  scx_during_m3/scx_0363c0/scx_during_m3_2.gbc
  scx_during_m3/scx_0363c0/scx_during_m3_3.gbc
  scx_during_m3/scx_0363c0/scx_during_m3_4.gbc
  scx_during_m3/scx_0363c0/scx_during_m3_5.gbc
  scx_during_m3/scx_0363c0/scx_during_m3_6.gbc
  scx_during_m3/scx_0367c0/scx_during_m3_1.gbc
  scx_during_m3/scx_0367c0/scx_during_m3_2.gbc
  scx_during_m3/scx_0367c0/scx_during_m3_3.gbc
  scx_during_m3/scx_0367c0/scx_during_m3_4.gbc
  scx_during_m3/scx_0367c0/scx_during_m3_5.gbc
  scx_during_m3/scx_0367c0/scx_during_m3_6.gbc
  scx_during_m3/scx_0761c0/scx_during_m3_1.gbc
  scx_during_m3/scx_0761c0/scx_during_m3_2.gbc
  scx_during_m3/scx_0761c0/scx_during_m3_3.gbc
  scx_during_m3/scx_0761c0/scx_during_m3_4.gbc
  scx_during_m3/scx_0761c0/scx_during_m3_5.gbc
  scx_during_m3/scx_0761c0/scx_during_m3_6.gbc
  scx_during_m3/scx_during_m3_spx0.gbc
  scx_during_m3/scx_during_m3_spx1.gbc
  scx_during_m3/scx_during_m3_spx2.gbc
  scy/scx3/scy_during_m3_1.gbc
  scy/scx3/scy_during_m3_2.gbc
  scy/scx3/scy_during_m3_3.gbc
  scy/scx3/scy_during_m3_4.gbc
  scy/scx3/scy_during_m3_5.gbc
  scy/scx3/scy_during_m3_6.gbc
  scy/scy_during_m3_1.gbc
  scy/scy_during_m3_2.gbc
  scy/scy_during_m3_3.gbc
  scy/scy_during_m3_4.gbc
  scy/scy_during_m3_5.gbc
  scy/scy_during_m3_6.gbc
  scy/scy_during_m3_spx08_1.gbc
  scy/scy_during_m3_spx08_2.gbc
  scy/scy_during_m3_spx08_3.gbc
  scy/scy_during_m3_spx09_1.gbc
  scy/scy_during_m3_spx09_2.gbc
  scy/scy_during_m3_spx09_3.gbc
  scy/scy_during_m3_spx0A_1.gbc
  scy/scy_during_m3_spx0A_2.gbc
  scy/scy_during_m3_spx0A_3.gbc
  scy/scy_during_m3_spx0B_1.gbc
  scy/scy_during_m3_spx0B_2.gbc
  scy/scy_during_m3_spx0B_3.gbc
  window/on_screen/weon_wx18_weoff_weon_wx80.gbc
  window/on_screen/wx17_weoff_wxA5_weon.gbc
  window/on_screen/wx17_wxA5.gbc
  window/on_screen/wxA5_weoff_at_xposA5.gbc
  window/on_screen/wxA6_3.gbc
  window/on_screen/wxA6_late_we_reenable_1.gbc
  window/on_screen/wxA6_late_we_reenable_2.gbc
  window/on_screen/wxA6_late_we_reenable_3.gbc
  window/on_screen/wxA6_late_we_reenable_4.gbc
  window/on_screen/wxA6_scx7.gbc
  window/on_screen/wxA6_weoff_at_xposA6.gbc
  window/on_screen/wxA6_wy00.gbc
  window/on_screen/wxA6_wy01.gbc
  window/on_screen/wxA6_wy01_weoff_ly02.gbc
  window/on_screen/wxA6_wy01_weoff_ly02_weon_ly60.gbc
  window/on_screen/wxA6_wy01_wxA5_ly02.gbc
  window/on_screen/wxA6_wy01_wxA7_ly02.gbc
  window/on_screen/wxA6_wy8F.gbc)

foreach(rom IN LISTS gb_gambatte_picture)
  string(REGEX REPLACE "\\.gbc?$" "" stem "${rom}")
  string(TOLOWER "${stem}" name)
  string(REGEX REPLACE "[/_]" "-" name "${name}")
  set(expect "")
  if(stem IN_LIST gb_gambatte_picture_known_fail)
    set(expect EXPECT fail)
  endif()
  gb_rom_test(gambatte-${name} PHASE 4
    SOURCE game-boy-test-roms ROM "gambatte/${rom}"
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 15
    REFERENCE "gambatte/${stem}_dmg08.png"
    PALETTE FFFFFF AAAAAA 555555 000000
    ${expect})
  # On the DMG-C as well where gb-c's DMG-C does as Gambatte's console
  # does (the 24 above). Registered apart, not with MODELS, so
  # they are no gate test of phase 12: no gate names Gambatte's pictures.
  if(stem IN_LIST gb_gambatte_picture_dmg_c)
    gb_rom_test(gambatte-${name}@dmg-c PHASE 12 MODEL dmg-c
      SOURCE game-boy-test-roms ROM "gambatte/${rom}"
      DETECTOR framebuffer STOP frame BUDGET_FRAMES 15
      REFERENCE "gambatte/${stem}_dmg08.png"
      PALETTE FFFFFF AAAAAA 555555 000000)
  endif()
endforeach()

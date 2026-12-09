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

# The ROM suites CI counts ROM by ROM (cmake/GbRomSuite.cmake; maintainer's
# decisions, 2026-12-11): GBEmulatorShootout's tests, and the whole of
# Blargg's, Mooneye's and Mealybug Tearoom's suites as c-sp v7.0 packs
# them. The lists that follow register the tests; this one only says which
# ROMs make a suite, and names the ROMs no list runs yet, each with its
# reason. .github/scripts/rom-suites.sh prints the count.
#
# gbmicrotest, Gambatte, AGE, SameSuite beyond the shootout's list,
# wilbertpol's Mooneye fork and docboy are not counted as suites for now
# (maintainer's decision, 2026-12-11); their gate tests run as before.

gb_rom_suite(blargg PATHS game-boy-test-roms blargg/)
gb_rom_suite(mooneye PATHS game-boy-test-roms mooneye-test-suite/)
gb_rom_suite(mealybug PATHS game-boy-test-roms mealybug-tearoom-tests/)
# The shootout's other modules at its pinned commit (testroms/acid.py,
# ashiepaws.py, cpp.py, daid.py, samesuite.py, ax6.py; its blargg, mooneye
# and mealybug modules are subsets of the three suites above). gb-c takes
# dmg-acid2, bully and strikethrough from c-sp's archive, the same ROMs.
gb_rom_suite(shootout PATHS
  gbemu-shootout ""
  game-boy-test-roms dmg-acid2/
  game-boy-test-roms bully/
  game-boy-test-roms strikethrough/)

# --- Blargg ----------------------------------------------------------------
# cgb_sound and interrupt_time are CGB-only (ROADMAP, phase 18).
set(gb_blargg_cgb_sound
  "01-registers" "02-len ctr" "03-trigger" "04-sweep" "05-sweep details"
  "06-overflow on trigger" "07-len sweep period sync"
  "08-len ctr during power" "09-wave read while on"
  "10-wave trigger while on" "11-regs after power" "12-wave")
list(TRANSFORM gb_blargg_cgb_sound PREPEND "blargg/cgb_sound/rom_singles/")
list(TRANSFORM gb_blargg_cgb_sound APPEND ".gb")
gb_rom_suite_absent(blargg REASON no-model SOURCE game-boy-test-roms
  ROMS ${gb_blargg_cgb_sound}
       blargg/cgb_sound/cgb_sound.gb
       blargg/interrupt_time/interrupt_time.gb)
# The single prints the whole OAM with no bound and overruns the cartridge
# RAM it reports through, so it never writes a result; the aggregate runs
# it to "07:ok" and sameboy-compare covers it (docs/research/phase-5.md,
# D8).
gb_rom_suite_absent(blargg REASON no-verdict SOURCE game-boy-test-roms
  ROMS "blargg/oam_bug/rom_singles/7-timing_effect.gb")

# --- Mooneye ---------------------------------------------------------------
# CGB and AGB (phases 18 and 19), then the SGB and SGB2 (phase 13).
gb_rom_suite_absent(mooneye REASON no-model SOURCE game-boy-test-roms
  ROMS mooneye-test-suite/misc/bits/unused_hwio-C.gb
       mooneye-test-suite/misc/boot_div-A.gb
       mooneye-test-suite/misc/boot_div-cgb0.gb
       mooneye-test-suite/misc/boot_div-cgbABCDE.gb
       mooneye-test-suite/misc/boot_hwio-C.gb
       mooneye-test-suite/misc/boot_regs-A.gb
       mooneye-test-suite/misc/boot_regs-cgb.gb
       mooneye-test-suite/misc/ppu/vblank_stat_intr-C.gb
       mooneye-test-suite/acceptance/boot_div-S.gb
       mooneye-test-suite/acceptance/boot_div2-S.gb
       mooneye-test-suite/acceptance/boot_hwio-S.gb
       mooneye-test-suite/acceptance/boot_regs-sgb.gb
       mooneye-test-suite/acceptance/boot_regs-sgb2.gb)
# Tools to dump a console's boot ROM and I/O registers, not tests.
gb_rom_suite_absent(mooneye REASON no-verdict SOURCE game-boy-test-roms
  ROMS mooneye-test-suite/utils/bootrom_dumper.gb
       mooneye-test-suite/utils/dump_boot_hwio.gb)

# --- Mealybug Tearoom ------------------------------------------------------
# HDMA and the ROMs with only CGB references (phase 18).
gb_rom_suite_absent(mealybug REASON no-model SOURCE game-boy-test-roms
  ROMS mealybug-tearoom-tests/dma/hdma_during_halt-C.gb
       mealybug-tearoom-tests/dma/hdma_timing-C.gb
       mealybug-tearoom-tests/ppu/m3_lcdc_bg_en_change2.gb
       mealybug-tearoom-tests/ppu/m3_lcdc_bg_map_change2.gb
       mealybug-tearoom-tests/ppu/m3_lcdc_tile_sel_change2.gb
       mealybug-tearoom-tests/ppu/m3_lcdc_tile_sel_win_change2.gb
       mealybug-tearoom-tests/ppu/m3_lcdc_win_map_change2.gb
       mealybug-tearoom-tests/ppu/m3_scx_high_5_bits_change2.gb
       mealybug-tearoom-tests/ppu/m3_scy_change2.gb
       mealybug-tearoom-tests/ppu/win_without_bg.gb)

# --- GBEmulatorShootout's other modules ------------------------------------
# Not fetched, so names only, as the shootout's lists write them. Its CGB
# and SGB tests: the CGB run of four ROMs it also runs on the DMG, the CGB
# and SGB ROMs of acid, cpp and daid, ax6's rtc3test (which the shootout
# runs as a CGB; gb-c runs c-sp's copy on the DMG, tests/roms/rtc3test.cmake)
# and its 68 SameSuite tests.
gb_rom_suite_absent(shootout REASON no-model
  ROMS acid/which.gb@cgb
       acid/cgb-acid2.gbc
       acid/cgb-acid-hell.gbc
       ashiepaws/bully.gb@cgb
       cpp/sgb-ext-test.gb
       daid/ppu_scanline_bgp.gb@cgb
       daid/stop_instr.gb@cgb
       daid/stop_instr_gbc_mode3.gb
       daid/speed_switch_timing_div.gbc
       daid/speed_switch_timing_ly.gbc
       daid/speed_switch_timing_stat.gbc
       ax6/rtc3test-1.gb
       ax6/rtc3test-2.gb
       ax6/rtc3test-3.gb)
gb_rom_suite_absent(shootout REASON no-model
  ROMS
    samesuite/apu/channel_1/channel_1_align.gb
    samesuite/apu/channel_1/channel_1_align_cpu.gb
    samesuite/apu/channel_1/channel_1_delay.gb
    samesuite/apu/channel_1/channel_1_duty.gb
    samesuite/apu/channel_1/channel_1_duty_delay.gb
    samesuite/apu/channel_1/channel_1_freq_change.gb
    samesuite/apu/channel_1/channel_1_nrx2_glitch.gb
    samesuite/apu/channel_1/channel_1_nrx2_speed_change.gb
    samesuite/apu/channel_1/channel_1_restart.gb
    samesuite/apu/channel_1/channel_1_restart_nrx2_glitch.gb
    samesuite/apu/channel_1/channel_1_stop_div.gb
    samesuite/apu/channel_1/channel_1_stop_restart.gb
    samesuite/apu/channel_1/channel_1_sweep.gb
    samesuite/apu/channel_1/channel_1_sweep_restart.gb
    samesuite/apu/channel_1/channel_1_sweep_restart_2.gb
    samesuite/apu/channel_1/channel_1_volume.gb
    samesuite/apu/channel_1/channel_1_volume_div.gb
    samesuite/apu/channel_2/channel_2_align.gb
    samesuite/apu/channel_2/channel_2_align_cpu.gb
    samesuite/apu/channel_2/channel_2_delay.gb
    samesuite/apu/channel_2/channel_2_duty.gb
    samesuite/apu/channel_2/channel_2_duty_delay.gb
    samesuite/apu/channel_2/channel_2_freq_change.gb
    samesuite/apu/channel_2/channel_2_nrx2_glitch.gb
    samesuite/apu/channel_2/channel_2_nrx2_speed_change.gb
    samesuite/apu/channel_2/channel_2_restart.gb
    samesuite/apu/channel_2/channel_2_restart_nrx2_glitch.gb
    samesuite/apu/channel_2/channel_2_stop_div.gb
    samesuite/apu/channel_2/channel_2_stop_restart.gb
    samesuite/apu/channel_2/channel_2_volume.gb
    samesuite/apu/channel_2/channel_2_volume_div.gb
    samesuite/apu/channel_3/channel_3_and_glitch.gb
    samesuite/apu/channel_3/channel_3_delay.gb
    samesuite/apu/channel_3/channel_3_first_sample.gb
    samesuite/apu/channel_3/channel_3_freq_change_delay.gb
    samesuite/apu/channel_3/channel_3_restart_delay.gb
    samesuite/apu/channel_3/channel_3_restart_during_delay.gb
    samesuite/apu/channel_3/channel_3_restart_stop_delay.gb
    samesuite/apu/channel_3/channel_3_shift_delay.gb
    samesuite/apu/channel_3/channel_3_shift_skip_delay.gb
    samesuite/apu/channel_3/channel_3_stop_delay.gb
    samesuite/apu/channel_3/channel_3_stop_div.gb
    samesuite/apu/channel_3/channel_3_wave_ram_locked_write.gb
    samesuite/apu/channel_3/channel_3_wave_ram_sync.gb
    samesuite/apu/channel_4/channel_4_align.gb
    samesuite/apu/channel_4/channel_4_delay.gb
    samesuite/apu/channel_4/channel_4_equivalent_frequencies.gb
    samesuite/apu/channel_4/channel_4_frequency_alignment.gb
    samesuite/apu/channel_4/channel_4_freq_change.gb
    samesuite/apu/channel_4/channel_4_lfsr.gb
    samesuite/apu/channel_4/channel_4_lfsr15.gb
    samesuite/apu/channel_4/channel_4_lfsr_15_7.gb
    samesuite/apu/channel_4/channel_4_lfsr_7_15.gb
    samesuite/apu/channel_4/channel_4_lfsr_restart.gb
    samesuite/apu/channel_4/channel_4_lfsr_restart_fast.gb
    samesuite/apu/channel_4/channel_4_volume_div.gb
    samesuite/apu/div_trigger_volume_10.gb
    samesuite/apu/div_write_trigger.gb
    samesuite/apu/div_write_trigger_10.gb
    samesuite/apu/div_write_trigger_volume.gb
    samesuite/apu/div_write_trigger_volume_10.gb
    samesuite/dma/gbc_dma_cont.gb
    samesuite/dma/gdma_addr_mask.gb
    samesuite/dma/hdma_lcd_off.gb
    samesuite/dma/hdma_mode0.gb
    samesuite/ppu/blocking_bgpi_increase.gb
    samesuite/sgb/command_mlt_req.gb
    samesuite/sgb/command_mlt_req_1_incrementing.gb)
# The shootout has no reference picture for these two on the DMG and
# reports them for information only, with no pass or fail (test.py,
# getDefaultResult()).
gb_rom_suite_absent(shootout REASON no-verdict
  ROMS acid/which.gb
       daid/rom_and_ram.gb)

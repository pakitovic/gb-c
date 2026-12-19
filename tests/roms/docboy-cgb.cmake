# docboy's CGB test ROMs (docs/research/phase-15.md, D11, D20, D25;
# docs/ROADMAP.md, phase 15 gate).
#
# docboy publishes 7,934 CGB ROMs in its repository, too many to pin with
# a SHA-256 each: they are fetched from the repository at the pinned
# commit with `git fetch`, as SameBoy's sources are, so the commit pins
# every file (gb_rom_source(... COMMIT ...), cmake/GbRomSource.cmake). The
# pin is docboy.cmake's, the commit the dossier read. Only the
# directories of the families registered so far are checked out: each
# step of D17 adds the families of its mechanism, after a first run on
# SameBoy's CGB-E whose shared failures are read before they are counted
# as gb-c's (D20).
#
# Native builds only (D20): more than half of the ROMs are double speed
# ones, the QEMU jobs are already the slow ones, and byte order and data
# model are covered by the rest of the suite. A cross build declares
# neither the source nor the tests.
#
# Result: docboy's tests/config/cgb.json gives each of these ROMs the
# memory expectation its DMG ones have, $FFF0 holding 1 on a pass and 2 on
# a fail, checked for at most 1,424 frames, and no boot ROM (docboy.cmake).
# The model is the CGB-E (D11).
#
# PHASE 15, held-out (D25; maintainer's decision, 2026-12-15): the three
# families below, chosen after the first run on SameBoy's CGB-E, which
# passes 69 of 69, 46 of 50 and 70 of 76 of them through the CGB-E boot
# ROM; it is measured again with no boot ROM, as these tests run, before
# a failure is read as shared (D20; phase-15.md, "Step 1 as built, third
# part"). Disabled until phase 15 closes (GB_RUN_HELD_OUT=ON).

if(CMAKE_CROSSCOMPILING)
  return()
endif()

set(gb_docboy_cgb_dir tests/roms/cgb/docboy)
gb_rom_source(docboy-cgb
  URL https://github.com/Docheinstein/docboy.git
  COMMIT 63fba7b07d8e7f5331bd1d61e18ddb89febcbb9b
  PATHS
    ${gb_docboy_cgb_dir}/apu/ch4
    ${gb_docboy_cgb_dir}/dma
    ${gb_docboy_cgb_dir}/double_speed/hdma
    ${gb_docboy_cgb_dir}/double_speed/timers
    ${gb_docboy_cgb_dir}/interrupts)

# gb_docboy_cgb_family(<directory> <labels> <ROM name>...): the ROMs of
# one family, each named docboy-cgb-<ROM name>.
function(gb_docboy_cgb_family dir labels)
  foreach(rom IN LISTS ARGN)
    string(REPLACE "_" "-" name "${rom}")
    gb_rom_test(docboy-cgb-${name} PHASE 15
      SOURCE docboy-cgb
      ROM "${gb_docboy_cgb_dir}/${dir}/${rom}.gbc"
      MODEL cgb-e
      DETECTOR memory-byte STOP memory-result
      MEMORY ADDRESS 0xFFF0 PASS 0x01 FAIL 0x02
      BUDGET_FRAMES 1424
      LABELS ${labels} model-cgb-e)
  endforeach()
endfunction()

# --- apu/ch4 (69), held-out --------------------------------------------------
gb_docboy_cgb_family(apu/ch4 held-out
  ch4_change_length_timer_apu_off_round1
  ch4_change_length_timer_apu_off_round2
  ch4_change_width0_to_1_lockup_round1_1
  ch4_change_width0_to_1_lockup_round1_2
  ch4_change_width0_to_1_lockup_round2
  ch4_retrigger_delay128_shift0_divider0_width1_round0
  ch4_retrigger_delay128_shift0_divider0_width1_round1
  ch4_retrigger_delay128_shift0_divider0_width1_round2
  ch4_retrigger_delay16_shift0_divider0_width1_nops0_round1
  ch4_retrigger_delay16_shift0_divider0_width1_nops1_round1
  ch4_retrigger_delay16_shift0_divider0_width1_nops2_round1
  ch4_retrigger_delay16_shift0_divider0_width1_nops3_round1
  ch4_retrigger_delay16_shift0_divider0_width1_nops4_round1
  ch4_retrigger_delay16_shift0_divider0_width1_round1
  ch4_retrigger_delay16_shift0_divider0_width1_round2
  ch4_volume_sweep_round1
  ch4_volume_sweep_round2
  ch4_width0_shift0_divider0_nops0_round1_1
  ch4_width0_shift0_divider0_nops0_round1_2
  ch4_width0_shift0_divider0_nops1_round1_1
  ch4_width0_shift0_divider0_nops1_round1_2
  ch4_width0_shift0_divider1_nops0_round1_1
  ch4_width0_shift0_divider1_nops0_round1_2
  ch4_width0_shift0_divider1_nops1_round1_1
  ch4_width0_shift0_divider1_nops1_round1_2
  ch4_width0_shift0_divider4_round1_1
  ch4_width0_shift0_divider4_round1_2
  ch4_width0_shift13_divider2_round1
  ch4_width0_shift13_divider2_round2
  ch4_width0_shift14_divider2
  ch4_width0_shift15_divider2
  ch4_width0_shift2_divider4_round1_1
  ch4_width0_shift2_divider4_round1_2
  ch4_width0_shift4_divider0_round1_1
  ch4_width0_shift4_divider0_round1_2
  ch4_width0_shift4_divider1_round1_1
  ch4_width0_shift4_divider1_round1_2
  ch4_width0_shift4_divider4_round1_1
  ch4_width0_shift4_divider4_round1_2
  ch4_width0_shift4_divider4_round2_1
  ch4_width0_shift4_divider4_round2_2
  ch4_width0_shift4_divider7_round1_1
  ch4_width0_shift4_divider7_round1_2
  ch4_width0_shift8_divider4_round1_1
  ch4_width0_shift8_divider4_round1_2
  ch4_width1_shift0_divider1_nops0_round1_1
  ch4_width1_shift0_divider1_nops0_round1_2
  ch4_width1_shift0_divider1_nops1_round1_1
  ch4_width1_shift0_divider1_nops1_round1_2
  ch4_width1_shift0_divider2_nops0_round1_1
  ch4_width1_shift0_divider2_nops0_round1_2
  ch4_width1_shift0_divider2_nops1_round1_1
  ch4_width1_shift0_divider2_nops1_round1_2
  ch4_width1_shift0_divider3_nops0_round1_1
  ch4_width1_shift0_divider3_nops0_round1_2
  ch4_width1_shift0_divider3_nops1_round1_1
  ch4_width1_shift0_divider3_nops1_round1_2
  ch4_width1_shift0_divider4_nops0_round1_1
  ch4_width1_shift0_divider4_nops0_round1_2
  ch4_width1_shift0_divider4_nops0_round2_1
  ch4_width1_shift0_divider4_nops0_round2_2
  ch4_width1_shift0_divider4_nops1_round1_1
  ch4_width1_shift0_divider4_nops1_round1_2
  ch4_width1_shift0_divider4_nops1_round2_1
  ch4_width1_shift0_divider4_nops1_round2_2
  ch4_width1_shift0_divider4_nops2_round1_1
  ch4_width1_shift0_divider4_nops2_round1_2
  ch4_width1_shift0_divider4_nops3_round1_1
  ch4_width1_shift0_divider4_nops3_round1_2)

# --- double_speed/hdma (50), held-out ----------------------------------------
gb_docboy_cgb_family(double_speed/hdma held-out
  double_speed_gdma_basic_transfer
  double_speed_gdma_speed_a_round1
  double_speed_gdma_speed_a_round2
  double_speed_gdma_speed_b_round1
  double_speed_gdma_speed_b_round2
  double_speed_hdma_basic_transfer
  double_speed_hdma_hblank_timing_a_scx0_round1
  double_speed_hdma_hblank_timing_a_scx0_round2
  double_speed_hdma_hblank_timing_a_scx1_round1
  double_speed_hdma_hblank_timing_a_scx1_round2
  double_speed_hdma_hblank_timing_a_scx2_round1
  double_speed_hdma_hblank_timing_a_scx2_round2
  double_speed_hdma_hblank_timing_a_scx3_round1
  double_speed_hdma_hblank_timing_a_scx3_round2
  double_speed_hdma_hblank_timing_b_scx0_round1
  double_speed_hdma_hblank_timing_b_scx0_round2
  double_speed_hdma_hblank_timing_b_scx1_round1
  double_speed_hdma_hblank_timing_b_scx1_round2
  double_speed_hdma_hblank_timing_b_scx2_round1
  double_speed_hdma_hblank_timing_b_scx2_round2
  double_speed_hdma_hblank_timing_b_scx3_round1
  double_speed_hdma_hblank_timing_b_scx3_round2
  double_speed_hdma_remaining_length_a_scx0_round1
  double_speed_hdma_remaining_length_a_scx0_round2
  double_speed_hdma_remaining_length_a_scx1_round1
  double_speed_hdma_remaining_length_a_scx1_round2
  double_speed_hdma_remaining_length_a_scx2_round1
  double_speed_hdma_remaining_length_a_scx2_round2
  double_speed_hdma_remaining_length_a_scx3_round1
  double_speed_hdma_remaining_length_a_scx3_round2
  double_speed_hdma_remaining_length_b_scx0_round1
  double_speed_hdma_remaining_length_b_scx0_round2
  double_speed_hdma_remaining_length_b_scx1_round1
  double_speed_hdma_remaining_length_b_scx1_round2
  double_speed_hdma_remaining_length_b_scx2_round1
  double_speed_hdma_remaining_length_b_scx2_round2
  double_speed_hdma_remaining_length_b_scx3_round1
  double_speed_hdma_remaining_length_b_scx3_round2
  speed_switch_to_double_during_hdma_div_round1
  speed_switch_to_double_during_hdma_div_round2
  speed_switch_to_double_during_hdma_round1
  speed_switch_to_double_during_hdma_round2
  speed_switch_to_double_during_hdma_stat_round1
  speed_switch_to_double_during_hdma_stat_round2
  speed_switch_to_single_during_hdma_div_round1
  speed_switch_to_single_during_hdma_div_round2
  speed_switch_to_single_during_hdma_round1
  speed_switch_to_single_during_hdma_round2
  speed_switch_to_single_during_hdma_stat_round1
  speed_switch_to_single_during_hdma_stat_round2)

# --- double_speed/timers (76), held-out --------------------------------------
gb_docboy_cgb_family(double_speed/timers held-out
  double_speed_timers_tima_262khz_reset_div_round1
  double_speed_timers_tima_262khz_reset_div_round2
  double_speed_timers_tima_262khz_reset_div_tima_round1
  double_speed_timers_tima_262khz_reset_div_tima_round2
  double_speed_timers_tima_262khz_round1
  double_speed_timers_tima_262khz_round2
  double_speed_timers_tima_round1
  double_speed_timers_tima_round2
  single_speed_timers_speed
  speed_switch_to_double_duration_div_a_round1
  speed_switch_to_double_duration_div_a_round2
  speed_switch_to_double_duration_div_b_round1
  speed_switch_to_double_duration_div_b_round2
  speed_switch_to_double_timers_div_a_round1
  speed_switch_to_double_timers_div_a_round2
  speed_switch_to_double_timers_div_b_round1
  speed_switch_to_double_timers_div_b_round2
  speed_switch_to_double_timers_reset_div
  speed_switch_to_double_timers_reset_tima
  speed_switch_to_double_timers_t0_div_round1
  speed_switch_to_double_timers_t0_div_round2
  speed_switch_to_double_timers_t2_div_round1
  speed_switch_to_double_timers_t2_div_round2
  speed_switch_to_double_timers_tima_16khz_round1
  speed_switch_to_double_timers_tima_16khz_round2
  speed_switch_to_double_timers_tima_262khz_round1
  speed_switch_to_double_timers_tima_262khz_round2
  speed_switch_to_double_timers_tima_262khz_round2b
  speed_switch_to_double_timers_tima_262khz_round3
  speed_switch_to_double_timers_tima_262khz_round4
  speed_switch_to_double_timers_tima_262khz_round5
  speed_switch_to_double_timers_tima_262khz_round6
  speed_switch_to_double_timers_tima_262khz_tma_reload_round1
  speed_switch_to_double_timers_tima_262khz_tma_reload_round2
  speed_switch_to_double_timers_tima_262khz_tma_reload_round3
  speed_switch_to_double_timers_tima_262khz_tma_reload_round4
  speed_switch_to_double_timers_tima_262khz_tma_reload_round5
  speed_switch_to_double_timers_tima_262khz_tma_reload_round6
  speed_switch_to_double_timers_tima_262khz_tma_reload_round7
  speed_switch_to_double_timers_tima_262khz_tma_reload_round8
  speed_switch_to_double_timers_tima_4khz_round1
  speed_switch_to_double_timers_tima_4khz_round2
  speed_switch_to_double_timers_tima_65khz_round1
  speed_switch_to_double_timers_tima_65khz_round2
  speed_switch_to_double_timers_tima_alt_16khz_round1
  speed_switch_to_double_timers_tima_alt_16khz_round2
  speed_switch_to_double_timers_tima_alt_262khz_round1
  speed_switch_to_double_timers_tima_alt_262khz_round2
  speed_switch_to_double_timers_tima_alt_4khz_round1
  speed_switch_to_double_timers_tima_alt_4khz_round2
  speed_switch_to_double_timers_tima_alt_65khz_round1
  speed_switch_to_double_timers_tima_alt_65khz_round2
  speed_switch_to_double_timers_tima_div_262khz_round1
  speed_switch_to_double_timers_tima_div_262khz_round2
  speed_switch_to_double_timers_tima_div_4khz_round1
  speed_switch_to_double_timers_tima_div_4khz_round2
  speed_switch_to_single_div_round1
  speed_switch_to_single_div_round2
  speed_switch_to_single_timers_div_a_round1
  speed_switch_to_single_timers_div_a_round2
  speed_switch_to_single_timers_div_b_round1
  speed_switch_to_single_timers_div_b_round2
  speed_switch_to_single_timers_div_c_round1
  speed_switch_to_single_timers_div_c_round2
  speed_switch_to_single_timers_t0_div_round1
  speed_switch_to_single_timers_t0_div_round2
  speed_switch_to_single_timers_t2_div_round1
  speed_switch_to_single_timers_t2_div_round2
  speed_switch_to_single_timers_tima_16khz_round1
  speed_switch_to_single_timers_tima_16khz_round2
  speed_switch_to_single_timers_tima_262khz_round1
  speed_switch_to_single_timers_tima_262khz_round2
  speed_switch_to_single_timers_tima_4khz_round1
  speed_switch_to_single_timers_tima_4khz_round2
  speed_switch_to_single_timers_tima_65khz_round1
  speed_switch_to_single_timers_tima_65khz_round2)

# --- interrupts (27), step 8 --------------------------------------------------
# HALT and interrupt dispatch in single speed (D17, step 8; M13). SameBoy's
# CGB-E passes all 27 ("Step 1 as built, third part").
gb_docboy_cgb_family(interrupts gate
  serial_interrupt
  serial_interrupt_halted_round1
  serial_interrupt_halted_round2
  serial_interrupt_manual
  serial_interrupt_manual_ei
  stat_interrupt_halted_scx0_round1
  stat_interrupt_halted_scx0_round2
  stat_interrupt_halted_scx1_round1
  stat_interrupt_halted_scx1_round2
  stat_interrupt_halted_scx2_round1
  stat_interrupt_halted_scx2_round2
  stat_interrupt_halted_scx3_round1
  stat_interrupt_halted_scx3_round2
  stat_interrupt_scx0
  stat_interrupt_scx1
  stat_interrupt_scx2
  stat_interrupt_scx3
  timers_interrupt
  timers_interrupt_halted_round1
  timers_interrupt_halted_round2
  timers_interrupt_manual
  timers_interrupt_manual_ei
  vblank_interrupt
  vblank_interrupt_halted_round1
  vblank_interrupt_halted_round2
  vblank_interrupt_manual
  vblank_interrupt_manual_ei)

# --- dma (41), step 9 ---------------------------------------------------------
# The OAM DMA in single speed: its timing and, for each source (cartridge,
# VRAM, WRAM), a routine run from each bus reading each other bus while
# the transfer runs (D17, step 9; M10). SameBoy's CGB-E passes all 41
# ("Step 1 as built, third part").
gb_docboy_cgb_family(dma gate
  dma_source_ext_routine_cpu_read_cpu
  dma_source_ext_routine_cpu_read_ext
  dma_source_ext_routine_cpu_read_vram
  dma_source_ext_routine_cpu_read_wram
  dma_source_ext_routine_ext
  dma_source_ext_routine_vram_read_cpu
  dma_source_ext_routine_vram_read_ext
  dma_source_ext_routine_vram_read_vram
  dma_source_ext_routine_vram_read_wram
  dma_source_ext_routine_wram_read_cpu
  dma_source_ext_routine_wram_read_ext
  dma_source_ext_routine_wram_read_vram
  dma_source_ext_routine_wram_read_wram
  dma_source_vram_routine_cpu_read_cpu
  dma_source_vram_routine_cpu_read_ext
  dma_source_vram_routine_cpu_read_vram
  dma_source_vram_routine_cpu_read_wram
  dma_source_vram_routine_ext_read_cpu
  dma_source_vram_routine_ext_read_ext
  dma_source_vram_routine_ext_read_vram
  dma_source_vram_routine_ext_read_wram
  dma_source_vram_routine_vram
  dma_source_vram_routine_wram_read_cpu
  dma_source_vram_routine_wram_read_ext
  dma_source_vram_routine_wram_read_vram
  dma_source_vram_routine_wram_read_wram
  dma_source_wram_routine_cpu_read_cpu
  dma_source_wram_routine_cpu_read_ext
  dma_source_wram_routine_cpu_read_vram
  dma_source_wram_routine_cpu_read_wram
  dma_source_wram_routine_ext_read_cpu
  dma_source_wram_routine_ext_read_ext
  dma_source_wram_routine_ext_read_vram
  dma_source_wram_routine_ext_read_wram
  dma_source_wram_routine_vram_read_cpu
  dma_source_wram_routine_vram_read_ext
  dma_source_wram_routine_vram_read_vram
  dma_source_wram_routine_vram_read_wram
  dma_source_wram_routine_wram
  dma_timing_round1
  dma_timing_round2)

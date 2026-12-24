# Phase 15: the ROM tests of the CGB models (docs/ROADMAP.md, phase 15
# gate; docs/research/phase-15.md, D10, D11, D17 and "Step 1 as built").
#
# Every ROM of D11's table but docboy's (D20, a list of its own) and
# Gambatte's cgb04c results (D21, step 17), each on the models its
# reference was verified on:
#
#   - Mooneye: the -C and -cgb tests on all six models, boot_div-cgbABCDE
#     on five and boot_div-cgb0 on the CGB-0. The tests with no suffix run
#     on the six through gb_mooneye_test() (mooneye.cmake).
#   - AGE by its suffix: cgbE and ncmE on the CGB-E, cgbBC and ncmBC on the
#     B and C, cgbBCE and ncmBCE on the three; ncm is a DMG cartridge on a
#     CGB (c-sp v7.0, age-test-roms/game-boy-test-roms-howto.md). AGE was
#     not verified on a CGB-D, so a ROM or picture of the E runs on the D
#     only where SameBoy's D passes it (measured, phase-15.md, "Step 1 as
#     built, second part"): all but the five of gb_age_cgb_not_on_d. The
#     ROMs named for the DMG-C too take their CGB models in age.cmake.
#   - Mealybug Tearoom: the *_cgb_c.png pictures on the CGB-C and the
#     *_cgb_d.png ones on the CGB-D, and on the CGB-E the 16 of the D's
#     that SameBoy's E gives with no pixel off (measured, same section).
#   - SameSuite by its suffix, and with none on the CGB-D and E (c-sp:
#     "some apu tests only work on CPU CGB E"; SameBoy passes them on its
#     D and E alone, phase-15.md, "Evidence: the tests run on SameBoy at
#     every revision", but for channel_1_sweep_restart_2, which SameBoy's
#     D fails: it is registered on the D by D11's rule, with the E's
#     hardware reference, and fails there as on SameBoy's D, step 16).
#     17 with no suffix also run on the CGB-C, for the ROM report. The -A
#     ROM is the AGB's, phase 16.
#   - Blargg's cgb_sound and interrupt_time, the acid tests and daid's
#     ROMs on the CGB-E.
#
# A CGB's picture is compared as 15-bit colours (COLOURS replicate, D10):
# every picture named here reads back through that rule, checked with
# gb-romtest when the list was written.
#
# Every test is pending while the core refuses its model (models.cmake,
# GB_ROM_PENDING_MODELS). The budgets are the DMG's with 600 frames where
# a boot ROM runs first, and are measured against SameBoy by the step that
# lands each mechanism (D17), which also settles any failure SameBoy's
# model shares (EXPECT fail, with its analysis in the dossier).
#
# Held-out (D25): cgb-acid-hell.

set(gb_cgb_models cgb-0 cgb-a cgb-b cgb-c cgb-d cgb-e)
set(gb_cgb_registers DETECTOR mooneye-registers STOP ld-b-b)

# AGE's ROMs and pictures of the CGB-E that SameBoy's CGB-D does not pass
# (its D fails the first two as its E does; on the two pictures its D
# is 768 pixels off and its E 512): not registered on the D (D11).
set(gb_age_cgb_not_on_d
  spsw-ch2-lc-delay-cgbBCE spsw-tima-cgbE
  m3-bg-lcdc-cgbBCE m3-bg-lcdc-nocgb-ncmBCE)

# And the ones neither SameBoy's AGB nor gb-c's passes, as their CGB-Es:
# not registered on the AGB, on which AGE verified nothing. SameBoy's AGB
# also fails lcd-align-ly-cgbE and the two m3-bg-lcdc pictures, where gb-c
# follows AGE since phase 15: those stay, since the AGB has the CGB-E's
# PPU (docs/research/phase-16.md, M6, "Step 3 as built").
set(gb_age_not_on_agb spsw-ch2-lc-delay-cgbBCE spsw-tima-cgbE)

# gb_cgb_models_of(<out model> <out others> <rom name>): the models a
# suffix names, the newest first: it is the test's own, the others its
# MODELS.
function(gb_cgb_models_of model_var others_var rom)
  if(rom MATCHES "-(cgb|ncm)BCE$")
    set(models cgb-e cgb-c cgb-b)
  elseif(rom MATCHES "-(cgb|ncm)BC$")
    set(models cgb-c cgb-b)
  elseif(rom MATCHES "-(cgb|ncm)E$")
    set(models cgb-e)
  elseif(rom MATCHES "-cgbDE$")
    set(models cgb-e cgb-d)
  elseif(rom MATCHES "-cgb0BC$")
    set(models cgb-c cgb-b cgb-0)
  elseif(rom MATCHES "-cgb0B$")
    # And the CGB-A: the ROMs' source gives the rule for "revisions <= CPU
    # CGB B" (phase-15.md, "Step 18 as built").
    set(models cgb-b cgb-a cgb-0)
  elseif(rom MATCHES "-cgbB$")
    set(models cgb-b)
  elseif(rom MATCHES "-cgb0$")
    set(models cgb-0)
  elseif(rom MATCHES "-cgbABCDE$")
    set(models cgb-e cgb-d cgb-c cgb-b cgb-a)
  elseif(rom MATCHES "-(C|cgb)$")
    set(models cgb-e cgb-d cgb-c cgb-b cgb-a cgb-0)
  else()
    message(FATAL_ERROR "gb_cgb_models_of(${rom}): a suffix this list does "
                        "not know")
  endif()
  # AGE on the CGB-D, where SameBoy's D passes what the E's name gives.
  if(rom MATCHES "-(cgb|ncm)(BCE|E)$"
     AND NOT rom IN_LIST gb_age_cgb_not_on_d)
    list(INSERT models 1 cgb-d)
  endif()
  # And on the AGB, a gate test of phase 16, by the same rule: its PPU is
  # with the E's wherever the CGBs differ (phase-16.md, M6).
  if(rom MATCHES "-(cgb|ncm)(BCE|E)$" AND NOT rom IN_LIST gb_age_not_on_agb)
    list(APPEND models agb-a)
  endif()
  list(POP_FRONT models model)
  set(${model_var} ${model} PARENT_SCOPE)
  set(${others_var} ${models} PARENT_SCOPE)
endfunction()

# gb_cgb_test(<name> <model> <others> <gb_rom_test arguments>...): one
# gate test of phase 15 on <model>, and on each of <others> through
# MODELS.
function(gb_cgb_test name model others)
  set(more "")
  if(others)
    set(more MODELS ${others})
  endif()
  gb_rom_test(${name} PHASE 15 SOURCE game-boy-test-roms MODEL ${model}
    ${more} ${ARGN} LABELS gate model-${model})
endfunction()

# --- Mooneye -----------------------------------------------------------------
# The post-boot state, each from its model's boot ROM and from the state
# the core sets itself (SameBoy's, D9), as the SGB's are (mooneye.cmake).
foreach(rom boot_regs-cgb boot_div-cgbABCDE boot_div-cgb0 boot_hwio-C)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  gb_cgb_models_of(model others ${rom})
  gb_cgb_test(mooneye-misc-${name} ${model} "${others}"
    ROM mooneye-test-suite/misc/${rom}.gb
    ${gb_cgb_registers} BUDGET_FRAMES 180)
  gb_cgb_test(mooneye-misc-${name}-boot-rom ${model} "${others}"
    ROM mooneye-test-suite/misc/${rom}.gb
    BOOT_ROM ${GB_BOOT_ROM_${model}}
    ${gb_cgb_registers} BUDGET_FRAMES 600)
endforeach()
# unused_hwio-C reads the APU registers the boot ROM leaves, as its -GS
# sibling does on the DMG.
gb_cgb_test(mooneye-misc-bits-unused-hwio-c cgb-e
  "cgb-d;cgb-c;cgb-b;cgb-a;cgb-0;agb-a"
  ROM mooneye-test-suite/misc/bits/unused_hwio-C.gb
  BOOT_ROM cgbe-boot-rom
  ${gb_cgb_registers} BUDGET_FRAMES 600)
gb_cgb_test(mooneye-misc-ppu-vblank-stat-intr-c cgb-e
  "cgb-d;cgb-c;cgb-b;cgb-a;cgb-0;agb-a"
  ROM mooneye-test-suite/misc/ppu/vblank_stat_intr-C.gb
  ${gb_cgb_registers} BUDGET_FRAMES 180)
# sprite_priority, a DMG cartridge judged by its screen: on a CGB the
# colours its boot ROM chose (sprite_priority-cgb.png).
gb_cgb_test(mooneye-manual-only-sprite-priority@cgb-e cgb-e ""
  ROM mooneye-test-suite/manual-only/sprite_priority.gb
  BOOT_ROM cgbe-boot-rom
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 600
  REFERENCE mooneye-test-suite/manual-only/sprite_priority-cgb.png
  COLOURS replicate)

# --- AGE ---------------------------------------------------------------------
# Judged by their Fibonacci registers at LD B,B. The two under caution/
# end the HALT that follows a speed switch early, which their author
# warns against on hardware (speed-switch/caution/WARNING.md). A switch
# back to single speed pauses for 131,080 clocks, nearly two frames, so
# the ROMs that repeat their checks at both speeds take up to 196
# frames, and lcd-align-ly-cgbE 372 (step 12). spsw-tima-cgbE fails on
# SameBoy's E, which logs "PPU odd mode, which is currently not supported"
# (sm83_cpu.c:412-417), and gb-c fails it as it does, instruction by
# instruction (tests/sameboy-compare/cgb.cmake): EXPECT fail (docs/
# research/phase-15.md, topic 16 and "Step 12 as built"). lcd-align-ly-cgbE
# fails there too and passes here, on the D as well: it reads LY as it
# changes (phase-15.md, "Step 21: LY read as it changes").
# spsw-ch2-lc-delay-cgbBCE fails on SameBoy's E too, which clocks CH2's
# length a M-cycle before the hardware does after a switch to double
# speed; gb-c follows SameBoy there as well (maintainer's decision,
# 2026-12-21; "Step 14 as built", difference 3).
# On the CGB-C, SameBoy's C fails four of them too, with no divergence
# from gb-c's trace from $0000 (tests/sameboy-compare/cgb.cmake): two
# BC ROMs of the "odd mode" above and stat-mode-ncmBC, which read the
# line where SameBoy's early family takes its own landing, and
# spsw-ch2-lc-delay-cgbBCE as on the E: EXPECT fail
# (docs/research/phase-15.md, "Step 17 as built"). The CGB-B fails the
# same four as SameBoy's B does, traced alike ("Step 18 as built").
# lcd-align-ly-cgbBC passes here on both, as the E's does.
set(gb_age_cgb_bc_fail
  spsw-ch2-lc-delay-cgbBCE spsw-interrupts-cgbBC spsw-tima-cgbBC
  stat-mode-ncmBC)
foreach(rom
    lcd-align-ly/lcd-align-ly-cgbBC
    lcd-align-ly/lcd-align-ly-cgbE
    ly/ly-cgbE
    ly/ly-ncmBC
    ly/ly-ncmE
    oam/oam-read-cgbE
    oam/oam-read-ncmBC
    oam/oam-read-ncmE
    oam/oam-write-cgbBCE
    oam/oam-write-ncmBCE
    speed-switch/spsw-ch2-lc-delay-cgbBCE
    speed-switch/spsw-div-cgbBCE
    speed-switch/spsw-mode0-cgbBCE
    speed-switch/spsw-stop-prefetch-cgbBCE
    speed-switch/spsw-tima-cgbBC
    speed-switch/spsw-tima-cgbE
    speed-switch/caution/spsw-interrupts-cgbBC
    speed-switch/caution/spsw-interrupts-cgbE
    stat-interrupt/stat-int-ncmBCE
    stat-mode/stat-mode-cgbE
    stat-mode/stat-mode-ds-cgbBCE
    stat-mode/stat-mode-ncmBC
    stat-mode/stat-mode-ncmE
    stat-mode-sprites/stat-mode-sprites-ds-cgbBCE
    stat-mode-window/stat-mode-window-cgbBCE
    stat-mode-window/stat-mode-window-ds-cgbBCE
    stat-mode-window/stat-mode-window-ncmBCE
    vram/vram-read-cgbBCE
    vram/vram-read-ncmBCE)
  get_filename_component(file "${rom}" NAME)
  string(TOLOWER "${file}" name)
  gb_cgb_models_of(model others ${file})
  set(expect "")
  if(file MATCHES "^spsw-tima-cgbE$")
    set(expect EXPECT fail)
  endif()
  if(file IN_LIST gb_age_cgb_bc_fail)
    set(expect EXPECT fail)
    # A model of MODELS does not inherit EXPECT (GbRomTest.cmake).
    foreach(apart IN LISTS others)
      gb_cgb_test(age-${name}@${apart} ${apart} ""
        ROM age-test-roms/${rom}.gb
        ${gb_cgb_registers} BUDGET_FRAMES 400 EXPECT fail)
    endforeach()
    set(others "")
  endif()
  gb_cgb_test(age-${name} ${model} "${others}"
    ROM age-test-roms/${rom}.gb
    ${gb_cgb_registers} BUDGET_FRAMES 400 ${expect})
endforeach()
# The m3-* pictures, from the model's boot ROM as the DMG-C's are
# (age.cmake): <ROM> <picture>, the picture's suffix naming the models.
set(gb_age_cgb_pictures
  m3-bg-bgp/m3-bg-bgp          m3-bg-bgp-ncmBC
  m3-bg-bgp/m3-bg-bgp          m3-bg-bgp-ncmE
  m3-bg-lcdc/m3-bg-lcdc        m3-bg-lcdc-cgbBCE
  m3-bg-lcdc/m3-bg-lcdc-ds     m3-bg-lcdc-ds-cgbBCE
  m3-bg-lcdc/m3-bg-lcdc-nocgb  m3-bg-lcdc-nocgb-ncmBCE
  m3-bg-scx/m3-bg-scx          m3-bg-scx-cgbBCE
  m3-bg-scx/m3-bg-scx-ds       m3-bg-scx-ds-cgbBCE
  m3-bg-scx/m3-bg-scx-nocgb    m3-bg-scx-nocgb-ncmBCE)
while(gb_age_cgb_pictures)
  list(POP_FRONT gb_age_cgb_pictures rom picture)
  get_filename_component(dir "${rom}" DIRECTORY)
  string(TOLOWER "${picture}" name)
  gb_cgb_models_of(model others ${picture})
  gb_cgb_test(age-${name} ${model} "${others}"
    ROM age-test-roms/${rom}.gb
    BOOT_ROM ${GB_BOOT_ROM_${model}}
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 600
    REFERENCE age-test-roms/${dir}/${picture}.png COLOURS replicate)
endwhile()

# --- Mealybug Tearoom --------------------------------------------------------
# From the boot ROM, as the DMG's (mealybug.cmake). The 20 ROMs with a
# CGB-D picture have a CGB-C one too; seven have a CGB-C picture alone.
set(gb_mealybug_cgb_both
  m2_win_en_toggle
  m3_bgp_change m3_bgp_change_sprites
  m3_lcdc_bg_en_change m3_lcdc_bg_map_change
  m3_lcdc_obj_en_change m3_lcdc_obj_en_change_variant
  m3_lcdc_obj_size_change m3_lcdc_obj_size_change_scx
  m3_lcdc_tile_sel_change m3_lcdc_tile_sel_win_change
  m3_lcdc_win_en_change_multiple m3_lcdc_win_map_change
  m3_obp0_change
  m3_scx_high_5_bits m3_scx_low_3_bits m3_scy_change
  m3_window_timing m3_window_timing_wx_0
  m3_wx_4_change_sprites)
set(gb_mealybug_cgb_c_only
  m3_lcdc_bg_en_change2 m3_lcdc_bg_map_change2
  m3_lcdc_tile_sel_change2 m3_lcdc_tile_sel_win_change2
  m3_lcdc_win_map_change2
  m3_scx_high_5_bits_change2 m3_scy_change2)
# Two CGB-D pictures SameBoy's CGB-D misses too, with the pixels it gives
# the E (15 for obj_size_change_scx, 10 for wx_4_change_sprites; step 16,
# docs/research/phase-15.md, "Step 16 as built"): EXPECT fail on the D,
# each held to SameBoy's D frame by frame (tests/sameboy-compare).
set(gb_mealybug_cgb_d_fail
  m3_lcdc_obj_size_change_scx m3_wx_4_change_sprites)
# On the CGB-C the same two fail, SameBoy's C with no differing frame
# from gb-c's in 500 (tests/sameboy-compare), and two pictures of the
# CGB-C alone: gb-c is 93 pixels off m3_lcdc_tile_sel_change2 and
# m3_lcdc_tile_sel_win_change2 on the C, D and E alike, the byte of
# LCDC.4's change that step 13 settled for every CGB with one rule, and
# SameBoy's C is further off (docs/research/phase-15.md, "Step 17 as
# built"): EXPECT fail.
set(gb_mealybug_cgb_c_fail ${gb_mealybug_cgb_d_fail}
  m3_lcdc_tile_sel_change2 m3_lcdc_tile_sel_win_change2)
foreach(revision c d)
  set(roms ${gb_mealybug_cgb_both})
  if(revision STREQUAL "c")
    list(APPEND roms ${gb_mealybug_cgb_c_only})
  endif()
  foreach(rom IN LISTS roms)
    string(REPLACE "_" "-" name "${rom}")
    set(expect "")
    if(rom IN_LIST gb_mealybug_cgb_${revision}_fail)
      set(expect EXPECT fail)
    endif()
    gb_cgb_test(mealybug-ppu-${name}@cgb-${revision} cgb-${revision} ""
      ROM mealybug-tearoom-tests/ppu/${rom}.gb
      BOOT_ROM cgb-boot-rom
      DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 600
      REFERENCE mealybug-tearoom-tests/ppu/${rom}_cgb_${revision}.png
      COLOURS replicate ${expect})
  endforeach()
endforeach()
# The CGB-D's pictures SameBoy's CGB-E gives with no pixel off (D11),
# from the E's own boot ROM: all but m3_lcdc_obj_size_change_scx (15
# pixels off on SameBoy's D and E alike), m3_lcdc_tile_sel_change and
# m3_lcdc_tile_sel_win_change (8 on its E) and m3_wx_4_change_sprites (10
# on both).
set(gb_mealybug_cgb_e ${gb_mealybug_cgb_both})
list(REMOVE_ITEM gb_mealybug_cgb_e
  m3_lcdc_obj_size_change_scx m3_lcdc_tile_sel_change
  m3_lcdc_tile_sel_win_change m3_wx_4_change_sprites)
foreach(rom IN LISTS gb_mealybug_cgb_e)
  string(REPLACE "_" "-" name "${rom}")
  gb_cgb_test(mealybug-ppu-${name}@cgb-e cgb-e ""
    ROM mealybug-tearoom-tests/ppu/${rom}.gb
    BOOT_ROM cgbe-boot-rom
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 600
    REFERENCE mealybug-tearoom-tests/ppu/${rom}_cgb_d.png
    COLOURS replicate)
endforeach()
# dma/: HDMA around HALT and its timing, judged by their registers.
# hdma_timing-C measures in double speed and fails on SameBoy's E; gb-c
# fails it the same way, with no divergence from SameBoy but SC's bit 1
# read back, the fast clock of step 15: EXPECT fail
# (docs/research/phase-15.md, "Step 12 as built").
foreach(rom hdma_during_halt-C hdma_timing-C)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  gb_cgb_models_of(model others ${rom})
  set(expect "")
  if(rom STREQUAL "hdma_timing-C")
    set(expect EXPECT fail)
    # A model of MODELS does not inherit EXPECT (GbRomTest.cmake): the
    # older models, which SameBoy's fail the same way, are registered
    # apart (steps 16 to 18).
    foreach(apart IN LISTS others)
      gb_cgb_test(mealybug-dma-${name}@${apart} ${apart} ""
        ROM mealybug-tearoom-tests/dma/${rom}.gb
        ${gb_cgb_registers} BUDGET_FRAMES 180 ${expect})
    endforeach()
    set(others "")
  endif()
  gb_cgb_test(mealybug-dma-${name} ${model} "${others}"
    ROM mealybug-tearoom-tests/dma/${rom}.gb
    ${gb_cgb_registers} BUDGET_FRAMES 180 ${expect})
endforeach()

# --- SameSuite ---------------------------------------------------------------
# Fibonacci registers at LD B,B. The apu/ ROMs run from the boot ROM, so
# the APU starts as it leaves it, as the DMG-B's two do
# (same-suite.cmake, which gives div_write_trigger, div_write_trigger_10
# and ei_delay_halt their CGB models).
set(gb_same_suite_cgb_e cgb-e cgb-d)
# With no suffix and passing on the CGB-C, the model of a second row in the
# SameSuite ROM report (maintainer's decision, 2026-12-23;
# docs/research/phase-15.md, "Step 21: the report rows").
set(gb_same_suite_cgb_c
  apu/channel_3/channel_3_and_glitch
  apu/channel_3/channel_3_delay
  apu/channel_3/channel_3_first_sample
  apu/channel_3/channel_3_freq_change_delay
  apu/channel_3/channel_3_restart_delay
  apu/channel_3/channel_3_restart_during_delay
  apu/channel_3/channel_3_restart_stop_delay
  apu/channel_3/channel_3_shift_delay
  apu/channel_3/channel_3_shift_skip_delay
  apu/channel_3/channel_3_stop_delay
  apu/channel_3/channel_3_stop_div
  apu/channel_3/channel_3_wave_ram_dac_on_rw
  apu/channel_3/channel_3_wave_ram_locked_write
  apu/channel_3/channel_3_wave_ram_sync
  apu/div_trigger_volume_10
  apu/div_write_trigger_volume
  apu/div_write_trigger_volume_10)
# With no suffix and failing on SameBoy's AGB, whose APU parts from the
# CGB-E's there (docs/research/phase-16.md, M3): SameSuite verified no ROM
# but its -A one on an AGB, so they say nothing of it and are not
# registered. CH3's three fail on gb-c's AGB as on SameBoy's, which
# tests/sameboy-compare/agb.cmake holds; channel_4_freq_change passes,
# since gb-c leaves the AGB's NR43 glitch out (Q4).
set(gb_same_suite_not_on_agb
  channel_3_restart_during_delay channel_3_wave_ram_locked_write
  channel_3_wave_ram_sync channel_4_freq_change)
foreach(rom
    apu/channel_1/channel_1_align
    apu/channel_1/channel_1_align_cpu
    apu/channel_1/channel_1_delay
    apu/channel_1/channel_1_duty
    apu/channel_1/channel_1_duty_delay
    apu/channel_1/channel_1_extra_length_clocking-cgb0B
    apu/channel_1/channel_1_freq_change
    apu/channel_1/channel_1_freq_change_timing-cgb0BC
    apu/channel_1/channel_1_nrx2_glitch
    apu/channel_1/channel_1_nrx2_speed_change
    apu/channel_1/channel_1_restart
    apu/channel_1/channel_1_restart_nrx2_glitch
    apu/channel_1/channel_1_stop_div
    apu/channel_1/channel_1_stop_restart
    apu/channel_1/channel_1_sweep
    apu/channel_1/channel_1_sweep_restart
    apu/channel_1/channel_1_sweep_restart_2
    apu/channel_1/channel_1_volume
    apu/channel_1/channel_1_volume_div
    apu/channel_2/channel_2_align
    apu/channel_2/channel_2_align_cpu
    apu/channel_2/channel_2_delay
    apu/channel_2/channel_2_duty
    apu/channel_2/channel_2_duty_delay
    apu/channel_2/channel_2_extra_length_clocking-cgb0B
    apu/channel_2/channel_2_freq_change
    apu/channel_2/channel_2_nrx2_glitch
    apu/channel_2/channel_2_nrx2_speed_change
    apu/channel_2/channel_2_restart
    apu/channel_2/channel_2_restart_nrx2_glitch
    apu/channel_2/channel_2_stop_div
    apu/channel_2/channel_2_stop_restart
    apu/channel_2/channel_2_volume
    apu/channel_2/channel_2_volume_div
    apu/channel_3/channel_3_and_glitch
    apu/channel_3/channel_3_delay
    apu/channel_3/channel_3_extra_length_clocking-cgb0
    apu/channel_3/channel_3_first_sample
    apu/channel_3/channel_3_freq_change_delay
    apu/channel_3/channel_3_restart_delay
    apu/channel_3/channel_3_restart_during_delay
    apu/channel_3/channel_3_restart_stop_delay
    apu/channel_3/channel_3_shift_delay
    apu/channel_3/channel_3_shift_skip_delay
    apu/channel_3/channel_3_stop_delay
    apu/channel_3/channel_3_stop_div
    apu/channel_3/channel_3_wave_ram_dac_on_rw
    apu/channel_3/channel_3_wave_ram_locked_write
    apu/channel_3/channel_3_wave_ram_sync
    apu/channel_4/channel_4_align
    apu/channel_4/channel_4_delay
    apu/channel_4/channel_4_equivalent_frequencies
    apu/channel_4/channel_4_extra_length_clocking-cgb0B
    apu/channel_4/channel_4_freq_change
    apu/channel_4/channel_4_frequency_alignment
    apu/channel_4/channel_4_lfsr
    apu/channel_4/channel_4_lfsr15
    apu/channel_4/channel_4_lfsr_15_7
    apu/channel_4/channel_4_lfsr_7_15
    apu/channel_4/channel_4_lfsr_restart
    apu/channel_4/channel_4_lfsr_restart_fast
    apu/channel_4/channel_4_volume_div
    apu/div_trigger_volume_10
    apu/div_write_trigger_volume
    apu/div_write_trigger_volume_10
    dma/gbc_dma_cont
    dma/gdma_addr_mask
    dma/hdma_lcd_off
    dma/hdma_mode0
    ppu/blocking_bgpi_increase)
  get_filename_component(file "${rom}" NAME)
  get_filename_component(dir "${rom}" DIRECTORY)
  string(REGEX REPLACE "/.*" "" family "${dir}")
  string(TOLOWER "${file}" name)
  string(REPLACE "_" "-" name "${name}")
  if(file MATCHES "-cgb[0-9A-E]+$")
    gb_cgb_models_of(model others ${file})
  else()
    set(model cgb-e)
    set(others cgb-d)
  endif()
  # The AGB, a gate test of phase 16, where SameBoy's AGB passes a ROM
  # with no suffix.
  if(NOT file MATCHES "-cgb[0-9A-E]+$"
     AND NOT file IN_LIST gb_same_suite_not_on_agb)
    list(APPEND others agb-a)
  endif()
  set(boot "")
  set(frames 180)
  if(family STREQUAL "apu")
    set(boot BOOT_ROM ${GB_BOOT_ROM_${model}})
    set(frames 600)
  endif()
  # channel_1_sweep_restart_2 needs the E's longer CH1 restart hold;
  # SameBoy's CGB-D fails it with the DMG's hold, and the D follows
  # SameBoy (maintainer's decision, 2026-12-21; phase-15.md, "Step 16 as
  # built"), so its D row is registered apart, EXPECT fail.
  if(file STREQUAL "channel_1_sweep_restart_2")
    list(REMOVE_ITEM others cgb-d)
    gb_cgb_test(same-suite-${family}-${name}@cgb-d cgb-d ""
      ROM same-suite/${rom}.gb BOOT_ROM ${GB_BOOT_ROM_cgb-d}
      ${gb_cgb_registers} BUDGET_FRAMES ${frames} EXPECT fail)
  endif()
  # The 17 the SameSuite ROM report shows on the CGB-C too.
  if(rom IN_LIST gb_same_suite_cgb_c)
    list(APPEND others cgb-c)
  endif()
  gb_cgb_test(same-suite-${family}-${name} ${model} "${others}"
    ROM same-suite/${rom}.gb ${boot}
    ${gb_cgb_registers} BUDGET_FRAMES ${frames})
endforeach()
# channel_1_freq_change_timing-cgbDE changes CH1's period with NR14 at
# every M-cycle of a duty step, in single and in double speed. Its double
# speed row needs H6 (docs/HACKS.md; phase-15.md, "Step 14 as built"), so
# without GB_HACKS it is expected to fail, and each model is registered
# apart (GbRomTest.cmake).
set(gb_same_suite_hack_expect "")
if(NOT GB_HACKS)
  set(gb_same_suite_hack_expect EXPECT fail)
endif()
foreach(model cgb-e cgb-d)
  set(name same-suite-apu-channel-1-freq-change-timing-cgbde)
  if(NOT model STREQUAL "cgb-e")
    string(APPEND name "@${model}")
  endif()
  gb_rom_test(${name} PHASE 15 SOURCE game-boy-test-roms MODEL ${model}
    ROM same-suite/apu/channel_1/channel_1_freq_change_timing-cgbDE.gb
    BOOT_ROM ${GB_BOOT_ROM_${model}}
    ${gb_cgb_registers} BUDGET_FRAMES 600 ${gb_same_suite_hack_expect}
    LABELS gate needs-hack model-${model})
endforeach()
# channel_3_extra_length_clocking-cgbB needs H9 (docs/HACKS.md;
# phase-15.md, "Step 18 as built"): SameBoy's CGB-B fails it.
gb_rom_test(same-suite-apu-channel-3-extra-length-clocking-cgbb PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-b
  ROM same-suite/apu/channel_3/channel_3_extra_length_clocking-cgbB.gb
  BOOT_ROM ${GB_BOOT_ROM_cgb-b}
  ${gb_cgb_registers} BUDGET_FRAMES 600 ${gb_same_suite_hack_expect}
  LABELS gate needs-hack model-cgb-b)

# --- Blargg ------------------------------------------------------------------
# cgb_sound as dmg_sound (blargg.cmake): the twelve singles report on
# $A000 and the combined ROM is judged by its picture; from the boot ROM.
# interrupt_time prints its result and is judged by its picture, c-sp's
# 2 emulated seconds (blargg/game-boy-test-roms-howto.md).
foreach(rom "01-registers" "02-len ctr" "03-trigger" "04-sweep"
    "05-sweep details" "06-overflow on trigger" "07-len sweep period sync"
    "08-len ctr during power" "09-wave read while on"
    "10-wave trigger while on" "11-regs after power" "12-wave")
  string(REPLACE " " "-" name "${rom}")
  gb_cgb_test(blargg-cgb-sound-${name} cgb-e ""
    ROM "blargg/cgb_sound/rom_singles/${rom}.gb"
    BOOT_ROM cgbe-boot-rom
    ${gb_blargg_memory} BUDGET_FRAMES 1750)
endforeach()
# On a real CGB-B, 03-trigger fails with code $04 (c-sp, blargg/game-boy-
# test-roms-howto.md, note 1): the extra length clock of an NRx4 write
# with bit 6 clear (docs/research/phase-15.md, "Step 18 as built").
gb_cgb_test(blargg-cgb-sound-03-trigger-cgbb cgb-b ""
  ROM "blargg/cgb_sound/rom_singles/03-trigger.gb"
  BOOT_ROM ${GB_BOOT_ROM_cgb-b}
  DETECTOR memory-byte STOP memory-result
  MEMORY ADDRESS 0xA000 PASS 0x04 RUNNING 0x80 SIGNATURE 0xA001 0xDE 0xB0 0x61
  BUDGET_FRAMES 1750)
gb_cgb_test(blargg-cgb-sound cgb-e ""
  ROM blargg/cgb_sound/cgb_sound.gb
  BOOT_ROM cgbe-boot-rom
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 2700
  REFERENCE blargg/cgb_sound/cgb_sound-cgb.png COLOURS replicate)
gb_cgb_test(blargg-interrupt-time cgb-e ""
  ROM blargg/interrupt_time/interrupt_time.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 120
  REFERENCE blargg/interrupt_time/interrupt_time-cgb.png COLOURS replicate)

# --- The acid tests ----------------------------------------------------------
# cgb-acid2 from the post-boot state (D17, step 4); dmg-acid2 on a CGB
# from the boot ROM, which gives it its colours (step 5).
gb_cgb_test(cgb-acid2 cgb-e ""
  ROM cgb-acid2/cgb-acid2.gbc
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 90
  REFERENCE cgb-acid2/cgb-acid2.png COLOURS replicate)
gb_cgb_test(dmg-acid2@cgb-e cgb-e ""
  ROM dmg-acid2/dmg-acid2.gb
  BOOT_ROM cgbe-boot-rom
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 600
  REFERENCE dmg-acid2/dmg-acid2-cgb.png COLOURS replicate)
# Held-out (D25).
gb_rom_test(cgb-acid-hell PHASE 15
  SOURCE game-boy-test-roms
  ROM cgb-acid-hell/cgb-acid-hell.gbc
  MODEL cgb-e
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 90
  REFERENCE cgb-acid-hell/cgb-acid-hell.png COLOURS replicate
  LABELS held-out model-cgb-e)

# --- daid (GBEmulatorShootout, testroms/daid.py) ------------------------------
# The shootout's pictures, with no end signal: judged at its runtime,
# 0.5 s, 30 frames, on the last complete frame, as the DMG's are
# (shootout.cmake). <ROM> <picture>. The three .gb ROMs are DMG
# cartridges whose pictures carry the boot ROM's compatibility colours:
# they start with no boot ROM, as the shootout's runtime counts, so they
# lean on D19's palette set $00 being the boot ROM's choice for them,
# which D9 leaves to step 5 to check (SameBoy's CGB-E from cgbE_boot.bin
# gives the three pictures; stop_instr.gbc.png is all black and pins
# little).
set(gb_daid_cgb
  ppu_scanline_bgp.gb          ppu_scanline_bgp.gbc.png
  stop_instr.gb                stop_instr.gbc.png
  stop_instr_gbc_mode3.gb      stop_instr_gbc_mode3.png
  speed_switch_timing_div.gbc  speed_switch_timing_div.png
  speed_switch_timing_ly.gbc   speed_switch_timing_ly.png
  speed_switch_timing_stat.gbc speed_switch_timing_stat.png)
while(gb_daid_cgb)
  list(POP_FRONT gb_daid_cgb rom picture)
  get_filename_component(name "${rom}" NAME_WE)
  string(REPLACE "_" "-" name "${name}")
  gb_rom_test(daid-${name}@cgb-e PHASE 15
    SOURCE gbemu-shootout
    ROM daid/${rom}
    MODEL cgb-e
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
    REFERENCE daid/${picture} COLOURS replicate
    LABELS gate model-cgb-e)
endwhile()

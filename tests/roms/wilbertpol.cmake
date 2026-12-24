# wilbertpol's extension of the Mooneye suite in the phase 4 held-out
# (docs/research/phase-4.md, D10): one of the candidates phase 1 left open
# (docs/research/phase-1.md, open questions).
#
# acceptance/timer/timer_if: when the timer overflow sets IF. Its tests
# predate LD B,B: they end by fetching $ED, Mooneye's 2016 exit, with the
# Fibonacci registers on a pass (c-sp v7.0,
# mooneye-test-suite-wilbertpol/game-boy-test-roms-howto.md), hence the
# stop condition ed.
#
# Budget: gb-cycle's timeout_frames for wilbertpol-acceptance (data, not
# logic).
#
# PHASE 4, held-out: disabled until phase 4 closes (GB_RUN_HELD_OUT=ON).

gb_rom_test(wilbertpol-acceptance-timer-timer-if PHASE 4
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite-wilbertpol/acceptance/timer/timer_if.gb
  DETECTOR mooneye-registers STOP ed BUDGET_FRAMES 180
  LABELS held-out)

# The rest of the suite on the DMG-B, registered for the wilbertpol ROM
# report (tests/roms/reports/wilbertpol.toml; maintainer's decision,
# 2026-12-12): no gate names them, so they carry no label of their own, as
# daid's stop_instr (shootout.cmake).
# Every ROM below has no suffix, -GS, -G or -dmg, so none excludes the
# DMG-B (AGENTS.md, "The DMG is a DMG-B"); the -C, -A and -cgb ROMs wait
# for their models, the -S, -sgb and -sgb2 ROMs are at the end of this
# file, and misc/boot_regs-mgb is in mooneye.cmake. PHASE 4: they need the PPU and no later phase's work, but
# for the two below that read the APU's registers.
function(gb_wilbertpol_report budget)
  foreach(rom IN LISTS ARGN)
    string(TOLOWER "${rom}" name)
    string(REGEX REPLACE "[/_]" "-" name "${name}")
    gb_rom_test(wilbertpol-${name} PHASE 4
      SOURCE game-boy-test-roms
      ROM mooneye-test-suite-wilbertpol/${rom}.gb
      DETECTOR mooneye-registers STOP ed BUDGET_FRAMES ${budget})
  endforeach()
endfunction()

gb_wilbertpol_report(180
  acceptance/add_sp_e_timing
  acceptance/bits/mem_oam
  acceptance/bits/reg_f
  acceptance/boot_regs-dmg
  acceptance/call_cc_timing
  acceptance/call_cc_timing2
  acceptance/call_timing
  acceptance/call_timing2
  acceptance/di_timing-GS
  acceptance/div_timing
  acceptance/ei_timing
  acceptance/gpu/hblank_ly_scx_timing-GS
  acceptance/gpu/hblank_ly_scx_timing_nops
  acceptance/gpu/hblank_ly_scx_timing_variant_nops
  acceptance/gpu/intr_0_timing
  acceptance/gpu/intr_1_2_timing-GS
  acceptance/gpu/intr_1_timing
  acceptance/gpu/intr_2_0_timing
  acceptance/gpu/intr_2_mode0_scx1_timing_nops
  acceptance/gpu/intr_2_mode0_scx2_timing_nops
  acceptance/gpu/intr_2_mode0_scx3_timing_nops
  acceptance/gpu/intr_2_mode0_scx4_timing_nops
  acceptance/gpu/intr_2_mode0_scx5_timing_nops
  acceptance/gpu/intr_2_mode0_scx6_timing_nops
  acceptance/gpu/intr_2_mode0_scx7_timing_nops
  acceptance/gpu/intr_2_mode0_scx8_timing_nops
  acceptance/gpu/intr_2_mode0_timing
  acceptance/gpu/intr_2_mode3_timing
  acceptance/gpu/intr_2_oam_ok_timing
  acceptance/gpu/intr_2_timing
  acceptance/gpu/lcdon_mode_timing
  acceptance/gpu/ly00_01_mode0_2
  acceptance/gpu/ly00_mode0_2-GS
  acceptance/gpu/ly00_mode1_0-GS
  acceptance/gpu/ly00_mode2_3
  acceptance/gpu/ly00_mode3_0
  acceptance/gpu/ly143_144_145
  acceptance/gpu/ly143_144_152_153
  acceptance/gpu/ly143_144_mode0_1
  acceptance/gpu/ly143_144_mode3_0
  acceptance/gpu/ly_lyc-GS
  acceptance/gpu/ly_lyc_0-GS
  acceptance/gpu/ly_lyc_0_write-GS
  acceptance/gpu/ly_lyc_144-GS
  acceptance/gpu/ly_lyc_153-GS
  acceptance/gpu/ly_lyc_153_write-GS
  acceptance/gpu/ly_lyc_write-GS
  acceptance/gpu/ly_new_frame-GS
  acceptance/gpu/stat_irq_blocking
  acceptance/gpu/stat_write_if-GS
  acceptance/gpu/vblank_if_timing
  acceptance/gpu/vblank_stat_intr-GS
  acceptance/halt_ime0_ei
  acceptance/halt_ime0_nointr_timing
  acceptance/halt_ime1_timing
  acceptance/halt_ime1_timing2-GS
  acceptance/if_ie_registers
  acceptance/intr_timing
  acceptance/jp_cc_timing
  acceptance/jp_timing
  acceptance/ld_hl_sp_e_timing
  acceptance/oam_dma_restart
  acceptance/oam_dma_start
  acceptance/oam_dma_timing
  acceptance/pop_timing
  acceptance/push_timing
  acceptance/rapid_di_ei
  acceptance/ret_cc_timing
  acceptance/ret_timing
  acceptance/reti_intr_timing
  acceptance/reti_timing
  acceptance/rst_timing
  acceptance/timer/div_write
  acceptance/timer/rapid_toggle
  acceptance/timer/tim00
  acceptance/timer/tim00_div_trigger
  acceptance/timer/tim01
  acceptance/timer/tim01_div_trigger
  acceptance/timer/tim10
  acceptance/timer/tim10_div_trigger
  acceptance/timer/tim11
  acceptance/timer/tim11_div_trigger
  acceptance/timer/tima_reload
  acceptance/timer/tima_write_reloading
  acceptance/timer/tma_write_reloading
  emulator-only/mbc1_rom_4banks)

# The sprite timing tests run past 180 frames (232 for the first), as
# Mooneye's own intr_2_mode0_timing_sprites does: its budget of 300
# (mooneye.cmake).
gb_wilbertpol_report(300
  acceptance/gpu/intr_2_mode0_timing_sprites
  acceptance/gpu/intr_2_mode0_timing_sprites_nops
  acceptance/gpu/intr_2_mode0_timing_sprites_scx1_nops
  acceptance/gpu/intr_2_mode0_timing_sprites_scx2_nops
  acceptance/gpu/intr_2_mode0_timing_sprites_scx3_nops
  acceptance/gpu/intr_2_mode0_timing_sprites_scx4_nops)

# bits/unused_hwio-GS and boot_hwio-G read the APU registers' unused bits
# and post-boot values, so they are phase 8's and run with the boot ROM,
# with its budget, as Mooneye's own copies (mooneye.cmake, "Phase 8").
foreach(rom acceptance/bits/unused_hwio-GS acceptance/boot_hwio-G)
  string(TOLOWER "${rom}" name)
  string(REGEX REPLACE "[/_]" "-" name "${name}")
  gb_rom_test(wilbertpol-${name} PHASE 8
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite-wilbertpol/${rom}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR mooneye-registers STOP ed BUDGET_FRAMES 600)
endforeach()

# manual-only/sprite_priority is judged by its screen, against c-sp's
# sprite_priority-dmg.png (the same bytes as Mooneye's own, mooneye.cmake,
# rung 1). It fetches $ED 7 frames in, while the first frame after the LCD
# turns on is still being drawn, so the last complete frame at $ED is not
# the picture (335 pixels differ, the first one still unwritten). $ED
# locks the CPU (Pan Docs, "CPU Instruction Set") and the PPU draws on.
# The frame that ends at the first VBlank after it is the first one after
# the LCD turns on, which a DMG does not show and SameBoy hands over blank
# (GB_FRAMESKIP_LCD_TURNED_ON, Core/display.c:223); the one that ends at
# the second VBlank is the first shown, and it is the one judged.
gb_rom_test(wilbertpol-manual-only-sprite-priority PHASE 4
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite-wilbertpol/manual-only/sprite_priority.gb
  DETECTOR framebuffer STOP ed BUDGET_FRAMES 180 FRAMES_AFTER_STOP 2
  REFERENCE mooneye-test-suite-wilbertpol/manual-only/sprite_priority-dmg.png
  PALETTE FFFFFF AAAAAA 555555 000000)

# The suite's three Super Game Boy ROMs, registered for the same report
# once phase 13 gave the core its SGB models: misc/boot_hwio-S and
# misc/boot_regs-sgb on the SGB, misc/boot_regs-sgb2 on the SGB2, each on
# the one model its report row names. They are wilbertpol's copies of
# Mooneye's own boot tests (mooneye.cmake, "Phase 13") and start from the
# post-boot state, as misc/boot_regs-mgb does there.
gb_rom_test(wilbertpol-misc-boot-hwio-s PHASE 13
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite-wilbertpol/misc/boot_hwio-S.gb
  MODEL sgb
  DETECTOR mooneye-registers STOP ed BUDGET_FRAMES 180)
foreach(model sgb sgb2)
  gb_rom_test(wilbertpol-misc-boot-regs-${model} PHASE 13
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite-wilbertpol/misc/boot_regs-${model}.gb
    MODEL ${model}
    DETECTOR mooneye-registers STOP ed BUDGET_FRAMES 180)
endforeach()

# The suite's CGB rows on the CGB-E, phase 15's held-out (D25;
# docs/research/phase-15.md, "Step 21: the report rows"): the -C ROMs, the
# -cgb one and sprite_priority in a CGB's colours. The ones that read what
# the boot ROM leaves run from it, as Mooneye's own copies do (cgb.cmake).
# ly_lyc_0_write-C and ly_lyc_write-C write LYC in a line's first two dots
# and need H4 (docs/HACKS.md): without GB_HACKS they are expected to fail.
#
# PHASE 15, held-out.
foreach(rom
    acceptance/gpu/hblank_ly_scx_timing-C
    acceptance/gpu/ly00_mode1_2-C
    acceptance/gpu/ly_lyc-C
    acceptance/gpu/ly_lyc_0-C
    acceptance/gpu/ly_lyc_0_write-C
    acceptance/gpu/ly_lyc_144-C
    acceptance/gpu/ly_lyc_153-C
    acceptance/gpu/ly_lyc_153_write-C
    acceptance/gpu/ly_lyc_write-C
    acceptance/gpu/ly_new_frame-C
    acceptance/gpu/stat_write_if-C
    misc/bits/unused_hwio-C
    misc/boot_hwio-C
    misc/boot_regs-cgb
    misc/gpu/vblank_stat_intr-C)
  string(TOLOWER "${rom}" name)
  string(REGEX REPLACE "[/_]" "-" name "${name}")
  set(start BUDGET_FRAMES 180)
  if(rom MATCHES "hwio|boot_regs")
    set(start BOOT_ROM ${GB_BOOT_ROM_cgb-e} BUDGET_FRAMES 600)
  endif()
  set(expect)
  set(hack)
  if(rom MATCHES "/ly_lyc(_0)?_write-C$")
    set(hack needs-hack)
    if(NOT GB_HACKS)
      set(expect EXPECT fail)
    endif()
  endif()
  gb_rom_test(wilbertpol-${name} PHASE 15
    SOURCE game-boy-test-roms MODEL cgb-e
    ROM mooneye-test-suite-wilbertpol/${rom}.gb
    DETECTOR mooneye-registers STOP ed ${start} ${expect}
    LABELS held-out ${hack} model-cgb-e)
endforeach()
gb_rom_test(wilbertpol-manual-only-sprite-priority@cgb-e PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-e
  ROM mooneye-test-suite-wilbertpol/manual-only/sprite_priority.gb
  BOOT_ROM ${GB_BOOT_ROM_cgb-e}
  DETECTOR framebuffer STOP ed BUDGET_FRAMES 600 FRAMES_AFTER_STOP 2
  REFERENCE mooneye-test-suite-wilbertpol/manual-only/sprite_priority-cgb.png
  COLOURS replicate
  LABELS held-out model-cgb-e)

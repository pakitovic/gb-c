# Phase 16: the AGB (docs/research/phase-16.md, D2, D8).
#
# Step 2: the state the boot ROM leaves (M1), on the ROMs verified on a
# Game Boy Advance. Each runs from the state the core sets itself, from
# cgb_agb_boot.bin, the AGB-A's, and from cgb_agb0_boot.bin, the AGB-0's,
# which is the same model with that boot ROM (D2). Mooneye's README names
# the units each suffix was run on: -A the AGB and AGS alone, -C the CGB,
# AGB and AGS.
#
# Step 3: the suites whose tests are not about the boot. Most reach the
# AGB through the lists of the model their ROM is registered on first:
#   - Mooneye's tests with no suffix (mooneye.cmake, gb_mooneye_test()),
#     whose README marks them as passing on the AGB and the AGS, and its -C
#     ones (cgb.cmake);
#   - AGE's ROMs and pictures of the CGB-E (cgb.cmake, age.cmake) and
#     SameSuite's ROMs with no suffix (cgb.cmake, same-suite.cmake), which
#     name no AGB: where SameBoy's AGB passes them, and three of AGE's
#     where it does not and gb-c's CGB-E follows AGE (cgb.cmake);
#   - AntonioND's, in gbc-hw-tests.cmake.
# The rest are here.
set(gb_agb_registers DETECTOR mooneye-registers STOP ld-b-b)
foreach(rom boot_regs-A boot_div-A boot_hwio-C)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  gb_rom_test(mooneye-misc-${name}@agb-a PHASE 16
    SOURCE game-boy-test-roms MODEL agb-a
    ROM mooneye-test-suite/misc/${rom}.gb
    ${gb_agb_registers} BUDGET_FRAMES 180
    LABELS gate model-agb-a)
  foreach(boot agb agb0)
    gb_rom_test(mooneye-misc-${name}-${boot}-boot-rom@agb-a PHASE 16
      SOURCE game-boy-test-roms MODEL agb-a
      ROM mooneye-test-suite/misc/${rom}.gb
      BOOT_ROM ${boot}-boot-rom
      ${gb_agb_registers} BUDGET_FRAMES 600
      LABELS gate model-agb-a)
  endforeach()
endforeach()

# sprite_priority has no suffix and is judged by its screen, a DMG
# cartridge in the colours the boot ROM chose: the CGB's picture.
gb_rom_test(mooneye-manual-only-sprite-priority@agb-a PHASE 16
  SOURCE game-boy-test-roms MODEL agb-a
  ROM mooneye-test-suite/manual-only/sprite_priority.gb
  BOOT_ROM agb-boot-rom
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 600
  REFERENCE mooneye-test-suite/manual-only/sprite_priority-cgb.png
  COLOURS replicate
  LABELS gate model-agb-a)

# Mealybug's hdma_during_halt-C, by Mooneye's suffix. hdma_timing-C, its
# neighbour, fails on the AGB as it does on the CGB-E (cgb.cmake), in
# gb-c and in SameBoy, and is not registered.
gb_rom_test(mealybug-dma-hdma-during-halt-c@agb-a PHASE 16
  SOURCE game-boy-test-roms MODEL agb-a
  ROM mealybug-tearoom-tests/dma/hdma_during_halt-C.gb
  ${gb_agb_registers} BUDGET_FRAMES 180
  LABELS gate model-agb-a)

# SameSuite's one ROM verified on an AGB alone: CH1's period changed with
# NR14. The AGB steps the duty position back with an odd countdown alone,
# as the CGB-C, where the CGB-D and E do with any (M3; docs/HACKS.md, H6).
gb_rom_test(same-suite-apu-channel-1-freq-change-timing-a PHASE 16
  SOURCE game-boy-test-roms MODEL agb-a
  ROM same-suite/apu/channel_1/channel_1_freq_change_timing-A.gb
  BOOT_ROM agb-boot-rom
  ${gb_agb_registers} BUDGET_FRAMES 600
  LABELS gate model-agb-a)

# Gambatte's 17 pictures of a GBA, BGP written in mode 3, the only PPU
# pictures with an AGB reference (M6). DMG cartridges, whose colours 0 and
# 3 the boot ROM leaves white and black. 15 frames from the post-boot
# state, as gambatte.cmake runs the DMG's; with the boot ROM, the same
# result (measured, step 3). The four of halt/ are compared as published.
# The other 13 have black and white the other way round from what the ROM
# writes, so they are compared with a copy that swaps the two and moves no
# pixel (references/make_references.py).
foreach(rom
    dmgpalette_during_m3/dmgpalette_during_m3_2
    dmgpalette_during_m3/dmgpalette_during_m3_3
    dmgpalette_during_m3/dmgpalette_during_m3_4
    dmgpalette_during_m3/dmgpalette_during_m3_5
    dmgpalette_during_m3/lycint_dmgpalette_during_m3_1
    dmgpalette_during_m3/lycint_dmgpalette_during_m3_2
    dmgpalette_during_m3/lycint_dmgpalette_during_m3_3
    dmgpalette_during_m3/lycint_dmgpalette_during_m3_4
    dmgpalette_during_m3/scx3/dmgpalette_during_m3_1
    dmgpalette_during_m3/scx3/dmgpalette_during_m3_2
    dmgpalette_during_m3/scx3/dmgpalette_during_m3_3
    dmgpalette_during_m3/scx3/dmgpalette_during_m3_4
    dmgpalette_during_m3/scx3/dmgpalette_during_m3_5
    halt/lycint_dmgpalette_during_m3_1
    halt/lycint_dmgpalette_during_m3_2
    halt/lycint_dmgpalette_during_m3_3
    halt/lycint_dmgpalette_during_m3_4)
  string(REGEX REPLACE "[/_]" "-" name "${rom}")
  set(reference gambatte/${rom}_gba.png)
  if(rom MATCHES "^dmgpalette_during_m3/")
    string(REGEX REPLACE "^dmgpalette_during_m3/" "" swapped "${rom}")
    string(REGEX REPLACE "[/_]" "-" swapped "${swapped}")
    set(reference
      "${CMAKE_CURRENT_LIST_DIR}/references/gambatte-${swapped}-gba.png")
  endif()
  gb_rom_test(gambatte-${name}@agb-a PHASE 16
    SOURCE game-boy-test-roms MODEL agb-a
    ROM gambatte/${rom}.gb
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 15
    REFERENCE "${reference}" COLOURS replicate
    LABELS gate model-agb-a)
endforeach()

# Held-out (docs/ROADMAP.md, phase 16 gate): wilbertpol's copy of
# boot_regs-A, disabled until the phase closes.
gb_rom_test(wilbertpol-misc-boot-regs-a PHASE 16
  SOURCE game-boy-test-roms MODEL agb-a
  ROM mooneye-test-suite-wilbertpol/misc/boot_regs-A.gb
  DETECTOR mooneye-registers STOP ed BUDGET_FRAMES 180
  LABELS held-out model-agb-a)

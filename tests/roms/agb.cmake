# Phase 16: the AGB (docs/research/phase-16.md, D2, D8).
#
# Step 2: the state the boot ROM leaves (M1), on the ROMs verified on a
# Game Boy Advance. Each runs from the state the core sets itself, from
# cgb_agb_boot.bin, the AGB-A's, and from cgb_agb0_boot.bin, the AGB-0's,
# which is the same model with that boot ROM (D2). Mooneye's README names
# the units each suffix was run on: -A the AGB and AGS alone, -C the CGB,
# AGB and AGS.
#
# The lists of the suites whose tests are not about the boot are step 3's.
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

# SameSuite in the phase 4 held-out (docs/research/phase-4.md, D10): one of
# the candidates phase 1 left open (docs/research/phase-1.md, open
# questions).
#
# interrupt/ei_delay_halt: EI followed by HALT with an interrupt pending,
# the delayed EI against the HALT wake-up. Ends with LD B,B and the
# Fibonacci registers (c-sp v7.0, same-suite/game-boy-test-roms-howto.md).
#
# Budget: gb-cycle's timeout_frames for samesuite-interrupt (data, not
# logic).
#
# PHASE 4, held-out: disabled until phase 4 closes (GB_RUN_HELD_OUT=ON).

gb_rom_test(same-suite-interrupt-ei-delay-halt PHASE 4
  SOURCE game-boy-test-roms
  ROM same-suite/interrupt/ei_delay_halt.gb
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 180
  LABELS held-out)

# Phase 8 (docs/research/phase-8.md, "ROM test lists"): the two SameSuite
# APU tests checked on a DMG-B. A DIV write that clocks the frame
# sequencer while a channel is triggered. Fibonacci registers at LD B,B;
# with the boot ROM, as SameBoy (DMG-B) reaches LD B,B by frame 397: 600
# frames.
#
# PHASE 8: pending (pending.cmake) until the frame sequencer and the
# pulse channels land (D22, fourth step).
foreach(rom div_write_trigger div_write_trigger_10)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(same-suite-apu-${name} PHASE 8
    SOURCE game-boy-test-roms
    ROM same-suite/apu/${rom}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate)
endforeach()

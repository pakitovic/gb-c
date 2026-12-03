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

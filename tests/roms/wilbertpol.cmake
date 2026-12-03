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

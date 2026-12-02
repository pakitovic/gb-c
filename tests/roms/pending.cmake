# Pending ROM tests of the active phase (docs/research/phase-2.md, D10,
# applied to ROM tests when phase 3 became active; cmake/GbRomTest.cmake).
#
# A pending test is registered WILL_FAIL: it is green while it fails, because
# the mechanism it checks has not landed yet. The change that lands a
# mechanism removes its tests from this list in the same commit, which turns
# them red until they pass (test first, AGENTS.md). The list is empty when
# the phase closes. Held-out tests are never listed: they are disabled
# instead until the phase closes.
#
# Phase 3 started with every gate test pending: the core had no bus, timer
# or serial port yet. The bus with real IF and IE (phase-3.md, D8, first
# change) let the phase 2 CPU pass Mooneye ei_sequence, ei_timing,
# rapid_di_ei, reti_intr_timing, if_ie_registers, bits/reg_f and instr/daa.
# timer/div_write passes too, because a core with no timer never raises the
# interrupt it waits for; it stays a gate test so the timer cannot break it.

set(GB_ROM_PENDING
  # Blargg (blargg.cmake)
  blargg-cpu-instrs
  blargg-cpu-instrs-01-special
  blargg-cpu-instrs-02-interrupts
  blargg-cpu-instrs-03-op-sp-hl
  blargg-cpu-instrs-04-op-r-imm
  blargg-cpu-instrs-05-op-rp
  blargg-cpu-instrs-06-ld-r-r
  blargg-cpu-instrs-07-jr-jp-call-ret-rst
  blargg-cpu-instrs-08-misc-instrs
  blargg-cpu-instrs-09-op-r-r
  blargg-cpu-instrs-10-bit-ops
  blargg-cpu-instrs-11-op-a-hl
  blargg-instr-timing
  blargg-mem-timing
  blargg-mem-timing-01-read-timing
  blargg-mem-timing-02-write-timing
  blargg-mem-timing-03-modify-timing
  blargg-mem-timing-2
  blargg-mem-timing-2-01-read-timing
  blargg-mem-timing-2-02-write-timing
  blargg-mem-timing-2-03-modify-timing
  # Mooneye (mooneye.cmake)
  mooneye-acceptance-timer-rapid-toggle
  mooneye-acceptance-timer-tim00
  mooneye-acceptance-timer-tim00-div-trigger
  mooneye-acceptance-timer-tim01
  mooneye-acceptance-timer-tim01-div-trigger
  mooneye-acceptance-timer-tim10
  mooneye-acceptance-timer-tim10-div-trigger
  mooneye-acceptance-timer-tim11
  mooneye-acceptance-timer-tim11-div-trigger
  mooneye-acceptance-timer-tima-reload
  mooneye-acceptance-timer-tima-write-reloading
  mooneye-acceptance-timer-tma-write-reloading
  mooneye-acceptance-boot-div-dmgabcmgb
  mooneye-acceptance-boot-regs-dmgabc
  mooneye-acceptance-div-timing
  mooneye-acceptance-halt-ime1-timing
  mooneye-acceptance-intr-timing
  mooneye-acceptance-pop-timing
  mooneye-acceptance-serial-boot-sclk-align-dmgabcmgb
)

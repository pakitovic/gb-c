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
# The serial port (same change) then let Blargg's cpu_instrs report: every
# individual ROM but 02-interrupts, which needs the timer, passes.
# The timer (D8, second change) then let every timer test, div_timing,
# Blargg's timing ROMs and cpu_instrs/02-interrupts pass, and with them
# halt_ime1_timing, intr_timing and pop_timing from D8's fourth change,
# which time the CPU against timer interrupts. timer/div_write now passes
# because the DIV write zeroes the counter the timer watches.
# The post-boot state (D8's third change) then let boot_regs, boot_div and
# boot_sclk_align pass, and emptied the list.
#
# Phase 3 closed with the list empty, and phase 4 starts with it empty too:
# no phase 4 ROM test is registered yet. Its lists need decisions that
# belong to that phase (reference palettes, frame budgets, which tests;
# docs/research/phase-1.md, D3), so its dossier writes them, and each one
# joins this list until the mechanism it checks lands.

set(GB_ROM_PENDING)

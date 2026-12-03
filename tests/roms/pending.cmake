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
# Phase 3 closed with the list empty. Phase 4 registers its gate lists with
# every test pending (docs/research/phase-4.md, D11, first change): the core
# has no PPU and no OAM DMA yet. Each later change of D11 removes the tests
# of the rung it lands. Grouped by rung (docs/ROADMAP.md, phase 4 ladder).

set(GB_ROM_PENDING
  # Rung 1: functional raster.
  dmg-acid2
  mooneye-manual-only-sprite-priority
  # Rung 2: OAM access.
  mooneye-acceptance-bits-mem-oam
  # Rung 3: STAT, LY, LYC with a fixed-length mode 3 (and D7).
  mooneye-acceptance-ppu-intr-1-2-timing-gs
  mooneye-acceptance-ppu-intr-2-0-timing
  mooneye-acceptance-ppu-intr-2-mode3-timing
  mooneye-acceptance-ppu-intr-2-oam-ok-timing
  mooneye-acceptance-ppu-vblank-stat-intr-gs
  mooneye-acceptance-ppu-stat-irq-blocking
  mooneye-acceptance-ppu-stat-lyc-onoff
  mooneye-acceptance-di-timing-gs
  mooneye-acceptance-halt-ime0-ei
  mooneye-acceptance-halt-ime0-nointr-timing
  mooneye-acceptance-halt-ime1-timing2-gs
  mooneye-acceptance-interrupts-ie-push
  # Rung 4: LCD off/on and restart.
  mooneye-acceptance-ppu-lcdon-timing-gs
  mooneye-acceptance-ppu-lcdon-write-timing-gs
  # Rung 5: variable-length mode 3.
  mooneye-acceptance-ppu-hblank-ly-scx-timing-gs
  mooneye-acceptance-ppu-intr-2-mode0-timing
  mooneye-acceptance-ppu-intr-2-mode0-timing-sprites
  daid-ppu-scanline-bgp
  # Rung 6: OAM DMA and the CPU accesses timed with it (D7).
  mooneye-acceptance-oam-dma-basic
  mooneye-acceptance-oam-dma-reg-read
  mooneye-acceptance-oam-dma-start
  mooneye-acceptance-oam-dma-timing
  mooneye-acceptance-oam-dma-restart
  mooneye-acceptance-add-sp-e-timing
  mooneye-acceptance-call-timing
  mooneye-acceptance-call-timing2
  mooneye-acceptance-call-cc-timing
  mooneye-acceptance-call-cc-timing2
  mooneye-acceptance-jp-timing
  mooneye-acceptance-jp-cc-timing
  mooneye-acceptance-ld-hl-sp-e-timing
  mooneye-acceptance-push-timing
  mooneye-acceptance-ret-timing
  mooneye-acceptance-ret-cc-timing
  mooneye-acceptance-reti-timing
  mooneye-acceptance-rst-timing
  # Rung 7: OAM DMA conflict during mode 3.
  ashiepaws-strikethrough
  # Rung 8: post-boot visible state on the official boot ROM (D6, D9).
  ashiepaws-bully)

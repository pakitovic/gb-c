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
#
# The functional raster (D11's second change) let rung 1 pass, and with it
# five tests of later rungs, which leave the list in the same change:
# bits/mem_oam (rung 2) reads OAM back with the LCD off, where nothing locks
# it; stat_irq_blocking (rung 3) is the STAT line's rising edge, which the
# raster already models (phase-4.md, M2); halt_ime0_ei,
# halt_ime0_nointr_timing and interrupts/ie_push (rung 3) only need the
# VBlank and STAT requests. They stay gate tests of their rungs, so the
# rungs that refine the PPU cannot break them.
#
# STAT, LY and LYC at SameBoy's dots (D11's fourth change) let the rest of
# rung 3 pass, and with it lcdon_write_timing-GS (rung 4), which only needs
# the first line after turning the LCD on to scan no OAM, and
# intr_2_mode0_timing (rung 5), whose mode 0 needs no SCX or object
# penalty. Both leave the list in the same change.
#
# The DMG LCDC write landing one clock before its M-cycle (D11's fifth
# change) let lcdon_timing-GS pass, the last of rung 4, which leaves the
# list.
#
# The background fetcher and FIFO (D11's seventh change, first part) let
# hblank_ly_scx_timing-GS pass: mode 3 now ends SCX % 8 dots later. It
# leaves the list.
#
# The DMG palette write conflict (D11's seventh change, fourth part) let
# daid ppu_scanline_bgp pass, the last of rung 5, which leaves the list.

set(GB_ROM_PENDING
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

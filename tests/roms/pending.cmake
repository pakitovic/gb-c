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
#
# OAM DMA against the CPU (D11's eighth change, first part) let rung 6
# pass: the 18 Mooneye OAM DMA and *_timing ROMs leave the list. So does
# BullyGB (rung 8), whose DMA bus conflict checks were the last it
# failed: the boot ROM on gb-c (sixth change) and the power-on RAM
# (second change) had already given it the rest.
#
# OAM DMA against the PPU (D11's eighth change, second part) let Ashiepaws
# strikethrough pass, the last of rung 7, which leaves the list. Every
# phase 4 gate test now passes: the list is empty.
#
# Phase 4 closed with the list empty. Phase 5 registers its gate lists
# (docs/research/phase-5.md, D5, first step): the core has no OAM
# corruption yet. Blargg's oam_bug singles 1-lcd_sync, 3-non_causes and
# 6-timing_no_bug need none and pass, so they are not listed; the others
# and c-sp's aggregate wait for the write and IDU triggers (D5, third
# step) and the read trigger (fourth step).
#
# The write and IDU triggers (D5, third step) let 4-scanline_timing and
# 5-timing_bug pass, which leave the list.
#
# The read trigger (D5, fourth step) lets 2-causes, 8-instr_effect and
# the aggregate pass: the list is empty again.
#
# Phase 5 closed with the list empty. Phase 6 registers its gate lists
# (docs/research/phase-6.md, D6, first step): the core has no joypad and
# STOP only in its minimal form, and JOYP reads $FF. The gate tests that
# pass already are not listed: an unselected row raises no interrupt
# (joypad_buttons_dpad_interrupt, joypad_dpad_buttons_interrupt), nothing
# shows with neither row selected (the four joypad_none cases) and
# stop_immediate_exit ends on a blank screen. Grouped by gate criterion
# (docs/ROADMAP.md, phase 6).
#
# The joypad (D6, second step: JOYP's matrix and the edge on its lines)
# lets criteria 1, 2 and 5 pass: the post-boot $CF, docboy's joypad tests
# and their 22 visual cases, and tellinglys. They leave the list.

#
# STOP (D6, fourth step: its four branches, the DIV reset, the frozen
# counter and the wake-up) lets criteria 3 and 4 pass: docboy's four
# stop_joypad tests and its three timer tests in STOP. The list is empty.

#
# Phase 6 closed with the list empty. Phase 7 registers its gate lists
# (docs/research/phase-7.md, D18, first step): the loader refuses every
# header type but no mapper and MBC1 ($00-$03), so the MBC2, MBC3 and MBC5
# ROMs are rejected before they run. The gate tests that pass already are
# not listed: docboy's twelve MBC1 ROMs and gbmicrotest's mbc1_rom_banks
# and mbc1_ram_banks run on the phase 3 MBC1. Grouped by the mapper whose
# change removes them (D18, third to fifth steps). docboy's three
# edge-only latch ROMs are listed too: registered EXPECT fail (D20), they
# turn green only once MBC3 runs them to their failure.

set(GB_ROM_PENDING
  # MBC2 (D18, third step).
  mooneye-emulator-only-mbc2-bits-ramg
  mooneye-emulator-only-mbc2-bits-romb
  mooneye-emulator-only-mbc2-bits-unused
  mooneye-emulator-only-mbc2-ram
  mooneye-emulator-only-mbc2-rom-512kb
  mooneye-emulator-only-mbc2-rom-1mb
  mooneye-emulator-only-mbc2-rom-2mb
  # MBC5 (D18, fourth step).
  mooneye-emulator-only-mbc5-rom-512kb
  mooneye-emulator-only-mbc5-rom-1mb
  mooneye-emulator-only-mbc5-rom-2mb
  mooneye-emulator-only-mbc5-rom-4mb
  mooneye-emulator-only-mbc5-rom-8mb
  mooneye-emulator-only-mbc5-rom-16mb
  mooneye-emulator-only-mbc5-rom-32mb
  mooneye-emulator-only-mbc5-rom-64mb
  mooneye-acceptance-oam-dma-sources-gs
  docboy-mbc5-8mb-banks
  # MBC3 and its RTC (D18, fifth step).
  cpp-latch-rtc-test
  cpp-ramg-mbc3-test
  cpp-rtc-invalid-banks-test
  docboy-mbc3-rtc-initial-values
  docboy-mbc3-rtc-latch-0-to-1
  docboy-mbc3-rtc-latch-0-to-2
  docboy-mbc3-rtc-latch-0-to-3
  docboy-mbc3-rtc-latch-1-to-0
  docboy-mbc3-rtc-latch-1-to-1
  docboy-mbc3-rtc-latch-4-to-3
  docboy-mbc3-rtc-reset-on-write-minutes-multiple
  docboy-mbc3-rtc-reset-on-write-seconds-multiple
  docboy-mbc3-rtc-reset-on-write-seconds-round1
  docboy-mbc3-rtc-reset-on-write-seconds-round2
  docboy-mbc3-rtc-stopped
  docboy-mbc3-rtc-stopped-recover
  docboy-mbc3-rtc-unmap-tick-then-map
  docboy-mbc3-rtc-write-latch-read
  docboy-mbc3-rtc-write-latch-read-without-reload
  docboy-mbc3-rtc-write-out-of-range-tick
  docboy-mbc3-rtc-write-read-out-of-range
  docboy-mbc3-rtc-write-read-out-of-range-unused-bits
  docboy-mbc3-without-rtc-tick
  docboy-mbc3-rtc-gb-stopped-recover)

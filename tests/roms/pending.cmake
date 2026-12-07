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

#
# MBC2 (D18, third step) lets Mooneye's seven emulator-only/mbc2 ROMs
# pass: they leave the list.

#
# MBC5 (D18, fourth step) lets Mooneye's eight emulator-only/mbc5 ROMs,
# acceptance/oam_dma/sources-GS and docboy's mbc5_8mb_banks pass: they
# leave the list.

#
# MBC3 and its clock (D18, fifth step) let docboy's twenty-one MBC3 ROMs
# run (three of them to their EXPECT fail, D20) and CasualPokePlayer's
# three MBC3 ROMs pass: they leave the list, which is empty again.

#
# Phase 7 closed with the list empty. Phase 8 registers its gate lists
# (docs/research/phase-8.md, D22, first step): the core has no APU, so
# $FF10-$FF3F read $FF and nothing reaches the audio callback. The gate tests
# that pass already are not listed: Gambatte's outaudio0 ROMs, which expect
# silence, Mooneye's bits/unused_hwio-GS, whose checks hold on registers that
# read $FF, and 39 docboy ch3 read_wave ROMs that expect $FF from wave RAM
# while CH3 plays. They stay gate tests, so the APU cannot break them, but
# until it lands they prove nothing about sound. docboy's eleven sweep ROMs
# and Gambatte's ch1_init_reset_sweep_counter_timing_4, EXPECT fail (D25,
# D19), fail already and are not listed: if one of them starts passing, gb-c
# has left SameBoy's model. Gambatte's other two EXPECT fail ROMs,
# ch2_init_reset_env_counter_timing_5 and _11, expect silence, pass with no
# APU and are listed with the fourth step. CH4 has no gate ROM that fails yet
# (docboy's two ch4 length ROMs sit with the third step), so the seventh step
# has no group. Grouped by the D22 step that removes them.
set(GB_ROM_PENDING
  # Registers and power (D22, second step): decode, read masks, NR52,
  # the post-boot state.
  blargg-dmg-sound-01-registers
  blargg-dmg-sound-11-regs-after-power
  docboy-boot-regs-audio
  docboy-boot-regs-audio-off
  mooneye-acceptance-boot-hwio-dmgabcmgb
  # Frame sequencer and length (third step): DIV-APU, extra length
  # clocking, the length timers.
  blargg-dmg-sound-02-len-ctr
  blargg-dmg-sound-03-trigger
  blargg-dmg-sound-08-len-ctr-during-power
  docboy-apu-ch1-change-length-timer-apu-off-round1
  docboy-apu-ch1-change-length-timer-apu-off-round2
  docboy-apu-ch1-change-length-timer-apu-on-ch-off-dac-off-round1
  docboy-apu-ch1-change-length-timer-apu-on-ch-off-dac-off-round2
  docboy-apu-ch1-change-length-timer-apu-on-ch-off-dac-on-round1
  docboy-apu-ch1-change-length-timer-apu-on-ch-off-dac-on-round2
  docboy-apu-ch1-change-length-timer-apu-on-ch-on-dac-on-round1
  docboy-apu-ch1-change-length-timer-apu-on-ch-on-dac-on-round2
  docboy-apu-ch1-length-timer-delay0
  docboy-apu-ch1-length-timer-delay1024
  docboy-apu-ch1-length-timer-delay2048
  docboy-apu-ch1-length-timer-delay3072
  docboy-apu-ch1-length-timer-delay4096
  docboy-apu-ch1-length-timer-delay5120
  docboy-apu-ch1-length-timer-while-off-delay0
  docboy-apu-ch1-length-timer-while-off-delay1024
  docboy-apu-ch1-length-timer-while-off-delay2048
  docboy-apu-ch1-length-timer-while-off-delay3072
  docboy-apu-ch1-length-timer-while-off-delay4096
  docboy-apu-ch1-length-timer-while-off-delay512
  docboy-apu-ch1-length-timer-while-off-delay5120
  docboy-apu-ch1-turn-on-div-0F
  docboy-apu-ch1-turn-on-div-10
  docboy-apu-ch2-change-length-timer-apu-off-round1
  docboy-apu-ch2-change-length-timer-apu-off-round2
  docboy-apu-ch3-change-length-timer-apu-off-round1
  docboy-apu-ch3-change-length-timer-apu-off-round2
  docboy-apu-ch4-change-length-timer-apu-off-round1
  docboy-apu-ch4-change-length-timer-apu-off-round2
  gambatte-ch2-init-reset-length-counter-timing-1
  gambatte-ch2-init-reset-length-counter-timing-1-boot
  gambatte-ch2-init-reset-length-counter-timing-3
  gambatte-ch2-init-reset-length-counter-timing-3-boot
  gambatte-ch2-init-reset-length-counter-timing-5
  gambatte-ch2-init-reset-length-counter-timing-5-boot
  gambatte-ch2-init-reset-length-counter-timing-6
  gambatte-ch2-init-reset-length-counter-timing-6-boot
  # Pulse channels and envelope (fourth step): duty, the envelope and its
  # DAC, Gambatte's CH1 and CH2 output, SameSuite's div_write_trigger.
  docboy-apu-ch1-turn-off-disable-dac
  docboy-apu-ch1-write-nr12-turns-off-channel
  gambatte-ch1-duty0-pattern-pos7
  gambatte-ch1-duty0-pattern-pos7-boot
  gambatte-ch1-duty0-pos6-to-pos7-timing-2
  gambatte-ch1-duty0-pos6-to-pos7-timing-2-boot
  gambatte-ch1-duty0-to-duty3-pos3-0
  gambatte-ch1-duty0-to-duty3-pos3-0-boot
  gambatte-ch1-duty1-pattern-pos7
  gambatte-ch1-duty1-pattern-pos7-boot
  gambatte-ch1-duty1-pattern-pos8
  gambatte-ch1-duty1-pattern-pos8-boot
  gambatte-ch1-duty2-pattern-pos5
  gambatte-ch1-duty2-pattern-pos5-boot
  gambatte-ch1-duty2-pattern-pos6
  gambatte-ch1-duty2-pattern-pos6-boot
  gambatte-ch1-duty2-pattern-pos7
  gambatte-ch1-duty2-pattern-pos7-boot
  gambatte-ch1-duty2-pattern-pos8
  gambatte-ch1-duty2-pattern-pos8-boot
  gambatte-ch1-duty3-pattern-pos1
  gambatte-ch1-duty3-pattern-pos1-boot
  gambatte-ch1-duty3-pattern-pos2
  gambatte-ch1-duty3-pattern-pos2-boot
  gambatte-ch1-duty3-pattern-pos3
  gambatte-ch1-duty3-pattern-pos3-boot
  gambatte-ch1-duty3-pattern-pos4
  gambatte-ch1-duty3-pattern-pos4-boot
  gambatte-ch1-duty3-pattern-pos5
  gambatte-ch1-duty3-pattern-pos5-boot
  gambatte-ch1-duty3-pattern-pos6
  gambatte-ch1-duty3-pattern-pos6-boot
  gambatte-ch1-init-pos-2
  gambatte-ch1-init-pos-2-boot
  gambatte-ch1-init-pos-3
  gambatte-ch1-init-pos-3-boot
  gambatte-ch1-init-pos-4
  gambatte-ch1-init-pos-4-boot
  gambatte-ch1-init-pos-5
  gambatte-ch1-init-pos-5-boot
  gambatte-ch2-init-env-counter-timing-2
  gambatte-ch2-init-env-counter-timing-2-boot
  gambatte-ch2-init-env-counter-timing-3
  gambatte-ch2-init-env-counter-timing-3-boot
  gambatte-ch2-init-env-counter-timing-4
  gambatte-ch2-init-env-counter-timing-4-boot
  gambatte-ch2-init-reset-env-counter-timing-10
  gambatte-ch2-init-reset-env-counter-timing-10-boot
  gambatte-ch2-init-reset-env-counter-timing-11
  gambatte-ch2-init-reset-env-counter-timing-11-boot
  gambatte-ch2-init-reset-env-counter-timing-12
  gambatte-ch2-init-reset-env-counter-timing-12-boot
  gambatte-ch2-init-reset-env-counter-timing-15
  gambatte-ch2-init-reset-env-counter-timing-15-boot
  gambatte-ch2-init-reset-env-counter-timing-16
  gambatte-ch2-init-reset-env-counter-timing-16-boot
  gambatte-ch2-init-reset-env-counter-timing-2
  gambatte-ch2-init-reset-env-counter-timing-2-boot
  gambatte-ch2-init-reset-env-counter-timing-5
  gambatte-ch2-init-reset-env-counter-timing-5-boot
  gambatte-ch2-init-reset-env-counter-timing-6
  gambatte-ch2-init-reset-env-counter-timing-6-boot
  gambatte-ch2-init-reset-env-counter-timing-7
  gambatte-ch2-init-reset-env-counter-timing-7-boot
  gambatte-ch2-init-reset-env-counter-timing-8
  gambatte-ch2-init-reset-env-counter-timing-8-boot
  same-suite-apu-div-write-trigger
  same-suite-apu-div-write-trigger-10
  # CH1 sweep (fifth step).
  blargg-dmg-sound-04-sweep
  blargg-dmg-sound-05-sweep-details
  blargg-dmg-sound-06-overflow-on-trigger
  blargg-dmg-sound-07-len-sweep-period-sync
  docboy-apu-ch1-period-sweep-change-direction-to-decrease-during-recalc-round0
  docboy-apu-ch1-period-sweep-change-direction-to-decrease-during-recalc-round1
  docboy-apu-ch1-period-sweep-change-direction-to-decrease-during-recalc-round2
  docboy-apu-ch1-period-sweep-change-direction-to-decrease-on-trigger-round1
  docboy-apu-ch1-period-sweep-change-direction-to-decrease-on-trigger-round2
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step0-after-recalc
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step0-after-recalc-period2048
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step0-after-recalc-retrigger-period2048
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step0-round1
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step0-round2
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step6-period256-round1
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step6-period256-round2
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step6-round1-1
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step6-round1-2
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step6-round2
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step7-round1-1
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step7-round1-2
  docboy-apu-ch1-period-sweep-change-direction-to-increase-step7-round2
  docboy-apu-ch1-period-sweep-change-direction-twice-period-not-overflow-round1-1
  docboy-apu-ch1-period-sweep-change-direction-twice-period-not-overflow-round1-2
  docboy-apu-ch1-period-sweep-change-direction-twice-period-not-overflow-round2-1
  docboy-apu-ch1-period-sweep-change-direction-twice-period-not-overflow-round2-2
  docboy-apu-ch1-period-sweep-change-direction-twice-period-overflow-round1-1
  docboy-apu-ch1-period-sweep-change-direction-twice-period-overflow-round2
  docboy-apu-ch1-period-sweep-change-pace-0-to-0-step0
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step0
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step0-delayed-more-round1
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step0-delayed-more-round2
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step0-delayed-round1
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step0-delayed-round2
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step6-round1
  docboy-apu-ch1-period-sweep-change-pace-0-to-2-step6-round2
  docboy-apu-ch1-period-sweep-change-pace-0-to-4-step-0-to-2
  docboy-apu-ch1-period-sweep-change-pace-0-to-4-then-step-0-to-2-round1
  docboy-apu-ch1-period-sweep-change-pace-0-to-4-then-step-0-to-2-round2
  docboy-apu-ch1-period-sweep-change-pace-1-to-0-during-recalc-round1
  docboy-apu-ch1-period-sweep-change-pace-1-to-0-during-recalc-round2
  docboy-apu-ch1-period-sweep-change-period-nr13-during-recalc-round1-1
  docboy-apu-ch1-period-sweep-change-period-nr13-during-recalc-round1-2
  docboy-apu-ch1-period-sweep-change-period-nr13-during-recalc-round2-1
  docboy-apu-ch1-period-sweep-change-period-nr13-during-recalc-round2-2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14277-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14277-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14278-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14278-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14285-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14286-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-delay14286-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14277-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14277-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14278-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14278-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14279-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14279-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14280-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14280-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14283-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14283-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14284-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14285-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14285-round2
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14286-round1
  docboy-apu-ch1-period-sweep-change-period-nr14-during-recalc-step0-delay14286-round2
  docboy-apu-ch1-period-sweep-change-step-0-to-0-pace4-delay16-round1
  docboy-apu-ch1-period-sweep-change-step-0-to-0-pace4-delay16-round2
  docboy-apu-ch1-period-sweep-change-step-0-to-0-pace4-delay16384-round1
  docboy-apu-ch1-period-sweep-change-step-0-to-0-pace4-delay16384-round2
  docboy-apu-ch1-period-sweep-change-step-0-to-1-pace0
  docboy-apu-ch1-period-sweep-change-step-0-to-1-pace4-delay16
  docboy-apu-ch1-period-sweep-change-step-0-to-1-pace4-delay16384
  docboy-apu-ch1-period-sweep-change-step-6-to-4-period32-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period128-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period128-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period151-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period151-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period152-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period154-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period154-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period155-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period155-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period180-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period180-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period224-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period224-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period256-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period256-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period32-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period63-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period63-round2
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period96-round1
  docboy-apu-ch1-period-sweep-change-step-6-to-5-period96-round2
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-round1
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-round2
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-then-7-delayed-round1
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-then-7-delayed-round2
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-then-7-round1
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-then-7-round2
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-twice-delayed-round1
  docboy-apu-ch1-period-sweep-change-step-7-to-0-during-recalc-twice-round1
  docboy-apu-ch1-period-sweep-delay0
  docboy-apu-ch1-period-sweep-delay1024
  docboy-apu-ch1-period-sweep-delay2048
  docboy-apu-ch1-period-sweep-delay3072
  docboy-apu-ch1-period-sweep-delay4096
  docboy-apu-ch1-period-sweep-delay5120
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step1-delay0-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step1-delay1-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step1-delay2-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step1-delay2-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step1-delay3-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step1-delay3-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay0-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay0-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay00-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay1-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay1-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay2-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay2-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay3-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay3-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay4-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay4-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay5-round2
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay6-round1
  docboy-apu-ch1-period-sweep-disable-on-double-trigger-step6-delay6-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-direction-decrease
  docboy-apu-ch1-period-sweep-disable-on-trigger-step0-period1792
  docboy-apu-ch1-period-sweep-disable-on-trigger-step0-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step0-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step1-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step1-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step2-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step2-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step3-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step3-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step4-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step4-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step5-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step5-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step6-period2016-round1-1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step6-period2016-round1-2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step6-period2017-round1-1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step6-period2017-round1-2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step6-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step6-round2
  docboy-apu-ch1-period-sweep-disable-on-trigger-step7-round1
  docboy-apu-ch1-period-sweep-disable-on-trigger-step7-round2
  docboy-apu-ch1-period-sweep-retrigger-round1
  docboy-apu-ch1-period-sweep-retrigger-round2
  docboy-apu-ch1-period-sweep-step0-period1792
  docboy-apu-ch1-period-sweep-step0-round1
  docboy-apu-ch1-period-sweep-step0-round2
  docboy-apu-ch1-period-sweep-step1-round1
  docboy-apu-ch1-period-sweep-step1-round2
  docboy-apu-ch1-period-sweep-step2-round1
  docboy-apu-ch1-period-sweep-step2-round2
  docboy-apu-ch1-period-sweep-step3-round1
  docboy-apu-ch1-period-sweep-step3-round2
  docboy-apu-ch1-period-sweep-step4-round1
  docboy-apu-ch1-period-sweep-step4-round2
  docboy-apu-ch1-period-sweep-step5-round1
  docboy-apu-ch1-period-sweep-step5-round2
  docboy-apu-ch1-period-sweep-step6-period92-round1
  docboy-apu-ch1-period-sweep-step6-period92-round2
  docboy-apu-ch1-period-sweep-step6-period93-round1
  docboy-apu-ch1-period-sweep-step6-period94-round1
  docboy-apu-ch1-period-sweep-step6-period94-round2
  docboy-apu-ch1-period-sweep-step6-round1
  docboy-apu-ch1-period-sweep-step6-round2
  docboy-apu-ch1-period-sweep-step7-period248
  docboy-apu-ch1-period-sweep-step7-period448
  docboy-apu-ch1-period-sweep-step7-round1
  docboy-apu-ch1-period-sweep-step7-round2
  docboy-apu-ch1-period-sweep-while-off-delay0
  docboy-apu-ch1-period-sweep-while-off-delay1024
  docboy-apu-ch1-period-sweep-while-off-delay2048
  docboy-apu-ch1-period-sweep-while-off-delay3072
  docboy-apu-ch1-period-sweep-while-off-delay4096
  docboy-apu-ch1-period-sweep-while-off-delay512
  docboy-apu-ch1-period-sweep-while-off-delay5120
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period15-step7
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period16-step7
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period16-step7-round1
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period16-step7-round2
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period17-step7
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period31-step6
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period32-step6
  docboy-apu-ch1-period-sweep-write-nr10-overflow-period33-step6
  gambatte-ch1-init-reset-sweep-counter-timing-1
  gambatte-ch1-init-reset-sweep-counter-timing-1-boot
  gambatte-ch1-init-reset-sweep-counter-timing-7
  gambatte-ch1-init-reset-sweep-counter-timing-7-boot
  gambatte-ch1-init-reset-sweep-counter-timing-8
  gambatte-ch1-init-reset-sweep-counter-timing-8-boot
  gambatte-ch1-init-reset-sweep-counter-timing-9
  gambatte-ch1-init-reset-sweep-counter-timing-9-boot
  # CH3 (sixth step): sample buffer, wave RAM access and retrigger
  # corruption.
  blargg-dmg-sound-09-wave-read-while-on
  blargg-dmg-sound-10-wave-trigger-while-on
  blargg-dmg-sound-12-wave-write-while-on
  docboy-apu-ch3-corrupt-wave-period7-delay1
  docboy-apu-ch3-corrupt-wave-period7-delay10
  docboy-apu-ch3-corrupt-wave-period7-delay11
  docboy-apu-ch3-corrupt-wave-period7-delay12
  docboy-apu-ch3-corrupt-wave-period7-delay19
  docboy-apu-ch3-corrupt-wave-period7-delay2
  docboy-apu-ch3-corrupt-wave-period7-delay26
  docboy-apu-ch3-corrupt-wave-period7-delay3
  docboy-apu-ch3-corrupt-wave-period7-delay33
  docboy-apu-ch3-corrupt-wave-period7-delay4
  docboy-apu-ch3-corrupt-wave-period7-delay40
  docboy-apu-ch3-corrupt-wave-period7-delay47
  docboy-apu-ch3-corrupt-wave-period7-delay5
  docboy-apu-ch3-corrupt-wave-period7-delay54
  docboy-apu-ch3-corrupt-wave-period7-delay6
  docboy-apu-ch3-corrupt-wave-period7-delay61
  docboy-apu-ch3-corrupt-wave-period7-delay68
  docboy-apu-ch3-corrupt-wave-period7-delay7
  docboy-apu-ch3-corrupt-wave-period7-delay75
  docboy-apu-ch3-corrupt-wave-period7-delay8
  docboy-apu-ch3-corrupt-wave-period7-delay82
  docboy-apu-ch3-corrupt-wave-period7-delay9
  docboy-apu-ch3-read-wave-ch-off-dac-off
  docboy-apu-ch3-read-wave-ch-off-dac-on
  docboy-apu-ch3-read-wave-period1-delay0
  docboy-apu-ch3-read-wave-period1-delay1
  docboy-apu-ch3-read-wave-period1-delay2
  docboy-apu-ch3-read-wave-period3-delay0
  docboy-apu-ch3-read-wave-period3-delay3
  docboy-apu-ch3-read-wave-period3-delay6
  docboy-apu-ch3-read-wave-period5-delay1
  docboy-apu-ch3-read-wave-period5-delay11
  docboy-apu-ch3-read-wave-period5-delay6
  docboy-apu-ch3-retrigger-read-wave-period255-delay481-0
  docboy-apu-ch3-retrigger-read-wave-period255-delay481-1
  docboy-apu-ch3-retrigger-read-wave-period5-delay10-1
  docboy-apu-ch3-retrigger-read-wave-period5-delay10-6
  docboy-apu-ch3-retrigger-read-wave-period5-delay11-1
  docboy-apu-ch3-retrigger-read-wave-period5-delay11-6
  docboy-apu-ch3-retrigger-read-wave-period5-delay12-1
  docboy-apu-ch3-retrigger-read-wave-period5-delay12-6
  docboy-apu-ch3-retrigger-read-wave-period5-delay9-1
  docboy-apu-ch3-retrigger-read-wave-period5-delay9-6
  docboy-apu-ch3-write-wave-period5-delay0
  docboy-apu-ch3-write-wave-period5-delay1
  docboy-apu-ch3-write-wave-period5-delay2
  docboy-apu-ch3-write-wave-period5-delay3
  docboy-apu-ch3-write-wave-period5-delay4
  docboy-apu-ch3-write-wave-period5-delay5
  docboy-apu-ch3-write-wave-period5-delay6
  docboy-apu-ch3-write-wave-period5-delay7
  # Mix (eighth step): Blargg's combined ROM against SameBoy's image.
  blargg-dmg-sound)

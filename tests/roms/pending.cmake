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
#
# The registers and NR52's power (D22, second step: decode, read masks,
# NR52 and its channel flags, the DMG length writes while off, the
# power-on wave RAM and the post-boot state) let Blargg's 01-registers,
# docboy's boot_regs_audio and _off and Mooneye's boot_hwio-dmgABCmgb
# (the boot ROM's chime turns CH1 on) pass: they leave the list. 11-regs after power needs more than registers
# and moves to the step that lands its last mechanism: it checks that NR12
# and NR13 were cleared through what a trigger, the sweep and CH4's length
# then do (its source, set_test 2-4), and the sweep is the last of those
# (fifth step).
#
# The same mechanisms let docboy's ch1_turn_off_disable_dac,
# ch1_write_nr12_turns_off_channel (a DAC turned off stops its channel) and
# ch3_read_wave_ch_off_dac_off and _dac_on (wave RAM reads as stored while
# CH3 is off) pass. A trigger now turns its channel on when its DAC is on,
# and nothing turns it off but its DAC or NR52: no length, sweep or
# delayed start yet. So 91 more docboy ROMs that read a channel's flag
# where the hardware still has it on pass before their mechanism lands,
# the first round of a pair whose second round expects it off (84 CH1
# sweep, seven length timer), and so do sixteen CH3 ROMs that find wave RAM
# as the bus pulled high while CH3 plays leaves it (ch3_corrupt_wave_*,
# ch3_write_wave_*). All of them leave the list and stay gate tests, as
# timer/div_write did in phase 3, so the steps that turn the channels off
# cannot break them. Seven of D25's eleven EXPECT fail ROMs stop failing
# the same way until the sweep lands (docboy.cmake): six pass, and
# step7_period247, which waits for CH1 to stop, runs out of frames and is
# listed with the fifth step.
#
# The frame sequencer and the length counters (D22, third step: the
# DIV-APU event from counter bit 12, the skipped first event, extra length
# clocking, the trigger's reload, the DMG lengths kept through power-on)
# let Blargg's 02, 03 and 08, docboy's length timer ROMs and the second
# rounds of its change_length_timer pairs, and the two turn_on_div ROMs
# pass: they leave the list. So do SameSuite's div_write_trigger and _10,
# listed with the fourth step but checking NR52's CH1 flag after DIV writes
# clock its length (their source, LIJI32/SameSuite apu/div_write_trigger.asm),
# and 11-regs after power, which the length alone lets pass before the
# sweep lands; they stay gate tests (D29). Gambatte's four
# ch2_init_reset_length_counter_timing ROMs that expect sound need CH2's
# output first and move to the fourth step.
#
# The pulse channels and their envelope (D22, fourth step: the APU cycles,
# the duty clock and its DMG latch, the trigger's delay, the envelope and
# its secondary event, the DMG NRx2 writes, and the mix reported through
# the audio callback) let the fourth step's 36 Gambatte ROMs pass, each in
# its two runs: they leave the list. Two of them,
# ch2_init_reset_env_counter_timing_5 and _11, now fail as SameBoy does,
# as their EXPECT fail says (D19). CH1 sounding moves five
# ch1_init_reset_sweep_counter_timing ROMs the other way: 3, 6, 10, 11
# and 12 expect silence, which only the sweep's overflow gives, and passed
# while nothing sounded; they join the fifth step's group. Their
# neighbours 1, 7, 8 and 9 expect sound and pass before the sweep: they
# leave the list and stay gate tests (D29), as does SameBoy's EXPECT fail
# 4, which is not EXPECT fail until the sweep lands (gambatte.cmake).
#
# CH1's sweep (D22, fifth step: the delayed calculation, its timer and the
# trigger's hold, the overflow check on trigger and at each tick, the
# negate lock and the DMG NR10 write glitch) lets Blargg's 04 to 07,
# docboy's 104 CH1 sweep ROMs and Gambatte's five
# ch1_init_reset_sweep_counter_timing ROMs that expect silence pass: they
# leave the list, which loses its fifth step's group. D25's eleven docboy
# ROMs and Gambatte's ch1_init_reset_sweep_counter_timing_4 fail again as
# SameBoy does, so their EXPECT fail is back and the lists that held it
# off (gb_docboy_apu_until_sweep, gb_gambatte_until_sweep) are gone.
#
# CH3 (D22, sixth step: the wave channel's reads of wave RAM, the DMG
# window on wave RAM while it plays, the retrigger corruption, NR32's
# shift and the reads that go on against the wave bus pulled high after
# its length runs out) lets Blargg's 09, 10 and 12 and docboy's 33 CH3
# ROMs that waited pass: they leave the list. So does Blargg's combined
# ROM, listed with the eighth step: its image is SameBoy's, whose CH4
# shows the same results with gb-c's partial CH4 (D29). The list is
# empty.
#
# CH4 (D22, seventh step) has no gate ROM in this list: docboy's two ch4
# length ROMs passed before it and still pass. It is judged by
# sameboy-compare audio (tests/sameboy-compare/).
#
# Phase 10 registers its gate lists with every test pending
# (docs/research/phase-10.md, D15, first step). From the second step the
# loader detects every board of the phase and refuses each one until its
# step lands (D9), MBC1M and MBC30 included. Each later step
# removes the tests of the boards it lands: MBC1M and MBC30 (third step),
# HuC3 (sixth).
#
# MBC1M and MBC30 as SameBoy wires them (D10, third step) let Mooneye's
# multicart_rom_8Mb, mbc3-tester and zoomten's two mbc30 pictures pass:
# they leave the list. The HuC3 (D18, D19, sixth step) lets docboy's nine
# huc3 ROMs pass, so every board of the phase is built and the list is
# empty.
#
# Phase 10 closed with the list empty. Phase 11 registers its round trip
# with every gate test pending (docs/research/phase-11.md, D16, first
# step): the API is declared but the core keeps no state yet, so every cut
# is refused. The serialiser (D16, second step) let the twelve gb-romtest
# round trips pass, which left the list; the frontend (fourth step), which
# brings gb-headless --save-state-at and --state, let the five *-headless
# ones pass (cmake/GbStateTest.cmake): the list is empty.
#
# Phase 11 closed with the list empty. Phase 12's new tests are a model's,
# and are pending by model, not by name (models.cmake,
# GB_ROM_PENDING_MODELS; docs/research/phase-12.md, D17, first step): the
# core refused every model but the DMG-B, so each `<name>@<model>` failed.
# The step that makes the core run a model takes it out of that list and
# names here the tests of that model still waiting for a mechanism. The
# DMG-0 (third step) left none: it is the DMG-B with another boot ROM.
# The DMG-C (fifth step, D13) left the two tests of the first pixel of a
# line, which the sixth step landed (D19): the list is empty again.
#
# Phase 12 closed with the list empty. Phase 13's three models were
# pending by model in the same way (docs/research/phase-13.md, D17, first
# step). The second step landed them in the core, and what stays red is
# the three tests that need the Super NES side to answer on P10-P13, which
# the core alone never does (D7, D18): SameSuite's two sgb/ ROMs read the
# player number MLT_REQ asks for, and sgb-ext-test draws it. The fifth
# step, the library's first half (src/sgb/, which gb-romtest gives every
# SGB model as its host), made them pass: the list is empty again.
#
# Phase 13 closed with the list empty. Phase 14 registers docboy's serial
# ROMs (docs/research/phase-14.md, D11, D14, first step): 81 of the 83
# single-console ones already pass on the internal clock phase 3 built and
# are gate tests at once. Two waited for a mechanism. The bit endpoint that
# replaced the byte callback (D4, D5; second step) made
# serial_timing_change_sb_during_transfer_sb_round2 pass, and the link
# library's cable (D6; third step) the two-player pair: the list is empty
# again.
#
# Phase 14 closed with the list empty. Phase 15's five CGB models were
# pending by model (docs/research/phase-15.md, D3, D17, first step). The
# third step lands the CGB-E: its model, memory and small registers, from
# the boot ROM's handoff. Its gate tests that pass from there are gate
# tests at once, Mooneye's unused_hwio-C among them (the ones the report
# reads as passed); these wait for the step of their mechanism, each
# failing now on a verdict or a timeout, never on a crash or a usage
# error (checked when they were listed):
#
#   - the CGB's line, STAT, LY and the locks (step 6);
#   - STOP in mode 3 (step 8);
#   - HDMA and the general transfer (step 10);
#   - the CGB's APU in double speed, 20 of SameSuite's apu/ ROMs (steps
#     12 and 14);
#   - double speed (steps 12 to 14).
#
# The fourth step, the palettes and the CGB's attributes, objects and
# priorities (docs/research/phase-15.md, step 4), made five of them pass:
# cgb-acid2; Mooneye's sprite_priority, objects ordered by OAM index;
# Mealybug's m3_obp0_change, the compatibility palettes mixed through
# OBP0 as each pixel leaves; Mooneye's boot_hwio-C with the boot ROM,
# which reads BGPD and OBPD; and SameSuite's blocking_bgpi_increase, the
# index moving on with a write in mode 3, which needs no blocking to pass
# and stays a gate test of step 6.
#
# The fifth step, the boot ROM's general transfer and the licensee
# check's time without it (docs/research/phase-15.md, step 5), made nine
# of them pass: Mooneye's boot_div-cgbABCDE both ways; dmg-acid2 on the
# CGB from the boot ROM, its compatibility palettes and its objects
# ordered by X; Mealybug's m2_win_en_toggle, m3_lcdc_win_en_change_multiple,
# m3_scx_low_3_bits and m3_window_timing on the E, from a boot ROM that
# now runs as SameBoy's (their first 300 frames, the boot ROM's included,
# are SameBoy's, where the boot ROM's own frames differed from frame 186
# on before); and
# SameSuite's gbc_dma_cont, a general transfer carried on from where the
# last one left its addresses, a gate test of step 10 that needs no
# HBlank transfer.
#
# The sixth step, the CGB's line in single speed (docs/research/
# phase-15.md, step 6), made twelve of them pass: AGE's ly-ncmE,
# oam-read-ncmE, oam-write-ncmBCE, vram-read-ncmBCE, stat-mode-cgbE and
# -ncmE and stat-mode-window-cgbBCE and -ncmBCE, the locks, LY and STAT
# dot by dot; Mooneye's vblank_stat_intr-C, a halted CGB sampling IF at
# the start of its cycle; and Mealybug's m3_window_timing_wx_0 on the E,
# the window comparator holding the fetcher; and AGE's m3-bg-scx-cgbBCE
# and -nocgb-ncmBCE, a CGB's map column. AGE's six other ROMs of the
# line (ly-cgbE, lcd-align-ly-cgbE, oam-read-cgbE, oam-write-cgbBCE,
# vram-read-cgbBCE and stat-int-dmgC-cgbBCE) write KEY1 and run STOP to
# repeat their checks in double speed: SameBoy runs on, gb-c's CPU stops,
# so they wait for step 12 and are listed with it.
#
# The seventh step, a CGB's writes in mode 3 in single speed
# (docs/research/phase-15.md, step 7), made the fourteen left of the
# picture pass: AGE's m3-bg-bgp-ncmE, the palettes landing whole two
# clocks early; daid's ppu_scanline_bgp and Mealybug's m3_bgp_change and
# _sprites, the same; Mealybug's m3_lcdc_bg_en_change, _bg_map_change,
# _obj_en_change and its variant, _obj_size_change and _win_map_change,
# LCDC landing as the cycle starts; m3_scx_high_5_bits and m3_scy_change,
# SCX and SCY landing there too, with the row the fetcher keeps; and
# AGE's m3-bg-lcdc-cgbBCE and -nocgb-ncmBCE, LCDC.4 changed on the clock
# of a tile data read.
#
# The eighth step, HALT and STOP (docs/research/phase-15.md, step 8), made
# daid's stop_instr_gbc_mode3 pass: a CGB's PPU runs on in STOP mode,
# blocked from the reads the CPU could make as STOP came, so the picture
# goes on when STOP comes in mode 3 (SameBoy's enter_stop_mode).
#
# The tenth step, the HBlank transfer (docs/research/phase-15.md, step
# 10), made four pass: SameSuite's hdma_mode0, a transfer armed in mode 0
# copying its first block at once, hdma_lcd_off, a block copied as the
# LCD turns off, and gdma_addr_mask, a transfer armed with the LCD off,
# when STAT reads mode 0 too; and Mealybug's hdma_during_halt-C, no
# block copied while the CPU is halted. Mealybug's hdma_timing-C switches
# to double speed first, so it waits for step 12 and is listed with it.
#
# The eleventh step, the CGB-E's APU in single speed
# (docs/research/phase-15.md, "Step 11 as built"), made 22 pass:
# Blargg's cgb_sound 08 to 12 and the combined ROM, which need a CGB's
# lengths cleared at power-on and its wave RAM reachable while CH3
# plays; and the 16 of SameSuite's apu/ ROMs that stay in single speed,
# the NRx2 write, the sweep's restart, the volumes and CH4's counter and
# LFSR. The other 20 switch to double speed before their first
# measurement and stay listed for steps 12 and 14.
#
# The twelfth step, the speed switch (docs/research/phase-15.md, "Step 12
# as built"), made 35 pass. AGE's spsw-div, spsw-mode0, spsw-stop-prefetch
# and spsw-interrupts, daid's speed_switch_timing_div, _ly and _stat and
# Blargg's interrupt_time: the switch, its pause and DIV. Five of AGE's
# six ROMs of the line that repeat their checks in double speed, and its
# stat-mode-ds, -sprites-ds and -window-ds and m3-bg-scx-ds: STAT and the
# locks as a CPU in double speed reads them. And 18 of SameSuite's apu/
# ROMs, which only needed the frame sequencer and the APU's cycles to
# follow the speed. AGE's lcd-align-ly-cgbE (until step 21) and
# spsw-tima-cgbE fail as SameBoy's E does, and Mealybug's hdma_timing-C too: they are
# registered EXPECT fail (cgb.cmake) and leave the list.
#
# The fourteenth step, the APU in double speed (docs/research/phase-15.md,
# "Step 14 as built"), emptied the list. SameSuite's channel_4_align
# passes with CH4's start at an odd alignment of its 2 MiHz clock, and
# channel_1_freq_change_timing-cgbDE with H6 (docs/HACKS.md), so without
# GB_HACKS it is expected to fail (cgb.cmake). AGE's
# spsw-ch2-lc-delay-cgbBCE fails as SameBoy's E does, CH2's length a
# M-cycle early after a switch to double speed: it is registered EXPECT
# fail (cgb.cmake; maintainer's decision, 2026-12-21).
#
# Phase 15 closed with the list empty. Phase 16's third step registers the
# AGB's lists (docs/research/phase-16.md, D8, "Step 3 as built"). Almost
# all of them pass on what the AGB shares with the CGB-E; these wait for
# the step of their mechanism, each failing on its battery RAM now:
#
#   - OAM DMA and HDMA from $E000 up, which read the cartridge's RAM (step
#     6; maintainer's decision, 2026-12-24);
#   - the TAC write's glitch, by the GBA's dumps (step 7, M8);
#   - the LCD on for one cycle more after LCDC.7 is cleared (step 8, M9).
#     If that step finds no mechanism, the two are EXPECT fail there.
set(GB_ROM_PENDING
  gbc-hw-dma-dma-valid-sources-dmg-mode-gba
  gbc-hw-dma-dma-valid-sources-gbc-mode-gba
  gbc-hw-dma-hdma-valid-sources-gba
  gbc-hw-timers-tac-set-disabled-gba
  gbc-hw-timers-tac-set-enabled-gba
  gbc-hw-timers-tac-set-everything-gba
  gbc-hw-lcd-lcd-frame-timings-mode1-vbl-mode1-lcdoff-dmg-mode-gba
  gbc-hw-lcd-lcd-frame-timings-mode1-vbl-mode1-lcdoff-gbc-mode-gba)

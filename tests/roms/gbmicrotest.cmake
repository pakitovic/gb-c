# gbmicrotest in the phase 3 held-out (docs/research/phase-1.md, D7): the
# timer, timer-interrupt and DIV families. They are not debugged while
# phase 3 is developed and are run when closing it; the label held-out
# selects them (ctest -L held-out).
#
# Each test checks one register at one cycle and writes its verdict to
# $FF82: $01 pass, $FF fail (aappleby/GBMicrotest, tests/macros.inc,
# test_end2). Every one of these resets DIV before measuring, so none
# depends on the boot ROM's timing, and none touches the PPU. Checked on a
# DMG-CPU B/C (README; c-sp, gbmicrotest/game-boy-test-roms-howto.md).
#
# Families are listed whole: each sweeps adjacent cycles (_a, _b...), and
# the cycle where the result flips is what the family checks.
#
# Budget: two frames (c-sp howto; gb-cycle's timeout_frames, data, not
# logic).
#
# PHASE 3, held-out: disabled until phase 3 closes (GB_RUN_HELD_OUT=ON).
#
# Left out of the held-out, read from the test sources: 004-* write their
# result only to VRAM; halt_bug, halt_op_dupe* and is_if_set_during_ime0
# use STAT or turn the LCD off and on (phase 4); poweron_* check the
# post-boot state, which gate criterion 5 and the phase 3 gate already
# compare, but for poweron_joy_000, phase 6's (below). The ROMs of the
# suite's report that no phase listed are registered at the end of this
# file.

set(gb_gbmicrotest
  DETECTOR memory-byte STOP memory-result BUDGET_FRAMES 2
  MEMORY ADDRESS 0xFF82 PASS 0x01 FAIL 0xFF)

# --- DIV ---

gb_rom_test(gbmicrotest-div-inc-timing-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/div_inc_timing_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-div-inc-timing-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/div_inc_timing_b.gb
  ${gb_gbmicrotest} LABELS held-out)

# --- timer interrupt ---

gb_rom_test(gbmicrotest-int-timer-halt PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_halt.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-int-timer-halt-div-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_halt_div_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-int-timer-halt-div-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_halt_div_b.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-int-timer-incs PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_incs.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-int-timer-nops PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_nops.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-int-timer-nops-div-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_nops_div_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-int-timer-nops-div-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/int_timer_nops_div_b.gb
  ${gb_gbmicrotest} LABELS held-out)

# --- timer ---

gb_rom_test(gbmicrotest-timer-div-phase-c PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_div_phase_c.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-div-phase-d PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_div_phase_d.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_b.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-c PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_c.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-d PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_d.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-e PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_e.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-f PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_f.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-g PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_g.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-h PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_h.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-i PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_i.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-j PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_j.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-256k-k PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_256k_k.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-64k-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_64k_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-64k-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_64k_b.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-64k-c PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_64k_c.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-inc-64k-d PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_inc_64k_d.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_b.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-c PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_c.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-d PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_d.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-e PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_e.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-f PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_f.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-g PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_g.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-h PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_h.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-i PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_i.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-phase-j PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_phase_j.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_b.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-c PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_c.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-d PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_d.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-e PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_e.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-f PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_f.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-g PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_g.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-h PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_h.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-i PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_i.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-j PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_j.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-reload-256k-k PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_reload_256k_k.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-write-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_write_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-write-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_write_b.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-write-c PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_write_c.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-write-d PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_write_d.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-write-e PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_write_e.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tima-write-f PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tima_write_f.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tma-write-a PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tma_write_a.gb
  ${gb_gbmicrotest} LABELS held-out)

gb_rom_test(gbmicrotest-timer-tma-write-b PHASE 3
  SOURCE game-boy-test-roms
  ROM gbmicrotest/timer_tma_write_b.gb
  ${gb_gbmicrotest} LABELS held-out)

# --- Phase 6: JOYP after the boot ROM ---

# Gate criterion 1 (docs/ROADMAP.md, phase 6): JOYP reads $CF at the
# handoff (docs/research/phase-6.md, "What SameBoy does on the gate
# tests"). A gate test since the joypad landed.
gb_rom_test(gbmicrotest-poweron-joy-000 PHASE 6
  SOURCE game-boy-test-roms
  ROM gbmicrotest/poweron_joy_000.gb
  ${gb_gbmicrotest} LABELS gate)

# --- Phase 7: MBC1 banking ---

# Gate criterion 2 (docs/ROADMAP.md, phase 7; docs/research/phase-7.md,
# D17): ROM and RAM bank switching on an MBC1 with RAM and battery (header
# $03), never registered before. Same result byte as above. Their budget
# is the suite's: SameBoy ea667ad7 writes $FF82 within 11,000 clocks of
# $0100.
foreach(rom mbc1_rom_banks mbc1_ram_banks)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(gbmicrotest-${name} PHASE 7
    SOURCE game-boy-test-roms
    ROM gbmicrotest/${rom}.gb
    ${gb_gbmicrotest} LABELS gate)
endforeach()

# --- The rest of the suite, for the gbmicrotest ROM report ---

# Every other ROM of gbmicrotest's report (tests/roms/reports/
# gbmicrotest.toml), registered on 2026-12-14 so the report measures them:
# no gate names them, so they carry no label of their own, as wilbertpol's
# (wilbertpol.cmake). They were left out of phase 3's held-out because
# they need the PPU or the OAM DMA (the header of this file), and no later
# phase listed them. PHASE 4: the PPU, the OAM DMA and the post-boot
# registers; none reads the APU, the joypad or a mapper.
#
# Same result byte as above, from the post-boot state, and the suite's two
# frames, but for is_if_set_during_ime0, which needs more: measured, it
# writes $FF82 between 20 and 30 frames after $0100, with no divergence
# from SameBoy (below).
#
# Known failures, registered EXPECT fail: green while their verdict is
# fail, red the day they stop failing. Measured on 2026-12-14 against
# SameBoy ea667ad7 (GB_MODEL_DMG_B): sameboy-compare finds no divergence
# (registers and CY) on any of the nine in 3,000,000 instructions from
# power-on, past the write of $FF82. The trace compares registers, not
# $FF82, but A carries the value each ROM judges, so SameBoy fails them as
# gb-c does.
# The suite was checked on a DMG-CPU B or C (above), so a failure SameBoy
# shares is not read as a gb-c fault (AGENTS.md, "The DMG is a DMG-B").
#  - poweron_oam_000, _005, _070, _119, _184, _233: each reads $FE35 at a
#    cycle where OAM is not locked and fails if the byte is $FF. They judge
#    the power-on contents of their author's OAM, which no boot ROM
#    writes: SameBoy's DMG-B power-on pattern, which gb-c draws
#    (src/core/gb.c, power_on_ram()), leaves $FF there. The seven
#    poweron_oam ROMs at locked cycles expect $FF and pass. As AGE's two
#    OAM tests (age.cmake; docs/research/phase-12.md, D18).
#  - lyc1_int_if_edge_c: IF reads $E0 where the ROM expects $E2, the STAT
#    request of LYC = 1; _a, _b and _d pass. Analysed on 2026-12-21: the
#    console compares LY 2 dots after the mode 2 condition rises, where
#    SameBoy's DMG-B compares 1 dot after; gb-c's DMG-C has the gap of 2
#    and passes the four (below; docs/research/dmg-revisions.md, 10).
#  - stat_write_glitch_l154_d: IF reads $E1 where the ROM expects $E0;
#    _a, _b and _c pass. gb-cycle's report fails it too.
#  - halt_op_dupe_delay: its result is $01 where the ROM expects $55;
#    gb-cycle's report fails it too.
# The last three are known failures only because SameBoy shares them;
# the mechanism of the last two has not been analysed. Each is one step of a sweep whose
# other steps pass, which points to a one-cycle edge of SameBoy's model, a
# difference from the hardware and not bookkeeping. They wait for a
# research of their own, outside the active phase.
set(gb_gbmicrotest_known_fail
  halt_op_dupe_delay
  lyc1_int_if_edge_c
  poweron_oam_000
  poweron_oam_005
  poweron_oam_070
  poweron_oam_119
  poweron_oam_184
  poweron_oam_233
  stat_write_glitch_l154_d)

foreach(rom
  dma_0x1000
  dma_0x9000
  dma_0xA000
  dma_0xC000
  dma_0xE000
  dma_timing_a
  halt_bug
  halt_op_dupe
  halt_op_dupe_delay
  hblank_int_di_timing_a
  hblank_int_di_timing_b
  hblank_int_if_a
  hblank_int_if_b
  hblank_int_l0
  hblank_int_l1
  hblank_int_l2
  hblank_int_scx0
  hblank_int_scx0_if_a
  hblank_int_scx0_if_b
  hblank_int_scx0_if_c
  hblank_int_scx0_if_d
  hblank_int_scx1
  hblank_int_scx1_if_a
  hblank_int_scx1_if_b
  hblank_int_scx1_if_c
  hblank_int_scx1_if_d
  hblank_int_scx1_nops_a
  hblank_int_scx1_nops_b
  hblank_int_scx2
  hblank_int_scx2_if_a
  hblank_int_scx2_if_b
  hblank_int_scx2_if_c
  hblank_int_scx2_if_d
  hblank_int_scx2_nops_a
  hblank_int_scx2_nops_b
  hblank_int_scx3
  hblank_int_scx3_if_a
  hblank_int_scx3_if_b
  hblank_int_scx3_if_c
  hblank_int_scx3_if_d
  hblank_int_scx3_nops_a
  hblank_int_scx3_nops_b
  hblank_int_scx4
  hblank_int_scx4_if_a
  hblank_int_scx4_if_b
  hblank_int_scx4_if_c
  hblank_int_scx4_if_d
  hblank_int_scx4_nops_a
  hblank_int_scx4_nops_b
  hblank_int_scx5
  hblank_int_scx5_if_a
  hblank_int_scx5_if_b
  hblank_int_scx5_if_c
  hblank_int_scx5_if_d
  hblank_int_scx5_nops_a
  hblank_int_scx5_nops_b
  hblank_int_scx6
  hblank_int_scx6_if_a
  hblank_int_scx6_if_b
  hblank_int_scx6_if_c
  hblank_int_scx6_if_d
  hblank_int_scx6_nops_a
  hblank_int_scx6_nops_b
  hblank_int_scx7
  hblank_int_scx7_if_a
  hblank_int_scx7_if_b
  hblank_int_scx7_if_c
  hblank_int_scx7_if_d
  hblank_int_scx7_nops_a
  hblank_int_scx7_nops_b
  hblank_scx2_if_a
  hblank_scx3_if_a
  hblank_scx3_if_b
  hblank_scx3_if_c
  hblank_scx3_if_d
  hblank_scx3_int_a
  hblank_scx3_int_b
  int_hblank_halt_bug_a
  int_hblank_halt_bug_b
  int_hblank_halt_scx0
  int_hblank_halt_scx1
  int_hblank_halt_scx2
  int_hblank_halt_scx3
  int_hblank_halt_scx4
  int_hblank_halt_scx5
  int_hblank_halt_scx6
  int_hblank_halt_scx7
  int_hblank_incs_scx0
  int_hblank_incs_scx1
  int_hblank_incs_scx2
  int_hblank_incs_scx3
  int_hblank_incs_scx4
  int_hblank_incs_scx5
  int_hblank_incs_scx6
  int_hblank_incs_scx7
  int_hblank_nops_scx0
  int_hblank_nops_scx1
  int_hblank_nops_scx2
  int_hblank_nops_scx3
  int_hblank_nops_scx4
  int_hblank_nops_scx5
  int_hblank_nops_scx6
  int_hblank_nops_scx7
  int_lyc_halt
  int_lyc_incs
  int_lyc_nops
  int_oam_halt
  int_oam_incs
  int_oam_nops
  int_vblank1_halt
  int_vblank1_incs
  int_vblank1_nops
  int_vblank2_halt
  int_vblank2_incs
  int_vblank2_nops
  is_if_set_during_ime0
  lcdon_halt_to_vblank_int_a
  lcdon_halt_to_vblank_int_b
  lcdon_nops_to_vblank_int_a
  lcdon_nops_to_vblank_int_b
  lcdon_to_if_oam_a
  lcdon_to_if_oam_b
  lcdon_to_ly1_a
  lcdon_to_ly1_b
  lcdon_to_ly2_a
  lcdon_to_ly2_b
  lcdon_to_ly3_a
  lcdon_to_ly3_b
  lcdon_to_lyc1_int
  lcdon_to_lyc2_int
  lcdon_to_lyc3_int
  lcdon_to_oam_int_l0
  lcdon_to_oam_int_l1
  lcdon_to_oam_int_l2
  lcdon_to_oam_unlock_a
  lcdon_to_oam_unlock_b
  lcdon_to_oam_unlock_c
  lcdon_to_oam_unlock_d
  lcdon_to_stat0_a
  lcdon_to_stat0_b
  lcdon_to_stat0_c
  lcdon_to_stat0_d
  lcdon_to_stat1_a
  lcdon_to_stat1_b
  lcdon_to_stat1_c
  lcdon_to_stat1_d
  lcdon_to_stat1_e
  lcdon_to_stat2_a
  lcdon_to_stat2_b
  lcdon_to_stat2_c
  lcdon_to_stat2_d
  lcdon_to_stat3_a
  lcdon_to_stat3_b
  lcdon_to_stat3_c
  lcdon_to_stat3_d
  line_144_oam_int_a
  line_144_oam_int_b
  line_144_oam_int_c
  line_144_oam_int_d
  line_153_ly_a
  line_153_ly_b
  line_153_ly_c
  line_153_ly_d
  line_153_ly_e
  line_153_ly_f
  line_153_lyc0_int_inc_sled
  line_153_lyc0_stat_timing_a
  line_153_lyc0_stat_timing_b
  line_153_lyc0_stat_timing_c
  line_153_lyc0_stat_timing_d
  line_153_lyc0_stat_timing_e
  line_153_lyc0_stat_timing_f
  line_153_lyc0_stat_timing_g
  line_153_lyc0_stat_timing_h
  line_153_lyc0_stat_timing_i
  line_153_lyc0_stat_timing_j
  line_153_lyc0_stat_timing_k
  line_153_lyc0_stat_timing_l
  line_153_lyc0_stat_timing_m
  line_153_lyc0_stat_timing_n
  line_153_lyc153_stat_timing_a
  line_153_lyc153_stat_timing_b
  line_153_lyc153_stat_timing_c
  line_153_lyc153_stat_timing_d
  line_153_lyc153_stat_timing_e
  line_153_lyc153_stat_timing_f
  line_153_lyc_a
  line_153_lyc_b
  line_153_lyc_c
  line_153_lyc_int_a
  line_153_lyc_int_b
  line_65_ly
  lyc1_int_halt_a
  lyc1_int_halt_b
  lyc1_int_if_edge_a
  lyc1_int_if_edge_b
  lyc1_int_if_edge_c
  lyc1_int_if_edge_d
  lyc1_int_nops_a
  lyc1_int_nops_b
  lyc1_write_timing_a
  lyc1_write_timing_b
  lyc1_write_timing_c
  lyc1_write_timing_d
  lyc2_int_halt_a
  lyc2_int_halt_b
  lyc_int_halt_a
  lyc_int_halt_b
  oam_int_halt_a
  oam_int_halt_b
  oam_int_if_edge_a
  oam_int_if_edge_b
  oam_int_if_edge_c
  oam_int_if_edge_d
  oam_int_if_level_c
  oam_int_if_level_d
  oam_int_inc_sled
  oam_int_nops_a
  oam_int_nops_b
  oam_read_l0_a
  oam_read_l0_b
  oam_read_l0_c
  oam_read_l0_d
  oam_read_l1_a
  oam_read_l1_b
  oam_read_l1_c
  oam_read_l1_d
  oam_read_l1_e
  oam_read_l1_f
  oam_write_l0_a
  oam_write_l0_b
  oam_write_l0_c
  oam_write_l0_d
  oam_write_l0_e
  oam_write_l1_a
  oam_write_l1_b
  oam_write_l1_c
  oam_write_l1_d
  oam_write_l1_e
  oam_write_l1_f
  poweron_bgp_000
  poweron_div_000
  poweron_div_004
  poweron_div_005
  poweron_dma_000
  poweron_if_000
  poweron_lcdc_000
  poweron_ly_000
  poweron_ly_119
  poweron_ly_120
  poweron_ly_233
  poweron_ly_234
  poweron_lyc_000
  poweron_oam_000
  poweron_oam_005
  poweron_oam_006
  poweron_oam_069
  poweron_oam_070
  poweron_oam_119
  poweron_oam_120
  poweron_oam_121
  poweron_oam_183
  poweron_oam_184
  poweron_oam_233
  poweron_oam_234
  poweron_oam_235
  poweron_obp0_000
  poweron_obp1_000
  poweron_sb_000
  poweron_sc_000
  poweron_scx_000
  poweron_scy_000
  poweron_stat_000
  poweron_stat_005
  poweron_stat_006
  poweron_stat_007
  poweron_stat_026
  poweron_stat_027
  poweron_stat_069
  poweron_stat_070
  poweron_stat_119
  poweron_stat_120
  poweron_stat_121
  poweron_stat_140
  poweron_stat_141
  poweron_stat_183
  poweron_stat_184
  poweron_stat_234
  poweron_stat_235
  poweron_tac_000
  poweron_tima_000
  poweron_tma_000
  poweron_vram_000
  poweron_vram_025
  poweron_vram_026
  poweron_vram_069
  poweron_vram_070
  poweron_vram_139
  poweron_vram_140
  poweron_vram_183
  poweron_vram_184
  poweron_wx_000
  poweron_wy_000
  ppu_sprite0_scx0_a
  ppu_sprite0_scx0_b
  ppu_sprite0_scx1_a
  ppu_sprite0_scx1_b
  ppu_sprite0_scx2_a
  ppu_sprite0_scx2_b
  ppu_sprite0_scx3_a
  ppu_sprite0_scx3_b
  ppu_sprite0_scx4_a
  ppu_sprite0_scx4_b
  ppu_sprite0_scx5_a
  ppu_sprite0_scx5_b
  ppu_sprite0_scx6_a
  ppu_sprite0_scx6_b
  ppu_sprite0_scx7_a
  ppu_sprite0_scx7_b
  sprite4_0_a
  sprite4_0_b
  sprite4_1_a
  sprite4_1_b
  sprite4_2_a
  sprite4_2_b
  sprite4_3_a
  sprite4_3_b
  sprite4_4_a
  sprite4_4_b
  sprite4_5_a
  sprite4_5_b
  sprite4_6_a
  sprite4_6_b
  sprite4_7_a
  sprite4_7_b
  sprite_0_a
  sprite_0_b
  sprite_1_a
  sprite_1_b
  stat_write_glitch_l0_a
  stat_write_glitch_l0_b
  stat_write_glitch_l0_c
  stat_write_glitch_l143_a
  stat_write_glitch_l143_b
  stat_write_glitch_l143_c
  stat_write_glitch_l143_d
  stat_write_glitch_l154_a
  stat_write_glitch_l154_b
  stat_write_glitch_l154_c
  stat_write_glitch_l154_d
  stat_write_glitch_l1_a
  stat_write_glitch_l1_b
  stat_write_glitch_l1_c
  stat_write_glitch_l1_d
  vblank2_int_halt_a
  vblank2_int_halt_b
  vblank2_int_if_a
  vblank2_int_if_b
  vblank2_int_if_c
  vblank2_int_if_d
  vblank2_int_inc_sled
  vblank2_int_nops_a
  vblank2_int_nops_b
  vblank_int_halt_a
  vblank_int_halt_b
  vblank_int_if_a
  vblank_int_if_b
  vblank_int_if_c
  vblank_int_if_d
  vblank_int_inc_sled
  vblank_int_nops_a
  vblank_int_nops_b
  vram_read_l0_a
  vram_read_l0_b
  vram_read_l0_c
  vram_read_l0_d
  vram_read_l1_a
  vram_read_l1_b
  vram_read_l1_c
  vram_read_l1_d
  vram_write_l0_a
  vram_write_l0_b
  vram_write_l0_c
  vram_write_l0_d
  vram_write_l1_a
  vram_write_l1_b
  vram_write_l1_c
  vram_write_l1_d
  win0_a
  win0_b
  win0_scx3_a
  win0_scx3_b
  win10_a
  win10_b
  win10_scx3_a
  win10_scx3_b
  win11_a
  win11_b
  win12_a
  win12_b
  win13_a
  win13_b
  win14_a
  win14_b
  win15_a
  win15_b
  win1_a
  win1_b
  win2_a
  win2_b
  win3_a
  win3_b
  win4_a
  win4_b
  win5_a
  win5_b
  win6_a
  win6_b
  win7_a
  win7_b
  win8_a
  win8_b
  win9_a
  win9_b)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  set(expect "")
  if(rom IN_LIST gb_gbmicrotest_known_fail)
    set(expect EXPECT fail)
  endif()
  set(budget 2)
  if(rom STREQUAL "is_if_set_during_ime0")
    set(budget 60)
  endif()
  gb_rom_test(gbmicrotest-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM gbmicrotest/${rom}.gb
    DETECTOR memory-byte STOP memory-result BUDGET_FRAMES ${budget}
    MEMORY ADDRESS 0xFF82 PASS 0x01 FAIL 0xFF
    ${expect})
endforeach()

# The STAT requests of LYC = 1 and of mode 2 swept a cycle at a time, on
# the DMG-C as well: the console the suite was checked on (a DMG-CPU-08, B
# or C) compares LY 2 dots after the mode 2 condition rises, as gb-c's
# DMG-C does, where the DMG-B keeps SameBoy's gap of 1 and fails
# lyc1_int_if_edge_c (above). oam_int_if_edge, which the gap does not
# move, is the control: both sweeps clear IF the same way, so the IF
# write's landing cancels out (docs/research/dmg-revisions.md, 10;
# maintainer's decision, 2026-12-21). Registered apart, not with MODELS,
# as Gambatte's DMG-C rows are (gambatte.cmake).
foreach(rom
  lyc1_int_if_edge_a
  lyc1_int_if_edge_b
  lyc1_int_if_edge_c
  lyc1_int_if_edge_d
  oam_int_if_edge_a
  oam_int_if_edge_b
  oam_int_if_edge_c
  oam_int_if_edge_d)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(gbmicrotest-${name}@dmg-c PHASE 12 MODEL dmg-c
    SOURCE game-boy-test-roms
    ROM gbmicrotest/${rom}.gb
    DETECTOR memory-byte STOP memory-result BUDGET_FRAMES 2
    MEMORY ADDRESS 0xFF82 PASS 0x01 FAIL 0xFF)
endforeach()

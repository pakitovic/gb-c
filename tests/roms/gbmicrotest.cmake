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
# Left out, read from the test sources: 004-* write their result only to
# VRAM; halt_bug, halt_op_dupe* and is_if_set_during_ime0 use STAT or turn
# the LCD off and on (phase 4); poweron_* check the post-boot state, which
# gate criterion 5 and the phase 3 gate already compare, but for
# poweron_joy_000, phase 6's (below).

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

# Blargg's tests in the phase 3 gate (docs/ROADMAP.md): cpu_instrs,
# instr_timing, mem_timing and mem_timing-2, each as the combined ROM and as
# its individual ROMs, which point at the failing part directly.
#
# cpu_instrs, instr_timing and mem_timing report over serial: "Passed" from
# tests_passed (common/testing.s), "Failed" from exit (common/runtime.s).
# mem_timing-2 has cartridge RAM and uses the newer protocol instead: $A000
# holds $80 while running and the result code at the end, valid once
# $A001-$A003 hold $DE $B0 $61 (docs/research/phase-1.md, D1).
#
# Budgets are gb-cycle's timeout_frames (data, not logic): 1,200 frames,
# 3,600 for the combined cpu_instrs, which needs 55 emulated seconds on a
# DMG (c-sp/game-boy-test-roms, blargg/game-boy-test-roms-howto.md).
#
# PHASE 3: pending (pending.cmake) until each mechanism lands.
#
# halt_bug joins the phase 4 gate, rung 1 (docs/research/phase-4.md,
# maintainer's addition of 2026-12-03). Its mechanism is the CPU's HALT bug
# (phase 2), but it waits for VBlank with HALT and IME clear and shows its
# result on screen only: no serial output, and no cartridge RAM for $A000
# (header $0149 = $00). It needs the functional raster, nothing later.

set(gb_blargg_serial DETECTOR serial STOP serial)
set(gb_blargg_memory
  DETECTOR memory-byte STOP memory-result
  MEMORY ADDRESS 0xA000 PASS 0x00 RUNNING 0x80 SIGNATURE 0xA001 0xDE 0xB0 0x61)

# --- cpu_instrs ---

gb_rom_test(blargg-cpu-instrs PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/cpu_instrs.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 3600 LABELS gate)

gb_rom_test(blargg-cpu-instrs-01-special PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/01-special.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-02-interrupts PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/02-interrupts.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-03-op-sp-hl PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/03-op sp,hl.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-04-op-r-imm PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/04-op r,imm.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-05-op-rp PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/05-op rp.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-06-ld-r-r PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/06-ld r,r.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-07-jr-jp-call-ret-rst PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/07-jr,jp,call,ret,rst.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-08-misc-instrs PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/08-misc instrs.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-09-op-r-r PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/09-op r,r.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-10-bit-ops PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/10-bit ops.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-cpu-instrs-11-op-a-hl PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/cpu_instrs/individual/11-op a,(hl).gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

# --- instr_timing ---

gb_rom_test(blargg-instr-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/instr_timing/instr_timing.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

# --- mem_timing ---

gb_rom_test(blargg-mem-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing/mem_timing.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-mem-timing-01-read-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing/individual/01-read_timing.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-mem-timing-02-write-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing/individual/02-write_timing.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-mem-timing-03-modify-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing/individual/03-modify_timing.gb"
  ${gb_blargg_serial} BUDGET_FRAMES 1200 LABELS gate)

# --- mem_timing-2 ---

gb_rom_test(blargg-mem-timing-2 PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing-2/mem_timing.gb"
  ${gb_blargg_memory} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-mem-timing-2-01-read-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing-2/rom_singles/01-read_timing.gb"
  ${gb_blargg_memory} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-mem-timing-2-02-write-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing-2/rom_singles/02-write_timing.gb"
  ${gb_blargg_memory} BUDGET_FRAMES 1200 LABELS gate)

gb_rom_test(blargg-mem-timing-2-03-modify-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM "blargg/mem_timing-2/rom_singles/03-modify_timing.gb"
  ${gb_blargg_memory} BUDGET_FRAMES 1200 LABELS gate)

# --- halt_bug (phase 4) ---

# Reference palette of this suite (docs/research/phase-4.md, D2), shades 0
# to 3 (c-sp v7.0, blargg/game-boy-test-roms-howto.md).
set(gb_blargg_palette FFFFFF AAAAAA 555555 000000)

# No end signal: judged at 2 emulated seconds, 120 frames, on the last
# complete frame (phase-4.md, D3): the time c-sp's howto gives for halt_bug
# on DMG-C, and the shootout's runtime (testroms/blargg.py). The reference
# was captured on hardware, DMG-C and CGB alike (c-sp v7.0).
gb_rom_test(blargg-halt-bug PHASE 4
  SOURCE game-boy-test-roms
  ROM "blargg/halt_bug.gb"
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 120
  REFERENCE "blargg/halt_bug-dmg-cgb.png" PALETTE ${gb_blargg_palette}
  LABELS gate rung1)

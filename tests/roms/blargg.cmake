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

# Phase 12 (docs/research/phase-12.md, D21, D24): the three ROMs judged by
# a picture c-sp took on a DMG-C, halt_bug, the oam_bug aggregate and
# dmg_sound, also run on the DMG-C (<name>@dmg-c), the aggregate there
# held-out (models.cmake). Their DMG-B registrations stay as they are.

# No end signal: judged at 2 emulated seconds, 120 frames, on the last
# complete frame (phase-4.md, D3): the time c-sp's howto gives for halt_bug
# on DMG-C, and the shootout's runtime (testroms/blargg.py). The reference
# was captured on hardware, DMG-C and CGB alike (c-sp v7.0).
gb_rom_test(blargg-halt-bug PHASE 4
  SOURCE game-boy-test-roms
  ROM "blargg/halt_bug.gb"
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 120
  REFERENCE "blargg/halt_bug-dmg-cgb.png" PALETTE ${gb_blargg_palette}
  MODELS dmg-c
  LABELS gate rung1)

# --- oam_bug (phase 5) ---

# The DMG OAM corruption bug (docs/research/phase-5.md, "ROM test lists").
# The singles have cartridge RAM and report on $A000 as mem_timing-2 does
# (oam_bug/readme.txt, "Output to memory"). 1,200 frames, as the other
# singles (phase-5.md, Q6).
#
# 7-timing_effect is not judged on $A000 (phase-5.md, D8): it prints the
# whole OAM at every timing it corrupts, overflows its 8 KiB of cartridge
# RAM into the WRAM its own code runs from and never writes a result, on
# SameBoy as on any faithful model. It is covered by the aggregate below
# and by sameboy-compare on the single (tests/sameboy-compare).
#
# PHASE 5: 2 and 8 are pending (pending.cmake) until the read trigger
# lands (D5, fourth step); 4 and 5 pass since the write and IDU triggers
# (third step); 1, 3 and 6 need no corruption and passed from the start,
# so the triggers cannot break them.
foreach(rom 1-lcd_sync 2-causes 3-non_causes 4-scanline_timing
            5-timing_bug 6-timing_no_bug 8-instr_effect)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(blargg-oam-bug-${name} PHASE 5
    SOURCE game-boy-test-roms
    ROM "blargg/oam_bug/rom_singles/${rom}.gb"
    ${gb_blargg_memory} BUDGET_FRAMES 1200 LABELS gate)
endforeach()

# The aggregate shows its result on screen only. c-sp verified it on a
# DMG-C (DMG-CPU-08) in 21 s, and its oam_bug-dmg.png is that capture
# (c-sp v7.0, blargg/game-boy-test-roms-howto.md). From $0100, SameBoy
# shows "Passed" about 1,260 frames in; it is judged at 1,500 frames on
# the last complete frame (phase-5.md, D5; phase-4.md, D3).
gb_rom_test(blargg-oam-bug PHASE 5
  SOURCE game-boy-test-roms
  ROM "blargg/oam_bug/oam_bug.gb"
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1500
  REFERENCE "blargg/oam_bug/oam_bug-dmg.png" PALETTE ${gb_blargg_palette}
  MODELS dmg-c
  LABELS gate)

# --- dmg_sound (phase 8) ---

# The DMG APU (docs/research/phase-8.md, "ROM test lists"; decision 4).
# The singles have cartridge RAM and report on $A000, as the oam_bug
# singles do. They run with the boot ROM, so the APU starts as the boot
# ROM leaves it. Budget: about 1.3 times the frame SameBoy (DMG-B, from
# power-on) writes each result at, rounded up to 50 (measured: 385, 900,
# 1,344, 409, 407, 390, 370, 417, 371, 569, 378, 569): a single that does
# not report costs its whole budget, about 115 s for 2,000 frames under
# QEMU and ASan (ARM 32-bit job, PR #102).
#
# The combined ROM repeats its cases forever on hardware; its reference is
# SameBoy's picture, which stops (c-sp v7.0,
# blargg/game-boy-test-roms-howto.md, note 3). SameBoy from power-on
# matches it from about frame 2,450 on, still at 4,000: judged at 2,700
# on the last complete frame (phase-4.md, D3).
#
# PHASE 8: pending (pending.cmake) until each mechanism lands (D22).
set(gb_blargg_dmg_sound
  "01-registers" 550                "02-len ctr" 1200
  "03-trigger" 1750                 "04-sweep" 550
  "05-sweep details" 550            "06-overflow on trigger" 550
  "07-len sweep period sync" 500    "08-len ctr during power" 550
  "09-wave read while on" 500       "10-wave trigger while on" 750
  "11-regs after power" 500         "12-wave write while on" 750)
while(gb_blargg_dmg_sound)
  list(POP_FRONT gb_blargg_dmg_sound rom frames)
  string(REPLACE " " "-" name "${rom}")
  string(REPLACE "_" "-" name "${name}")
  gb_rom_test(blargg-dmg-sound-${name} PHASE 8
    SOURCE game-boy-test-roms
    ROM "blargg/dmg_sound/rom_singles/${rom}.gb"
    BOOT_ROM dmg-boot-rom
    ${gb_blargg_memory} BUDGET_FRAMES ${frames} LABELS gate)
endwhile()

gb_rom_test(blargg-dmg-sound PHASE 8
  SOURCE game-boy-test-roms
  ROM "blargg/dmg_sound/dmg_sound.gb"
  BOOT_ROM dmg-boot-rom
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 2700
  REFERENCE "blargg/dmg_sound/dmg_sound-dmg.png" PALETTE ${gb_blargg_palette}
  MODELS dmg-c
  LABELS gate)

# Mooneye Test Suite in the phase 3 and phase 4 gates (docs/ROADMAP.md).
#
# Phase 3: acceptance/timer and the CPU acceptance tests that do not depend
# on the PPU, for DMG-ABC. With no PPU, LY never reaches 144: quit.s then
# skips the screen (is_ppu_broken), so these tests run on the phase 3 core.
#
# Phase 4 (docs/research/phase-4.md, D7 and the ladder in docs/ROADMAP.md):
# the PPU tests, OAM DMA, and the tests phase 3 left out because they wait
# on LY or a VBlank/STAT interrupt or time CPU accesses with OAM DMA. Each
# carries the label of its rung (rung1 ... rung6).
#
# Every test ends with LD B,B and leaves B C D E H L = 3 5 8 13 21 34 on a
# pass (common/lib/quit.s), except manual-only/sprite_priority, which is
# judged by its screen.
#
# Budget: gb-cycle's timeout_frames for mooneye-acceptance (data, not logic).
#
# PHASE 3 and 4: closed. PHASE 7 (MBC2, MBC5): run since D18's third and
# fourth steps. PHASE 8: the two APU register tests, pending until the APU
# lands (docs/research/phase-8.md, D22).
#
# Left out, read from the test sources at mooneye-test-suite master:
#   - oam_dma/sources-GS needs an MBC5 cartridge: phase 7 (below, run
#     since D18's fourth step);
#   - bits/unused_hwio-GS and boot_hwio-dmgABCmgb read APU registers:
#     phase 8 (phase-4.md, D7; below);
#   - the AGB's: *-A. The *-dmg0 and *-mgb tests joined in phase 12, the
#     *-S, *-sgb and *-sgb2 ones in phase 13 (below) and the *-C and
#     *-cgb* ones in phase 15 (cgb.cmake).

# Reference palette of this suite (phase-4.md, D2): c-sp's
# sprite_priority-dmg.png, shades 0 to 3 (c-sp v7.0,
# mooneye-test-suite/game-boy-test-roms-howto.md).
set(gb_mooneye_palette FFFFFF AAAAAA 555555 000000)

set(gb_mooneye DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 180)

# gb_mooneye_test(<name> <gb_rom_test arguments>...): gb_rom_test() with
# the MODELS the ROM's name gives (docs/research/phase-12.md, M6, D21;
# models.cmake). Gekkio names a test after the models it passes on
# (mooneye-test-suite README, "Test naming"): no suffix or -GS, every DMG
# and the MGB, and the SGBs too (G is "dmg+mgb", S "sgb+sgb2"); -dmgABC,
# the three DMG revisions but the DMG-0; -dmgABCmgb, those and the MGB.
# gb-c's DMG-A is its DMG-B, so the test's own registration covers both.
# Of the SGBs a test with no suffix or -GS runs on the SGB alone, never on
# the SGB2 or the PAL one (docs/research/phase-13.md, D3, D12). Any other
# suffix names models the test is not registered on through here: it
# stops the configure. A test with no suffix passes on every model, the
# five CGBs among them (docs/research/phase-15.md, D11), which a test
# judged by its registers takes here; one judged by its screen has
# another picture on a CGB and is registered apart (cgb.cmake). The -S, -sgb and -sgb2 tests have no DMG
# registration and are listed with phase 13's (below).
function(gb_mooneye_test name)
  cmake_parse_arguments(mooneye "" "ROM" "" ${ARGN})
  get_filename_component(rom "${mooneye_ROM}" NAME_WE)
  if(rom MATCHES "-dmgABCmgb$")
    set(models dmg-c mgb)
  elseif(rom MATCHES "-dmgABC$")
    set(models dmg-c)
  elseif(rom MATCHES "-GS$")
    set(models dmg-0 dmg-c mgb sgb)
  elseif(NOT rom MATCHES "-[A-Za-z0-9]+$")
    set(models dmg-0 dmg-c mgb sgb)
    if(NOT "REFERENCE" IN_LIST ARGN)
      list(APPEND models cgb-0 cgb-b cgb-c cgb-d cgb-e)
    endif()
  else()
    message(FATAL_ERROR "gb_mooneye_test(${name}): ${rom} names models "
                        "this list does not know")
  endif()
  gb_rom_test(${name} ${ARGN} MODELS ${models})
endfunction()

# --- acceptance/timer ---

gb_mooneye_test(mooneye-acceptance-timer-div-write PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/div_write.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-rapid-toggle PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/rapid_toggle.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim00 PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim00.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim00-div-trigger PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim00_div_trigger.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim01 PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim01.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim01-div-trigger PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim01_div_trigger.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim10 PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim10.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim10-div-trigger PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim10_div_trigger.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim11 PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim11.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tim11-div-trigger PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tim11_div_trigger.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tima-reload PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tima_reload.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tima-write-reloading PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tima_write_reloading.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-timer-tma-write-reloading PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/timer/tma_write_reloading.gb
  ${gb_mooneye} LABELS gate)

# --- CPU, interrupts, serial and post-boot state ---

gb_mooneye_test(mooneye-acceptance-bits-reg-f PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/bits/reg_f.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-boot-div-dmgabcmgb PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/boot_div-dmgABCmgb.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-boot-regs-dmgabc PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/boot_regs-dmgABC.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-div-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/div_timing.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-ei-sequence PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ei_sequence.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-ei-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ei_timing.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-halt-ime1-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/halt_ime1_timing.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-if-ie-registers PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/if_ie_registers.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-instr-daa PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/instr/daa.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-intr-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/intr_timing.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-pop-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/pop_timing.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-rapid-di-ei PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/rapid_di_ei.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-reti-intr-timing PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/reti_intr_timing.gb
  ${gb_mooneye} LABELS gate)

gb_mooneye_test(mooneye-acceptance-serial-boot-sclk-align-dmgabcmgb PHASE 3
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/serial/boot_sclk_align-dmgABCmgb.gb
  ${gb_mooneye} LABELS gate)

# --- emulator-only/mbc1 (phase-3.md, D7) ---
# Verified by their author on a flash cartridge with a genuine MBC1B1 chip;
# none waits on LY. multicart_rom_8Mb (MBC1M) is phase 10, below: a
# multicart cannot be told from its header (GBCTR, "MBC1 multicarts").
#
# Budgets: gb-cycle's timeout_frames for mooneye-emulator-mbc1-mbc5 (data,
# not logic): the bits_* tests sweep whole register ranges and need more
# than the suite's 180 frames.

set(gb_mooneye_mbc1
  bits_bank1 420  bits_bank2 420  bits_mode 540  bits_ramg 780
  ram_64kb 180    ram_256kb 180   rom_512kb 180  rom_1Mb 180
  rom_2Mb 180     rom_4Mb 180     rom_8Mb 180    rom_16Mb 180)
while(gb_mooneye_mbc1)
  list(POP_FRONT gb_mooneye_mbc1 rom frames)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  gb_mooneye_test(mooneye-emulator-only-mbc1-${name} PHASE 3
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/emulator-only/mbc1/${rom}.gb
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES ${frames}
    LABELS gate)
endwhile()

# --- emulator-only/mbc1/multicart_rom_8Mb (phase-10.md, D14) ---
# The MBC1M wiring (M1), told from a plain MBC1 by the loader once at load
# (D9). Same budget as the other 1 MiB ROMs of the folder.
gb_mooneye_test(mooneye-emulator-only-mbc1-multicart-rom-8mb PHASE 10
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/emulator-only/mbc1/multicart_rom_8Mb.gb
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 180
  LABELS gate)

# --- Phase 4 -----------------------------------------------------------------

# gb_mooneye_phase4(<rung> <rom>...): one mooneye-registers test per ROM,
# named after its path.
function(gb_mooneye_phase4 rung)
  foreach(rom IN LISTS ARGN)
    string(TOLOWER "${rom}" name)
    string(REGEX REPLACE "[/_]" "-" name "${name}")
    gb_mooneye_test(mooneye-acceptance-${name} PHASE 4
      SOURCE game-boy-test-roms
      ROM mooneye-test-suite/acceptance/${rom}.gb
      ${gb_mooneye} LABELS gate ${rung})
  endforeach()
endfunction()

# Rung 1, functional raster: judged by its screen.
gb_mooneye_test(mooneye-manual-only-sprite-priority PHASE 4
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/manual-only/sprite_priority.gb
  DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 180
  REFERENCE mooneye-test-suite/manual-only/sprite_priority-dmg.png
  PALETTE ${gb_mooneye_palette}
  LABELS gate rung1)

# Rung 2, OAM access.
gb_mooneye_phase4(rung2 bits/mem_oam)

# Rung 3, STAT, LY and LYC with a fixed-length mode 3; and (D7) the tests
# that wait on LY or a VBlank/STAT interrupt.
gb_mooneye_phase4(rung3
  ppu/intr_1_2_timing-GS ppu/intr_2_0_timing ppu/intr_2_mode3_timing
  ppu/intr_2_oam_ok_timing ppu/vblank_stat_intr-GS ppu/stat_irq_blocking
  ppu/stat_lyc_onoff
  di_timing-GS halt_ime0_ei halt_ime0_nointr_timing halt_ime1_timing2-GS
  interrupts/ie_push)

# Rung 4, LCD off/on and restart.
gb_mooneye_phase4(rung4 ppu/lcdon_timing-GS ppu/lcdon_write_timing-GS)

# Rung 5, variable-length mode 3.
gb_mooneye_phase4(rung5
  ppu/hblank_ly_scx_timing-GS ppu/intr_2_mode0_timing)
# Runs past gb-cycle's 180 frames: it reaches LD B,B at frame 238 from the
# $0100 handoff, on gb-c and on SameBoy alike (sameboy-compare finds no
# divergence on it); 300 frames, for this ROM only (maintainer's decision,
# 2026-12-03), well under c-sp's 120 emulated seconds.
gb_mooneye_test(mooneye-acceptance-ppu-intr-2-mode0-timing-sprites PHASE 4
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ppu/intr_2_mode0_timing_sprites.gb
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 300
  LABELS gate rung5)
# On the DMG-0 from its own boot ROM, held-out (phase-12.md, D24;
# models.cmake, GB_ROM_MODEL_OWN): the boot ROM's 334 frames over the
# budget above.
gb_rom_test(mooneye-acceptance-ppu-intr-2-mode0-timing-sprites@dmg-0
  PHASE 12
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ppu/intr_2_mode0_timing_sprites.gb
  MODEL dmg-0 BOOT_ROM dmg0-boot-rom
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 634
  LABELS held-out model-dmg-0)

# Rung 6, OAM DMA and the CPU accesses timed with it (D7).
gb_mooneye_phase4(rung6
  oam_dma/basic oam_dma/reg_read oam_dma_start oam_dma_timing
  oam_dma_restart
  add_sp_e_timing call_timing call_timing2 call_cc_timing call_cc_timing2
  jp_timing jp_cc_timing ld_hl_sp_e_timing push_timing ret_timing
  ret_cc_timing reti_timing rst_timing)

# --- Phase 7 -----------------------------------------------------------------

# Gate criterion 1 (docs/ROADMAP.md, phase 7; docs/research/phase-7.md,
# D17): emulator-only/mbc2 and mbc5, verified by their author on genuine
# MBC2A and MBC5 chips, and acceptance/oam_dma/sources-GS, which needs an
# MBC5 cartridge with RAM (header $1B; phase-4.md, D4). The MBC2 ROMs run
# since D18's third step, the MBC5 ones and sources-GS since its fourth.
#
# Budgets: about twice the frames SameBoy ea667ad7 (GB_MODEL_DMG_B, boot
# ROM, then from $0100) takes to reach LD B,B, rounded up to the mbc1
# list's steps: bits_ramg 356 frames, bits_romb 187, bits_unused 175,
# ram 29, sources-GS 37, the rom_* ones 14 at most.
set(gb_mooneye_phase7
  mbc2/bits_ramg 780  mbc2/bits_romb 420  mbc2/bits_unused 420
  mbc2/ram 180        mbc2/rom_512kb 180  mbc2/rom_1Mb 180
  mbc2/rom_2Mb 180
  mbc5/rom_512kb 180  mbc5/rom_1Mb 180    mbc5/rom_2Mb 180
  mbc5/rom_4Mb 180    mbc5/rom_8Mb 180    mbc5/rom_16Mb 180
  mbc5/rom_32Mb 180   mbc5/rom_64Mb 180)
while(gb_mooneye_phase7)
  list(POP_FRONT gb_mooneye_phase7 rom frames)
  string(TOLOWER "${rom}" name)
  string(REGEX REPLACE "[/_]" "-" name "${name}")
  gb_mooneye_test(mooneye-emulator-only-${name} PHASE 7
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/emulator-only/${rom}.gb
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES ${frames}
    LABELS gate)
endwhile()

gb_mooneye_test(mooneye-acceptance-oam-dma-sources-gs PHASE 7
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/oam_dma/sources-GS.gb
  ${gb_mooneye} LABELS gate)

# --- Phase 8: APU registers (docs/research/phase-8.md, "ROM test lists") ---
#
# Both read the APU registers' unused bits and post-boot values, so they
# run with the boot ROM. SameBoy ea667ad7 (GB_MODEL_DMG_B) reaches LD B,B
# at frame 345 from power-on; 600 frames leaves room.
foreach(rom bits/unused_hwio-GS boot_hwio-dmgABCmgb)
  string(TOLOWER "${rom}" name)
  string(REGEX REPLACE "[/_]" "-" name "${name}")
  gb_mooneye_test(mooneye-acceptance-${name} PHASE 8
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/${rom}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate)
endforeach()

# --- Phase 12: the tests of one model (docs/research/phase-12.md, M2, D20,
# D21, D24; docs/ROADMAP.md, phase 12 gate) ---------------------------------
#
# The tests above run on the models their names state (gb_mooneye_test());
# these pass on one model only, so they are registered on it alone and are
# pending until the core runs it (models.cmake).
#
# DMG-0: boot_regs, boot_div and boot_hwio, each from the DMG-0 boot ROM
# and from the post-boot state gb-c takes from its own run of that boot
# ROM (D20). With the boot ROM the budget is the DMG-B boot_hwio's, 600
# frames; boot_hwio reads the APU registers the boot ROM leaves, as its
# -dmgABCmgb sibling above.
foreach(rom boot_regs-dmg0 boot_div-dmg0 boot_hwio-dmg0)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  gb_rom_test(mooneye-acceptance-${name} PHASE 12
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/${rom}.gb
    MODEL dmg-0
    ${gb_mooneye} LABELS gate model-dmg-0)
  gb_rom_test(mooneye-acceptance-${name}-boot-rom PHASE 12
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/${rom}.gb
    MODEL dmg-0 BOOT_ROM dmg0-boot-rom
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate model-dmg-0)
endforeach()

# MGB: boot_regs-mgb, from the MGB boot ROM and from the post-boot state
# (SameBoy's, M2), and wilbertpol's copy of it, which ends with $ED
# (wilbertpol.cmake).
gb_rom_test(mooneye-acceptance-boot-regs-mgb PHASE 12
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/boot_regs-mgb.gb
  MODEL mgb
  ${gb_mooneye} LABELS gate model-mgb)
gb_rom_test(mooneye-acceptance-boot-regs-mgb-boot-rom PHASE 12
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/boot_regs-mgb.gb
  MODEL mgb BOOT_ROM mgb-boot-rom
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
  LABELS gate model-mgb)
gb_rom_test(wilbertpol-misc-boot-regs-mgb PHASE 12
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite-wilbertpol/misc/boot_regs-mgb.gb
  MODEL mgb
  DETECTOR mooneye-registers STOP ed BUDGET_FRAMES 180
  LABELS gate model-mgb)

# MGB, held-out (D24): madness/mgb_oam_dma_halt_sprites, which shows what
# an OAM DMA started around HALT leaves on the MGB's screen. It has no
# LD B,B: it is judged by the last complete frame of a fixed budget, 60
# frames past the boot ROM's 334, against its *_expected.png, whose three
# greys are shades 0 to 2. Not debugged while the phase is developed.
#
# The held-out run at closing (docs/research/phase-12.md, "Held-out
# run"): it fails, 18 pixels, as SameBoy's MGB fails it, gb-c and SameBoy
# drawing the same 450 frames and running the same 2,307,401 instructions
# from power-on. The picture is the same from frame 350 to frame 1,000,
# so the budget is not the cause. The 18 pixels are the object the MGB
# draws from the OAM DMA's bus while the CPU is halted, its position and
# tile made of the byte being written, the byte it replaces and the next
# one ORed and masked; the test's author gives the formula as observed
# and no mechanism for it, on an MGB only, and neither SameBoy nor gb-c
# draws an object there. Kept EXPECT fail, as SameBoy fails it
# (maintainer's decision, 2026-12-11).
#
# PHASE 12, held-out: disabled until phase 12 closed, a gate test since.
gb_rom_test(mooneye-madness-mgb-oam-dma-halt-sprites PHASE 12
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/madness/mgb_oam_dma_halt_sprites.gb
  MODEL mgb BOOT_ROM mgb-boot-rom
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 394
  REFERENCE mooneye-test-suite/madness/mgb_oam_dma_halt_sprites_expected.png
  PALETTE FFFFFF B0B0B0 686868 000000
  EXPECT fail
  LABELS held-out model-mgb)

# --- Phase 13: the SGB and the SGB2 ------------------------------------------
# docs/ROADMAP.md, phase 13 gate; docs/research/phase-13.md, D5, D12 and
# "Test lists". The tests of the post-boot state, each from its model's
# boot ROM and from the post-boot state the core sets itself (SameBoy's,
# D5): boot_regs-sgb on the SGB, boot_regs-sgb2 on the SGB2, and the three
# -S tests (boot_div, boot_div2, boot_hwio) on both, since S names the SGB
# and the SGB2 and the gate lists them on each. The tests with no suffix
# or -GS run on the SGB through gb_mooneye_test() (above).
#
# Pending while the core refuses the SGB models (models.cmake,
# GB_ROM_PENDING_MODELS) until the second step lands them (D17). With the
# boot ROM: 600 frames, as the other models' (the SGB's boot ROM sends its
# six header packets and shows no scrolling logo, so it is the shorter).
foreach(rom boot_div-S boot_div2-S boot_hwio-S)
  string(TOLOWER "${rom}" name)
  string(REPLACE "_" "-" name "${name}")
  gb_rom_test(mooneye-acceptance-${name} PHASE 13
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/${rom}.gb
    MODEL sgb MODELS sgb2
    ${gb_mooneye} LABELS gate model-sgb)
  gb_rom_test(mooneye-acceptance-${name}-boot-rom PHASE 13
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/${rom}.gb
    MODEL sgb BOOT_ROM sgb-boot-rom MODELS sgb2
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate model-sgb)
endforeach()
foreach(model sgb sgb2)
  gb_rom_test(mooneye-acceptance-boot-regs-${model} PHASE 13
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/boot_regs-${model}.gb
    MODEL ${model}
    ${gb_mooneye} LABELS gate model-${model})
  gb_rom_test(mooneye-acceptance-boot-regs-${model}-boot-rom PHASE 13
    SOURCE game-boy-test-roms
    ROM mooneye-test-suite/acceptance/boot_regs-${model}.gb
    MODEL ${model} BOOT_ROM ${model}-boot-rom
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate model-${model})
endforeach()

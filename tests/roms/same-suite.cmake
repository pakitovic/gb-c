# SameSuite in the phase 4 held-out (docs/research/phase-4.md, D10): one of
# the candidates phase 1 left open (docs/research/phase-1.md, open
# questions).
#
# interrupt/ei_delay_halt: EI followed by HALT with an interrupt pending,
# the delayed EI against the HALT wake-up. Ends with LD B,B and the
# Fibonacci registers (c-sp v7.0, same-suite/game-boy-test-roms-howto.md).
#
# Budget: gb-cycle's timeout_frames for samesuite-interrupt (data, not
# logic).
#
# PHASE 4, held-out: disabled until phase 4 closes (GB_RUN_HELD_OUT=ON).
#
# A SameSuite ROM with no revision in its name also runs on the CGB-D and
# the CGB-E, gate tests of phase 15 (docs/research/phase-15.md, D11;
# cgb.cmake): this one, and the two of phase 8 below from each model's
# boot ROM. And on the AGB, gate tests of phase 16, where SameBoy's passes
# them (docs/research/phase-16.md, step 3).

gb_rom_test(same-suite-interrupt-ei-delay-halt PHASE 4
  SOURCE game-boy-test-roms
  ROM same-suite/interrupt/ei_delay_halt.gb
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 180
  MODELS cgb-d cgb-e agb-a
  LABELS held-out)

# Phase 8 (docs/research/phase-8.md, "ROM test lists"): the two SameSuite
# APU tests checked on a DMG-B. A DIV write that clocks the frame
# sequencer while a channel is triggered. Fibonacci registers at LD B,B;
# with the boot ROM, as SameBoy (DMG-B) reaches LD B,B by frame 397: 600
# frames.
#
# PHASE 8: pending (pending.cmake) until the frame sequencer and the
# pulse channels land (D22, fourth step).
foreach(rom div_write_trigger div_write_trigger_10)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(same-suite-apu-${name} PHASE 8
    SOURCE game-boy-test-roms
    ROM same-suite/apu/${rom}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    MODELS cgb-d cgb-e agb-a
    LABELS gate)
endforeach()

# Phase 13 (docs/ROADMAP.md, phase 13 gate; docs/research/phase-13.md, M6,
# "Test lists"): SameSuite's two sgb/ ROMs. Each sends MLT_REQ over P1 and
# reads back the player the Super NES side answers with, so they need the
# SGB library (src/sgb/, D8) listening to the wire: the fifth step (D17).
# Fibonacci registers at LD B,B. From the SGB's boot ROM, whose header
# packets the library hears first (M4); 600 frames, which covers the 106
# frames the CPU is held at the start (D20) and is checked when they first
# run.
#
# On the SGB, gate. On the SGB2 and on the PAL SGB, held-out (D24;
# models.cmake, GB_ROM_MODEL_HELD_OUT): disabled until phase 13 closed,
# gate tests since (phase-13.md, "Held-out run").
foreach(rom command_mlt_req command_mlt_req_1_incrementing)
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(same-suite-sgb-${name} PHASE 13
    SOURCE game-boy-test-roms
    ROM same-suite/sgb/${rom}.gb
    MODEL sgb BOOT_ROM sgb-boot-rom MODELS sgb2 sgb-pal
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate model-sgb)
  # And from the post-boot state, where no boot ROM sends the header and
  # the bench hands it to the library by a call (D9): on the SGB only.
  gb_rom_test(same-suite-sgb-${name}-post-boot PHASE 13
    SOURCE game-boy-test-roms
    ROM same-suite/sgb/${rom}.gb
    MODEL sgb
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 600
    LABELS gate model-sgb)
endforeach()

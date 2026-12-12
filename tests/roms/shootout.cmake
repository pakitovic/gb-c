# GBEmulatorShootout's daid test in the phase 4 gate (docs/research/phase-4.md,
# D5) and CasualPokePlayer's MBC3 tests in the phase 7 gate (below).
#
# daid ppu_scanline_bgp, rung 5: BGP written in the middle of lines. For one
# pixel the PPU sees the old palette, the new one, or the OR of both (M8),
# so the picture shows where in mode 3 each write lands. The shootout
# accepts three DMG pictures, "hardware and instance dependent"
# (testroms/daid.py). The reference is the one SameBoy produces at the
# pinned commit, ppu_scanline_bgp_1.dmg.png: SameBoy ea667ad7
# (GB_MODEL_DMG_B, official boot ROM) matches it pixel for pixel, and
# differs from _0 and _2 in 464 pixels each. _0 and _2 are hardware
# variants and are never accepted as a pass.
#
# No end signal: judged at the shootout's runtime, 0.5 s, 30 frames, on
# the last complete frame (phase-4.md, D3).

# Reference palette of this suite (phase-4.md, D2): the shootout compares
# greyscale images with these four shades.
set(gb_shootout_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(daid-ppu-scanline-bgp PHASE 4
  SOURCE gbemu-shootout
  ROM daid/ppu_scanline_bgp.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
  REFERENCE daid/ppu_scanline_bgp_1.dmg.png PALETTE ${gb_shootout_palette}
  LABELS gate rung5)

# daid stop_instr, outside every gate: STOP with the LCD on, which the
# shootout expects to blank the DMG's screen (testroms/daid.py). What the
# PPU and the LCD do there is the open question of phase 6
# (docs/research/phase-6.md, M8), and the picture is the shootout's own, with
# no hardware behind it, so the phase did not list it. It is registered for
# the shootout's report (tests/roms/reports/): gb-c follows SameBoy's model there
# (D9) and gives the blank screen, and the test says so if that changes.
gb_rom_test(daid-stop-instr PHASE 6
  SOURCE gbemu-shootout
  ROM daid/stop_instr.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
  REFERENCE daid/stop_instr.dmg.png PALETTE ${gb_shootout_palette})

# CasualPokePlayer's three MBC3 ROMs, phase 7 gate criterion 4
# (docs/ROADMAP.md, phase 7; docs/research/phase-7.md, D17, M4): the RTC
# latch, the width of the RAM gate register and the RTC's invalid banks
# (testroms/cpp.py). The references are the shootout's own pictures, whose
# origin is not stated; latch-rtc-test's is the one that matches SameBoy's
# latch on any write, which gb-c follows (D20). Each passes on SameBoy
# ea667ad7 (GB_MODEL_DMG_B). No end signal: judged at the shootout's
# runtime, 0.5 s, 30 frames, on the last complete frame, as daid's above.
foreach(rom latch-rtc-test ramg-mbc3-test rtc-invalid-banks-test)
  gb_rom_test(cpp-${rom} PHASE 7
    SOURCE gbemu-shootout
    ROM cpp/${rom}.gb
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
    REFERENCE cpp/${rom}.png PALETTE ${gb_shootout_palette}
    LABELS gate)
endforeach()

# CasualPokePlayer's sgb-ext-test, phase 13 gate (docs/ROADMAP.md, phase
# 13; docs/research/phase-13.md, M4, "Test lists"): stress tests of the
# SGB packet protocol, which only a faithful packet machine passes
# (testroms/cpp.py). The reference is the shootout's picture, the Game
# Boy's own 160x144 in black and white, which the framebuffer detector
# judges as it does on every model (D12); SameBoy ea667ad7 (GB_MODEL_SGB)
# matches it shade for shade from frame 400 on, its start animation
# hiding the picture before (measured for the dossier, 2026-12-12). No
# end signal: judged on the last complete frame of 460, from the SGB's
# boot ROM. With the library's first half (D17, fifth step) gb-c matches
# it from frame 220 on, measured in steps of ten; the start that holds the
# CPU for 106 frames (D20), which the second half brings, will move that
# to about frame 326, still inside the budget.
gb_rom_test(cpp-sgb-ext-test PHASE 13
  SOURCE gbemu-shootout
  ROM cpp/sgb-ext-test.gb
  MODEL sgb BOOT_ROM sgb-boot-rom
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 460
  REFERENCE cpp/sgb-ext-test.png PALETTE ${gb_shootout_palette}
  LABELS gate model-sgb)
# The same from the post-boot state, the header handed to the library by
# a call (D9).
gb_rom_test(cpp-sgb-ext-test-post-boot PHASE 13
  SOURCE gbemu-shootout
  ROM cpp/sgb-ext-test.gb
  MODEL sgb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 460
  REFERENCE cpp/sgb-ext-test.png PALETTE ${gb_shootout_palette}
  LABELS gate model-sgb)

# nitro2k01's test ROMs, for their ROM report (tests/roms/reports/
# nitro2k01.toml; AGENTS.md, "ROM reports"). Sources: sources.cmake.
#
# The references do not weigh the same (docs/research/phase-15.md,
# topic 17), so each test says what its picture is: for the two ROMs of
# little-things-gb the picture their README shows, for whichboot.gb
# gb-cycle's fixture. Measured on 2026-12-14: gb-c gives SameBoy's
# picture in every frame of 600 from power-on, on the DMG-B, the MGB, the
# SGB and the SGB2, for every ROM below.
#
# windesync-validate: the window's WX hit with the window off, which
# shifts the rest of the line by a pixel (its README; SameBoy issue 278).
# The reference is a hardware capture, "digitally captured from my Super
# Gameboy using a Saleae logic analyzer clone", 160x144 in three greys
# (shade 2 does not appear; its colour here is the step between its
# neighbours). So the test runs on the SGB, where the reference was
# taken, and on the DMG-B, the model of its report row: the README gives
# the glitch as the DMG's too. PHASE 4: it needs the PPU and nothing
# later. The screen is still from its fifth frame.
gb_rom_test(nitro2k01-windesync-validate PHASE 4
  SOURCE nitro2k01-little-things-gb
  ROM Win-desync-v1.0/windesync-validate.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 60
  REFERENCE windesync-validate/images/windesync-reference-sgb.png
  REFERENCE_SOURCE nitro2k01-little-things-gb-pictures
  PALETTE FFFFFF BFBFBF 7F7F7F 3F3F3F
  MODELS sgb)

# double-halt-cancel: two HALTs in a row with IME clear, which the HALT bug
# makes the CPU read over and over, until the second one, placed in VRAM,
# reads $FF when mode 3 locks VRAM and runs as RST $38 (its README). The
# reference is not a capture: images/bgb-dmg.png is BGB's
# screenshot, which the README gives as the correct result, the one BGB,
# SameBoy and Gambatte show. It is 320x288, each screen pixel a 2x2 block
# (tools/gb-romtest/detect.h), in BGB's green palette, of which only the
# lightest and the darkest appear. The DMG-B only, the model of its report
# row. PHASE 4: it needs the PPU to show its result.
gb_rom_test(nitro2k01-double-halt-cancel PHASE 4
  SOURCE nitro2k01-little-things-gb
  ROM Double-halt-cancel-v1.0/double-halt-cancel.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 60
  REFERENCE double-halt-cancel/images/bgb-dmg.png
  REFERENCE_SOURCE nitro2k01-little-things-gb-pictures
  PALETTE E0F8D0 88C070 346856 081820)

# whichboot.gb v1.1: prints what the boot ROM left behind, the CPU's
# registers, LY and DIV at the handoff and the logo in VRAM, so it runs
# each model's own boot ROM from power-on, never the post-boot state. One
# test a model, in the phase that brought the model. The boot ROM ends
# between frames 300 and 400.
#
# The references are gb-cycle's fixtures, 160x144, in greys and in SGB
# colours. They are an emulator's output, not captures: the author
# publishes no picture of v1.1, and the README's pictures and "Reference
# values for hardware" are of v1.0, which is not run (maintainer's
# decision, 2026-12-14). All five pass, which says that gb-c, gb-cycle
# and SameBoy agree on v1.1; SameBoy gives gb-c's picture in every frame.
# They are the one case where gb-cycle's fixtures judge the CPU or the
# timer (AGENTS.md, "Oracles and their role").
#
# What the README does give for hardware, as text: the registers of each
# console, which the fixtures match, and for the SGB and the SGB2 a range,
# DIV D8.12 to D8.19, the boot ROM's transfer of the header taking a time
# that depends on the header's bits. gb-c reads D8.18 on v1.1, inside it
# (and D8.13 on v1.0, where the README's picture reads D8.15).
#
# Shade 2 appears in no fixture; its two colours here only complete the
# palettes.
set(gb_cycle_grey_palette FFFFFF AAAAAA 555555 000000)
set(gb_cycle_sgb_palette FFEFCE DE944A AD2921 311852)
foreach(model dmg-0 dmg-b mgb sgb sgb2)
  string(REPLACE "-" "" picture ${model})
  string(REPLACE "dmgb" "dmg" picture ${picture})
  if(model MATCHES "^sgb")
    set(palette ${gb_cycle_sgb_palette})
  else()
    set(palette ${gb_cycle_grey_palette})
  endif()
  if(model STREQUAL "dmg-b")
    set(phase 4)
  else()
    set(phase ${GB_MODEL_PHASE_${model}})
  endif()
  gb_rom_test(nitro2k01-whichboot-${model} PHASE ${phase}
    SOURCE nitro2k01-whichboot
    ROM whichboot.gb
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 600
    REFERENCE whichboot-${picture}.png
    REFERENCE_SOURCE gb-cycle-whichboot-fixtures
    PALETTE ${palette})
endforeach()

# The CGB rows. PHASE 15 (docs/research/phase-15.md, "Step 21: the report
# rows"). whichboot.gb on the CGB-0 and the CGB-E, each from its own boot
# ROM, on gb-cycle's fixtures as above. The one for the CGB has a grey,
# #838583, that is no 15-bit colour, where the CGB-0's has #848484 for the
# same pixels' $4210: the reference is that fixture with the CGB-0's grey
# (references/make_references.py).
gb_rom_test(nitro2k01-whichboot-cgb-0 PHASE 15
  SOURCE nitro2k01-whichboot
  ROM whichboot.gb
  MODEL cgb-0 BOOT_ROM ${GB_BOOT_ROM_cgb-0}
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 600
  REFERENCE whichboot-cgb0.png
  REFERENCE_SOURCE gb-cycle-whichboot-fixtures
  COLOURS replicate
  LABELS gate model-cgb-0)
gb_rom_test(nitro2k01-whichboot-cgb-e PHASE 15
  SOURCE nitro2k01-whichboot
  ROM whichboot.gb
  MODEL cgb-e BOOT_ROM ${GB_BOOT_ROM_cgb-e}
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 600
  REFERENCE "${CMAKE_CURRENT_SOURCE_DIR}/references/whichboot-cgb-e.png"
  COLOURS replicate
  LABELS gate model-cgb-e)
# double-halt-cancel on the CGB-E, and its build for the CGB alone, against
# BGB's screenshot for it, images/bgb-gbc.png, which the README gives as
# the correct result.
foreach(rom double-halt-cancel double-halt-cancel-gbconly)
  gb_rom_test(nitro2k01-${rom}@cgb-e PHASE 15
    SOURCE nitro2k01-little-things-gb
    ROM Double-halt-cancel-v1.0/${rom}.gb
    MODEL cgb-e
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 60
    REFERENCE double-halt-cancel/images/bgb-gbc.png
    REFERENCE_SOURCE nitro2k01-little-things-gb-pictures
    COLOURS replicate
    LABELS gate model-cgb-e)
endforeach()

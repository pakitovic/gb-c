# nitro2k01's test ROMs, for their ROM report (tests/roms/reports/
# nitro2k01.toml; AGENTS.md, "ROM reports"). Sources: sources.cmake.
#
# Each reference is the picture its README shows, and they do not weigh
# the same (docs/research/phase-15-notes.md, topic 17), so each test says
# what its picture is. Measured on 2026-12-14: gb-c gives SameBoy's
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

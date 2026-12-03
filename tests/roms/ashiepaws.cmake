# Ashiepaws' (Hacktix) strikethrough and BullyGB in the phase 4 gate
# (docs/ROADMAP.md; docs/research/phase-4.md, D6 and D7).
#
# Neither has an end signal: each is judged at a fixed frame, the last
# complete one (phase-4.md, D3). The shootout lets them run 0.5 s, 30
# frames (c-sp v7.0, each suite's game-boy-test-roms-howto.md).
#
#   - strikethrough, rung 7: OAM DMA conflicts during mode 3.
#   - bully, rung 8: OAM DMA bus conflicts and uninitialised WRAM (D6).
#     Its "Initial VRAM Check" reads the logo the boot ROM leaves in VRAM,
#     so it runs from the official DMG boot ROM and reports skipped without
#     it (D9). The budget counts from power-on, so it holds the boot ROM
#     too: 23,440,328 clocks, 333.8 frames, up to the first fetch at $0100
#     (SameBoy ea667ad7, GB_MODEL_DMG_B), rounded up to 334, plus the 30.
#     SameBoy shows bully.png at that frame with its power-on RAM pattern.
#
# PHASE 4: pending (pending.cmake) until each mechanism lands.

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (c-sp
# v7.0, strikethrough/ and bully/game-boy-test-roms-howto.md).
set(gb_ashiepaws_palette FFFFFF AAAAAA 555555 000000)

gb_rom_test(ashiepaws-strikethrough PHASE 4
  SOURCE game-boy-test-roms
  ROM strikethrough/strikethrough.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
  REFERENCE strikethrough/strikethrough-dmg.png
  PALETTE ${gb_ashiepaws_palette}
  LABELS gate rung7)

gb_rom_test(ashiepaws-bully PHASE 4
  SOURCE game-boy-test-roms
  ROM bully/bully.gb
  BOOT_ROM dmg-boot-rom
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 364
  REFERENCE bully/bully.png PALETTE ${gb_ashiepaws_palette}
  LABELS gate rung8)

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

# --- scribbltests, for the ashiepaws ROM report ---

# The five scribbltests ROMs of the report (tests/roms/reports/
# ashiepaws.toml) that have a picture, registered on 2026-12-14 so the
# report measures them: no gate names them, so they carry no label of
# their own, as gbmicrotest's (gbmicrotest.cmake). PHASE 4: the PPU, with
# LY, LYC, STAT and the palettes read and written line by line.
#
# Their author verified them on an MGB and a CGB-D (c-sp v7.0,
# scribbltests/game-boy-test-roms-howto.md), not on a DMG-B, the model the
# report shows them on: a failure would be compared with SameBoy first
# (AGENTS.md, "The DMG is a DMG-B"). All five pass, on gb-c's MGB too,
# measured from the post-boot state and with the boot ROM.
#
# From the post-boot state, judged on the last frame of the how-to's
# budget: 10 frames, 270 for statcount-auto, which runs its own input.
function(gb_scribbltests name rom reference budget)
  gb_rom_test(scribbltests-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM scribbltests/${rom}
    DETECTOR framebuffer STOP frame BUDGET_FRAMES ${budget}
    REFERENCE scribbltests/${reference}
    PALETTE ${gb_ashiepaws_palette})
endfunction()

gb_scribbltests(lycscx lycscx/lycscx.gb lycscx/lycscx-cgb-dmg.png 10)
gb_scribbltests(lycscy lycscy/lycscy.gb lycscy/lycscy-cgb-dmg.png 10)
gb_scribbltests(palettely palettely/palettely.gb
  palettely/palettely-dmg.png 10)
gb_scribbltests(scxly scxly/scxly.gb scxly/scxly-dmg.png 10)
gb_scribbltests(statcount-auto statcount/statcount-auto.gb
  statcount/statcount_auto-cgb-dmg.png 270)

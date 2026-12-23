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

# --- The CGB-D, for the ashiepaws ROM report ---

# The report shows the suite on the CGB-D too, where the scribbltests'
# author checked them; c-sp checked strikethrough and bully on a CGB-B, C
# and E (the how-tos above), so on the D they are held to the same picture.
# PHASE 15 (docs/research/phase-15.md, "Step 21: the report rows").
# From the post-boot state with the budgets above, but for bully, which
# reads the logo the boot ROM leaves: 340 frames, the CGB's boot ROM and
# the 30 of its how-to.
function(gb_ashiepaws_cgb name)
  gb_rom_test(${name}@cgb-d PHASE 15
    SOURCE game-boy-test-roms MODEL cgb-d ${ARGN}
    COLOURS replicate LABELS gate model-cgb-d)
endfunction()

gb_ashiepaws_cgb(ashiepaws-strikethrough
  ROM strikethrough/strikethrough.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 30
  REFERENCE strikethrough/strikethrough-cgb.png)
gb_ashiepaws_cgb(ashiepaws-bully
  ROM bully/bully.gb BOOT_ROM ${GB_BOOT_ROM_cgb-d}
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 340
  REFERENCE bully/bully.png)
gb_ashiepaws_cgb(scribbltests-lycscx
  ROM scribbltests/lycscx/lycscx.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 10
  REFERENCE scribbltests/lycscx/lycscx-cgb-dmg.png)
gb_ashiepaws_cgb(scribbltests-lycscy
  ROM scribbltests/lycscy/lycscy.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 10
  REFERENCE scribbltests/lycscy/lycscy-cgb-dmg.png)
gb_ashiepaws_cgb(scribbltests-palettely
  ROM scribbltests/palettely/palettely.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 10
  REFERENCE scribbltests/palettely/palettely-cgb.png)
# scxly-cgb.png is drawn in a green palette of two shades, not in a CGB's
# colours: the reference is that picture in white and black
# (references/make_references.py).
gb_ashiepaws_cgb(scribbltests-scxly
  ROM scribbltests/scxly/scxly.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 10
  REFERENCE
    "${CMAKE_CURRENT_SOURCE_DIR}/references/scribbltests-scxly-cgb.png")
gb_ashiepaws_cgb(scribbltests-statcount-auto
  ROM scribbltests/statcount/statcount-auto.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 270
  REFERENCE scribbltests/statcount/statcount_auto-cgb-dmg.png)

# The shootout runs bully on the CGB-E.
gb_rom_test(ashiepaws-bully@cgb-e PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-e
  ROM bully/bully.gb BOOT_ROM ${GB_BOOT_ROM_cgb-e}
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 340
  REFERENCE bully/bully.png COLOURS replicate
  LABELS gate model-cgb-e)

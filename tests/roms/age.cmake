# AGE test ROMs in the phase 4 held-out (docs/research/phase-4.md, D10).
#
# Verified by their author on a DMG-CPU C (DMG-CPU-08) and named after the
# revisions they pass on (c-sp v7.0, age-test-roms/game-boy-test-roms-howto.md).
# gb-c is a DMG-B, so a failure is first checked against SameBoy
# (GB_MODEL_DMG_B) before it is read as a gb-c fault (D10, "Reference
# revisions"). Each ends with LD B,B.
#
#   - m3-*: background registers changed in mode 3, judged by their
#     *-dmgC.png screenshot, the last complete frame (D3). They run from
#     the official DMG boot ROM, as bully and Mealybug do (D9): their
#     references were taken after a real boot. Budget 180 + 334 frames.
#   - The candidates phase 1 left open (docs/research/phase-1.md, open
#     questions): HALT, LY, OAM, STAT and VRAM edges for DMG, judged by
#     their Fibonacci registers. They are where gb-cycle had to patch.
#
# Budget: gb-cycle's timeout_frames for the AGE suites (data, not logic).
#
# PHASE 4, held-out: disabled until phase 4 closes (GB_RUN_HELD_OUT=ON).

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (c-sp
# v7.0, age-test-roms/game-boy-test-roms-howto.md).
set(gb_age_palette FFFFFF AAAAAA 555555 000000)

foreach(test m3-bg-bgp m3-bg-lcdc m3-bg-scx)
  gb_rom_test(age-${test} PHASE 4
    SOURCE game-boy-test-roms
    ROM age-test-roms/${test}/${test}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 514
    REFERENCE age-test-roms/${test}/${test}-dmgC.png
    PALETTE ${gb_age_palette}
    LABELS held-out)
endforeach()

foreach(rom
    halt/ei-halt-dmgC-cgbBCE
    halt/halt-m0-interrupt-dmgC-cgbBCE
    halt/halt-prefetch-dmgC-cgbBCE
    ly/ly-dmgC-cgbBC
    oam/oam-read-dmgC-cgbBC
    oam/oam-write-dmgC
    stat-interrupt/stat-int-dmgC-cgbBCE
    stat-mode/stat-mode-dmgC-cgbBC
    stat-mode-sprites/stat-mode-sprites-dmgC-cgbBCE
    stat-mode-window/stat-mode-window-dmgC
    vram/vram-read-dmgC)
  get_filename_component(name "${rom}" NAME)
  string(TOLOWER "${name}" name)
  gb_rom_test(age-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM age-test-roms/${rom}.gb
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 180
    LABELS held-out)
endforeach()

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
#
# Phase 12 (docs/research/phase-12.md, D18, D21, D24): every test also
# runs on the DMG-C, the revision its author verified it on, as a gate
# test of that phase with no EXPECT (<name>@dmg-c, cmake/GbRomTest.cmake);
# m3-bg-scx there is held-out (models.cmake). The DMG-B registrations
# below stay as they are, but for m3-bg-bgp, which passes with the first
# pixel's rule on every DMG model (D19). oam-read-dmgC-cgbBC and
# oam-write-dmgC are researched in the phase and either explained or kept
# EXPECT fail (D18).

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (c-sp
# v7.0, age-test-roms/game-boy-test-roms-howto.md).
set(gb_age_palette FFFFFF AAAAAA 555555 000000)

# Known failures of the closed phase 4 held-out run (maintainer's decision,
# 2026-12-04; docs/research/phase-4.md, "Held-out run"), registered EXPECT
# fail: green while their verdict is fail, red the day they stop failing
# (pass, timeout or hang); a different failure stays green. Both end with
# the same result in SameBoy (GB_MODEL_DMG_B).
#  - oam-write-dmgC: the DMG OAM corruption bug, phase 5
#    (docs/research/phase-5.md).
#  - oam-read-dmgC-cgbBC: passed until phase 5's read trigger (D5, fourth
#    step); its reads in mode 2 now corrupt OAM as SameBoy's DMG-B does,
#    and gb-c and SameBoy agree at every instruction to its LD B,B with
#    the same failing registers (docs/research/phase-5.md, "Fourth step").
set(gb_age_known_fail oam-write-dmgc oam-read-dmgc-cgbbc)

foreach(test m3-bg-bgp m3-bg-lcdc m3-bg-scx)
  set(expect "")
  if(test IN_LIST gb_age_known_fail)
    set(expect EXPECT fail)
  endif()
  gb_rom_test(age-${test} PHASE 4
    SOURCE game-boy-test-roms
    ROM age-test-roms/${test}/${test}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 514
    REFERENCE age-test-roms/${test}/${test}-dmgC.png
    PALETTE ${gb_age_palette}
    ${expect}
    MODELS dmg-c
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
  set(expect "")
  if(name IN_LIST gb_age_known_fail)
    set(expect EXPECT fail)
  endif()
  # The CGB models its name gives (docs/research/phase-15.md, D11;
  # cgb.cmake).
  # A CGB runs them for up to 195 frames, the speed switches' pauses
  # included: the budget of cgb.cmake's AGE ROMs, 400 (phase-15.md, step
  # 12); the DMG-C stops at LD B,B well before 180.
  set(models dmg-c)
  set(frames 180)
  if(rom MATCHES "-cgbBCE$")
    # And the CGB-D, where SameBoy's D passes all five of them (D11), and
    # the AGB, where SameBoy's does (docs/research/phase-16.md, step 3).
    list(APPEND models cgb-b cgb-c cgb-d cgb-e agb-a)
    set(frames 400)
  elseif(rom MATCHES "-cgbBC$")
    list(APPEND models cgb-b cgb-c)
    set(frames 400)
  endif()
  gb_rom_test(age-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM age-test-roms/${rom}.gb
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES ${frames}
    ${expect}
    MODELS ${models}
    LABELS held-out)
endforeach()

# The two OAM tests on the DMG-C (D18): registered apart
# (GB_ROM_MODEL_OWN, models.cmake), EXPECT fail. The core's OAM corruption
# bug is SameBoy's DMG-B on every DMG model, and SameBoy calls its
# patterns revision and instance specific. Researched in the phase and
# kept so (maintainer's decision, 2026-12-11; phase-12.md, "Step 5, the
# research of D18"): neither ROM initialises OAM, so they read the
# power-on OAM of the author's device through the bug; both pass with OAM
# at $00 and the bug's formulas unchanged.
# stat-mode-dmgC-cgbBC on the CGB-C and B: SameBoy's C and B fail it too,
# with no divergence from gb-c's trace from $0000 (tests/sameboy-compare/
# cgb.cmake): registered apart (GB_ROM_MODEL_OWN), EXPECT fail
# (docs/research/phase-15.md, "Step 17 as built" and "Step 18 as built";
# cgb.cmake's AGE list).
foreach(model cgb-c cgb-b)
  gb_rom_test(age-stat-mode-dmgc-cgbbc@${model} PHASE 15
    SOURCE game-boy-test-roms
    ROM age-test-roms/stat-mode/stat-mode-dmgC-cgbBC.gb
    MODEL ${model}
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 400
    EXPECT fail
    LABELS gate model-${model})
endforeach()

foreach(rom oam/oam-read-dmgC-cgbBC oam/oam-write-dmgC)
  get_filename_component(name "${rom}" NAME)
  string(TOLOWER "${name}" name)
  gb_rom_test(age-${name}@dmg-c PHASE 12
    SOURCE game-boy-test-roms
    ROM age-test-roms/${rom}.gb
    MODEL dmg-c
    DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 180
    EXPECT fail
    LABELS gate model-dmg-c)
endforeach()

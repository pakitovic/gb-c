# Mealybug Tearoom Tests in the phase 4 held-out (docs/research/phase-4.md,
# D10): 22 of the 24 ppu/* ROMs with a DMG reference, the list
# GBEmulatorShootout runs; the two LCDC.1 ones moved to the gate (below).
# Each changes a PPU register in the middle of mode 3 and shows where the
# change lands; none is debugged while phase 4 is developed.
#
# Each ends with LD B,B, and the screenshot is the one shown when LD B,B is
# encountered: the last complete frame (phase-4.md, D3). Budget: the
# shootout's runtime, 0.5 s, 30 frames, plus the boot ROM's 334 frames.
#
# They run from the official DMG boot ROM, as bully does (D9): the hardware
# references were taken after a real boot, and some ROMs show the logo
# tiles the boot ROM leaves at $8010 (m3_bgp_change_sprites, m3_obp0_change,
# m3_scx_low_3_bits), which the post-boot path does not draw (VRAM zero,
# D9). Maintainer's decision at the closing held-out run (2026-12-04).
#
# Reference: *_dmg_b.png where it exists (gb-c is a DMG-B), *_dmg_blob.png
# otherwise. The "DMG-blob" pictures come from the author's own emulator,
# so a failure is first checked against SameBoy (GB_MODEL_DMG_B) before it
# is read as a gb-c fault (D10, "Reference revisions").
#
# When run at closing, analyse in this order (docs/ROADMAP.md): FIFO core,
# palettes, LCDC toggles, window.
#
# PHASE 4, held-out: disabled until phase 4 closes (GB_RUN_HELD_OUT=ON).

# Reference palette of this suite (phase-4.md, D2), shades 0 to 3 (c-sp
# v7.0, mealybug-tearoom-tests/game-boy-test-roms-howto.md).
set(gb_mealybug_palette FFFFFF AAAAAA 555555 000000)

set(gb_mealybug_dmg_b m3_lcdc_bg_en_change m3_lcdc_win_en_change_multiple_wx)

# Known failures of the closed phase 4 held-out run (maintainer's decision,
# 2026-12-04; docs/research/phase-4.md, "Held-out run"). Each fails the same
# way in SameBoy (GB_MODEL_DMG_B), so it is registered EXPECT fail: green
# while its verdict is fail, red the day it stops failing (pass, timeout or
# hang). A picture that changes but still fails stays green: pinning these
# against SameBoy with sameboy-compare frames is a possible later task.
#  - Revision difference (docs/research/dmg-revisions.md): the blob
#    references, most likely a DMG-C, land the fetcher's LCDC bits and SCY
#    one clock earlier than the DMG-B gb-c and SameBoy model.
#  - m3_lcdc_win_en_change_multiple_wx left this list in phase 12: it
#    was 40 pixels off its DMG-B reference, as in SameBoy, and passes
#    since clearing LCDC.5 travels in LCDC's first step
#    (docs/research/phase-12.md, D25).
# m3_lcdc_bg_en_change left this list in phase 12: its DMG-B photograph
# shows the first pixel's rule, where gb-c leaves SameBoy
# (docs/research/phase-12.md, D19).
set(gb_mealybug_known_fail
    m3_lcdc_bg_map_change
    m3_lcdc_obj_size_change m3_lcdc_obj_size_change_scx
    m3_lcdc_tile_sel_change m3_lcdc_tile_sel_win_change
    m3_lcdc_win_map_change m3_scy_change
    )

foreach(rom
    m2_win_en_toggle
    m3_bgp_change m3_bgp_change_sprites
    m3_lcdc_bg_en_change m3_lcdc_bg_map_change
    m3_lcdc_obj_size_change m3_lcdc_obj_size_change_scx
    m3_lcdc_tile_sel_change m3_lcdc_tile_sel_win_change
    m3_lcdc_win_en_change_multiple m3_lcdc_win_en_change_multiple_wx
    m3_lcdc_win_map_change
    m3_obp0_change
    m3_scx_high_5_bits m3_scx_low_3_bits m3_scy_change
    m3_window_timing m3_window_timing_wx_0
    m3_wx_4_change m3_wx_4_change_sprites m3_wx_5_change m3_wx_6_change)
  if(rom IN_LIST gb_mealybug_dmg_b)
    set(reference ${rom}_dmg_b.png)
  else()
    set(reference ${rom}_dmg_blob.png)
  endif()
  set(expect "")
  if(rom IN_LIST gb_mealybug_known_fail)
    set(expect EXPECT fail)
  endif()
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(mealybug-ppu-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM mealybug-tearoom-tests/ppu/${rom}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 364
    REFERENCE mealybug-tearoom-tests/ppu/${reference}
    PALETTE ${gb_mealybug_palette}
    ${expect}
    LABELS held-out)
endforeach()

# m3_lcdc_obj_en_change and m3_lcdc_obj_en_change_variant left the held-out
# for the gate, rung 5 (maintainer's decision, 2026-12-04; phase-4.md,
# decision log): LCDC.1 cleared during mode 3 aborts an object fetch (D8)
# and lands one clock early during a fetch or at pixel 0 (docs/HACKS.md,
# H1). Their tiles are the logo the boot ROM leaves in VRAM, so they run
# from the official DMG boot ROM (D9) and report skipped without it. The
# budget is BullyGB's (ashiepaws.cmake): 334 frames of boot ROM plus the
# shootout's 30; LD B,B comes at frame 344.
# The variant needs H1: built without GB_HACKS it is expected to fail, as
# gb-c fails it by mechanism alone (AGENTS.md, anti-hack rule 8).
# m3_lcdc_obj_en_change needed H1's pixel 0 case, for its column 0, until
# the first pixel's rule (docs/research/phase-12.md, D19, "Step 6 as
# built"): with it the DMG-B passes it with or without the hacks.
set(gb_mealybug_h1_expect "")
if(NOT GB_HACKS)
  set(gb_mealybug_h1_expect EXPECT fail)
endif()
foreach(rom m3_lcdc_obj_en_change m3_lcdc_obj_en_change_variant)
  set(expect "")
  set(labels gate rung5)
  if(rom STREQUAL "m3_lcdc_obj_en_change_variant")
    set(expect ${gb_mealybug_h1_expect})
    list(APPEND labels needs-hack)
  endif()
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(mealybug-ppu-${name} PHASE 4
    SOURCE game-boy-test-roms
    ROM mealybug-tearoom-tests/ppu/${rom}.gb
    BOOT_ROM dmg-boot-rom
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 364
    REFERENCE mealybug-tearoom-tests/ppu/${rom}_dmg_blob.png
    PALETTE ${gb_mealybug_palette}
    ${expect}
    LABELS ${labels})
endforeach()

# --- Phase 12: the DMG-C (docs/research/phase-12.md, M5, D18, D21, D24) ---
#
# The *_dmg_blob.png pictures are read as a DMG-C's (maintainer's decision,
# 2026-12-10; docs/research/dmg-revisions.md), so all 24 ROMs with one also
# run on the DMG-C against it, with no EXPECT, as gate tests of phase 12:
# the phase's gate asks for 22 of them, the seven of the revision's
# fetcher landing (difference 2) among them. Registered apart from the
# DMG-B tests above, which keep their references and their EXPECT fail,
# since two of those are judged by another picture (*_dmg_b.png).
#
#  - Held-out (D24), which the DMG-B passes and the DMG-C's landing must
#    not move: m3_window_timing, m3_wx_5_change, m3_bgp_change_sprites and
#    m3_scx_high_5_bits.
#  - m3_lcdc_bg_en_change passes with the first pixel's rule (D19), the
#    one hardware picture that shows the DMG-C's difference 1 (LCDC.0 set
#    is not carried by the first step): with the DMG-B's OR of bit 0 it is
#    232 pixels from the picture.
#  - m3_lcdc_win_en_change_multiple_wx, researched in the phase (D18),
#    passes: LCDC.5 cleared in LCDC's first step, as on the DMG-B, and a
#    late window start that keeps its column (D25).
#  - m3_lcdc_obj_en_change_variant needs H1 on the DMG-C as on the DMG-B
#    (D11); m3_lcdc_obj_en_change passes without it on both, by the first
#    pixel's rule.
#
# The core runs the DMG-C since the phase's fifth step (D13): the seven
# ROMs of the fetcher's landing pass with it, and all 20 gate tests
# since the first pixel (D19) and the window's two mechanisms (D25).
set(gb_mealybug_dmg_c_held_out
  m3_window_timing m3_wx_5_change m3_bgp_change_sprites m3_scx_high_5_bits)
foreach(rom
    m2_win_en_toggle
    m3_bgp_change m3_bgp_change_sprites
    m3_lcdc_bg_en_change m3_lcdc_bg_map_change
    m3_lcdc_obj_en_change m3_lcdc_obj_en_change_variant
    m3_lcdc_obj_size_change m3_lcdc_obj_size_change_scx
    m3_lcdc_tile_sel_change m3_lcdc_tile_sel_win_change
    m3_lcdc_win_en_change_multiple m3_lcdc_win_en_change_multiple_wx
    m3_lcdc_win_map_change
    m3_obp0_change
    m3_scx_high_5_bits m3_scx_low_3_bits m3_scy_change
    m3_window_timing m3_window_timing_wx_0
    m3_wx_4_change m3_wx_4_change_sprites m3_wx_5_change m3_wx_6_change)
  set(labels gate)
  if(rom IN_LIST gb_mealybug_dmg_c_held_out)
    set(labels held-out)
  endif()
  set(expect "")
  if(rom STREQUAL "m3_lcdc_obj_en_change_variant")
    list(APPEND labels needs-hack)
    set(expect ${gb_mealybug_h1_expect})
  endif()
  string(REPLACE "_" "-" name "${rom}")
  gb_rom_test(mealybug-ppu-${name}@dmg-c PHASE 12
    SOURCE game-boy-test-roms
    ROM mealybug-tearoom-tests/ppu/${rom}.gb
    MODEL dmg-c BOOT_ROM dmg-boot-rom
    DETECTOR framebuffer STOP ld-b-b BUDGET_FRAMES 364
    REFERENCE mealybug-tearoom-tests/ppu/${rom}_dmg_blob.png
    PALETTE ${gb_mealybug_palette}
    ${expect}
    LABELS ${labels} model-dmg-c)
endforeach()

# mbc/mbc3_rtc, in the phase 7 held-out (docs/ROADMAP.md, phase 7;
# docs/research/phase-7.md, D17): the MBC3 real-time clock, judged by
# Mooneye's registers at LD B,B (c-sp v7.0,
# mealybug-tearoom-tests/game-boy-test-roms-howto.md). SameBoy ea667ad7
# (GB_MODEL_DMG_B, RTC on emulated clocks) passes it 1,160 frames after
# $0100; the budget is about twice that.
#
# PHASE 7, held-out: disabled until phase 7 closes (GB_RUN_HELD_OUT=ON).
gb_rom_test(mealybug-mbc-mbc3-rtc PHASE 7
  SOURCE game-boy-test-roms
  ROM mealybug-tearoom-tests/mbc/mbc3_rtc.gb
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 2400
  LABELS held-out)

# On the CGB-C, the model of its other report row. PHASE 15
# (docs/research/phase-15.md, "Step 21: the report rows").
gb_rom_test(mealybug-mbc-mbc3-rtc@cgb-c PHASE 15
  SOURCE game-boy-test-roms MODEL cgb-c
  ROM mealybug-tearoom-tests/mbc/mbc3_rtc.gb
  DETECTOR mooneye-registers STOP ld-b-b BUDGET_FRAMES 2400
  LABELS gate model-cgb-c)

# vulcandth's vibe-gb-tests, for the vibe-gb-tests ROM report
# (tests/roms/reports/vibe-gb-tests.toml; maintainer's decision,
# 2026-12-30): ten ROMs on what an object sees of an OAM DMA, and one on
# the comparator of WX. No gate names them.
#
# Their author ran each on a CGB-B, a CGB-C, a CGB-D and a Game Boy
# Advance whose chip which.gb puts in the group "AGB 0/A/A E" (their
# README), so each is registered on the three CGBs and on the AGB-A. No
# CGB-E was measured, so it has no test. A ROM prints PASS or FAIL for
# what it can read back, and the picture shows the rest, so the picture
# judges both. The pictures are the author's reconstructions, drawn with
# the ROM's own font from readings and photographs of the consoles, not
# captures (docs/research/vibe-gb-tests.md, "The evidence").
#
# Every ROM waits for a button to show its other pages: BUS, MAP and TAG
# have a second one, and WX four. The presses start at frame 460, where the
# longest ROM, HBLANK, has long finished (about 400), three frames down
# and three up, and the last whole frame is judged four frames after them.
#
# EXPECT fail marks what gb-c draws unlike the consoles. On the CGB-C and
# the AGB-A it draws what SameBoy does, pixel by pixel and page by page
# (tests/sameboy-compare/vibe-gb-tests.cmake), which holds what the failing
# picture is. Each failure's mechanism, and why the core is not changed
# here, is in docs/research/vibe-gb-tests.md.

# <name> <ROM> <picture> <presses, joined by commas> <models failing it:
# cgb, agb, both or none>. @ is the picture's console, cgb or gba.
set(gb_vibe_dma oam_dma_)
set(gb_vibe_fetch ${gb_vibe_dma}obj_tile_fetch/reference/verify)
set(gb_vibe_wx window_wx_trigger_timing)
set(gb_vibe_tests
  "sprite-fetch-hblank|${gb_vibe_dma}sprite_fetch_hblank_verify-v3|${gb_vibe_dma}sprite_fetch_hblank/reference/verify-pass-@||both"
  "frame-start|${gb_vibe_dma}frame_start_and_obj_fetch_pixels_verify-v1|${gb_vibe_dma}frame_start_and_obj_fetch_pixels/reference/verify-pass-@||both"
  "release-sprite-selection|${gb_vibe_dma}release_sprite_selection_verify-v1|${gb_vibe_dma}release_sprite_selection/reference/verify-pass||both"
  "top-edge-sprite-pixels|${gb_vibe_dma}top_edge_sprite_pixels_verify-v1|${gb_vibe_dma}top_edge_sprite_pixels/reference/verify-pass||both"
  "scan-resume|${gb_vibe_dma}scan_resume_verify-v1|${gb_vibe_dma}scan_resume/reference/verify-scan||both"
  "vblank-obj-latch|${gb_vibe_dma}vblank_obj_latch_verify-v1|${gb_vibe_dma}vblank_obj_latch/reference/verify-hold||none"
  "obj-word-update|${gb_vibe_dma}obj_word_update_verify-v1|${gb_vibe_dma}obj_word_update/reference/verify-lane-@||cgb"
  "obj-tile-fetch-a|${gb_vibe_dma}obj_tile_fetch_verify-v1|${gb_vibe_fetch}-@-a||both"
  "obj-tile-fetch-b|${gb_vibe_dma}obj_tile_fetch_verify-v1|${gb_vibe_fetch}-@-b|right|cgb"
  "obj-tile-source-a|${gb_vibe_dma}obj_tile_source_verify-v1|${gb_vibe_fetch}-map-@-a||cgb"
  "obj-tile-source-b|${gb_vibe_dma}obj_tile_source_verify-v1|${gb_vibe_fetch}-map-@-b|right|none"
  "obj-fetch-latch-a|${gb_vibe_dma}obj_fetch_latch_verify-v1|${gb_vibe_fetch}-tag-@-a||cgb"
  "obj-fetch-latch-b|${gb_vibe_dma}obj_fetch_latch_verify-v1|${gb_vibe_fetch}-tag-@-b|right|cgb"
  "window-wx-00|${gb_vibe_wx}_verify-v1|${gb_vibe_wx}/reference/verify-wx00||none"
  "window-wx-01|${gb_vibe_wx}_verify-v1|${gb_vibe_wx}/reference/verify-wx01|right|none"
  "window-wx-02|${gb_vibe_wx}_verify-v1|${gb_vibe_wx}/reference/verify-wx02|right,right|none"
  "window-wx-edge|${gb_vibe_wx}_verify-v1|${gb_vibe_wx}/reference/verify-edge|right,right,down|both")

foreach(entry IN LISTS gb_vibe_tests)
  string(REGEX MATCH "^([^|]*)\\|([^|]*)\\|([^|]*)\\|([^|]*)\\|(.*)$"
    entry "${entry}")
  set(name "${CMAKE_MATCH_1}")
  set(rom "${CMAKE_MATCH_2}-cgbBCD-agb.gbc")
  set(picture "${CMAKE_MATCH_3}")
  set(failing "${CMAKE_MATCH_5}")
  string(REPLACE "," ";" keys "${CMAKE_MATCH_4}")

  set(frame 460)
  set(inputs "")
  foreach(key IN LISTS keys)
    math(EXPR press "${frame} * 70224")
    math(EXPR release "(${frame} + 3) * 70224")
    list(APPEND inputs ${press}:${key}:press ${release}:${key}:release)
    math(EXPR frame "${frame} + 6")
  endforeach()
  math(EXPR budget "${frame} + 4")
  if(NOT inputs STREQUAL "")
    list(PREPEND inputs INPUTS)
  endif()

  foreach(model cgb-b cgb-c cgb-d agb-a)
    if(model STREQUAL "agb-a")
      set(phase 16)
      set(family agb)
      string(REPLACE "@" "gba" reference "${picture}.png")
    else()
      set(phase 15)
      set(family cgb)
      string(REPLACE "@" "cgb" reference "${picture}.png")
    endif()
    set(expect "")
    if(failing STREQUAL "both" OR failing STREQUAL family)
      set(expect EXPECT fail)
    endif()
    gb_rom_test(vibe-gb-tests-${name}@${model} PHASE ${phase}
      SOURCE vibe-gb-tests MODEL ${model}
      ROM ${rom}
      DETECTOR framebuffer STOP frame BUDGET_FRAMES ${budget}
      REFERENCE ${reference} REFERENCE_SOURCE vibe-gb-tests-pictures
      COLOURS replicate
      ${inputs}
      ${expect}
      LABELS model-${model})
  endforeach()
endforeach()

# vibe-gb-tests against SameBoy's CGB-B, CGB-C, CGB-D and AGB-A, from
# power-on with their boot ROM: the ten ROMs that fail a page on some model
# (tests/roms/vibe-gb-tests.cmake). gb-c draws what SameBoy does on every
# page, so this holds what their failing pictures are, which EXPECT fail
# does not. The eleventh, vblank-obj-latch, passes on gb-c and not on
# SameBoy, which draws its first line without the object kept from the
# frame before (docs/research/vibe-gb-tests.md, "Against SameBoy").
#
# The presses are the test list's, counted from the $0100 handoff, and 680
# frames from power-on hold the boot ROM's 190 and the last page.
gb_rom_source_status(vibe-gb-tests gb_sc_vibe_dir gb_sc_vibe_status)
foreach(entry
    "oam_dma_sprite_fetch_hblank_verify-v3|"
    "oam_dma_frame_start_and_obj_fetch_pixels_verify-v1|"
    "oam_dma_release_sprite_selection_verify-v1|"
    "oam_dma_top_edge_sprite_pixels_verify-v1|"
    "oam_dma_scan_resume_verify-v1|"
    "oam_dma_obj_word_update_verify-v1|"
    "oam_dma_obj_tile_fetch_verify-v1|right"
    "oam_dma_obj_tile_source_verify-v1|right"
    "oam_dma_obj_fetch_latch_verify-v1|right"
    "window_wx_trigger_timing_verify-v1|right,right,down")
  string(REGEX MATCH "^([^|]*)\\|(.*)$" entry "${entry}")
  set(rom "${CMAKE_MATCH_1}")
  string(REPLACE "," ";" keys "${CMAKE_MATCH_2}")
  string(REGEX REPLACE "_verify-v[0-9]+$" "" name "${rom}")
  set(frame 460)
  set(inputs "")
  foreach(key IN LISTS keys)
    math(EXPR press "${frame} * 70224")
    math(EXPR release "(${frame} + 3) * 70224")
    list(APPEND inputs --input ${press}:${key}:press
      --input ${release}:${key}:release)
    math(EXPR frame "${frame} + 6")
  endforeach()
  set(run sameboy-compare frames
    --rom "${gb_sc_vibe_dir}/${rom}-cgbBCD-agb.gbc" --frames 680 ${inputs})
  foreach(model b c d)
    gb_sc_cgb_test(cgb-${model} sameboy_frames_vibe_${name}
      "^no difference in 680 frames" ${run} ${gb_sc_cgb${model}_args})
  endforeach()
  gb_sc_agb_test(sameboy_frames_vibe_${name}
    "^no difference in 680 frames" ${run} ${gb_sc_agb_args})
endforeach()

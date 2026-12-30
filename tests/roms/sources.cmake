# Test ROM archives, one SHA-256 each ("D3 refined for gate criterion 2").
#
# c-sp/game-boy-test-roms v7.0: an immutable release asset holding every
# suite the phase 3 to 10 gates and held-outs name (Blargg, Mooneye,
# SameSuite, dmg-acid2, Mealybug, AGE, bully, strikethrough, gbmicrotest,
# little-things-gb, rtc3test, Gambatte), and the suites a ROM report alone
# names (scribbltests, turtle-tests).
# Only PATHS are unpacked, into GB_ROM_DIR/game-boy-test-roms; the lists
# name paths inside it. A phase that needs another suite adds its folder
# here.

gb_rom_source(game-boy-test-roms
  URL https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip
  SHA256 b9a9d7a1075aa35a3d07c07c34974048672d8520dca9e07a50178f5860c3832c
  PATHS blargg gbmicrotest mooneye-test-suite
        dmg-acid2 cgb-acid2 cgb-acid-hell bully strikethrough
        mealybug-tearoom-tests age-test-roms same-suite
        mooneye-test-suite-wilbertpol little-things-gb rtc3test
        gambatte mbc3-tester
        scribbltests turtle-tests)

# gbdev/GBEmulatorShootout at a pinned commit, file by file: it publishes
# no release archive, and a GitHub-generated tarball is not promised to keep
# its bytes (docs/research/phase-4.md, D5). One SHA-256 per file, checked
# against this commit. Only the files a test uses are fetched: daid's
# ppu_scanline_bgp (phase 4), with the hashes gb-cycle's source data pins,
# its stop_instr with the shootout's DMG picture (shootout.cmake),
# and CasualPokePlayer's three MBC3 ROMs and pictures (phase 7,
# docs/research/phase-7.md, D17). daid's other two DMG pictures, hardware
# variants that are never accepted (shootout.cmake), are
#   ppu_scanline_bgp_0.dmg.png 146595658062ef1e2fc19b46b665a997d0e6d44cab9bdade31232f5c997918e8
#   ppu_scanline_bgp_2.dmg.png 2400f19f5a82d1c28726cdbb9793f86f01cadb1bbc5ef624e37e69de272241cc

gb_rom_source(gbemu-shootout
  URL https://raw.githubusercontent.com/gbdev/GBEmulatorShootout/e7e6d80768bfea8139bfe1fb51e53acb508ab27a/testroms
  FILES
    daid/ppu_scanline_bgp.gb
      3a32e875d4cdc1defd28a601a64a9a3f1f7965a6679a8f16af45781520b57379
    daid/ppu_scanline_bgp_1.dmg.png
      a07067f06285f94180a246b04208223a01040014b750996de1bbed3eaf56b572
    daid/stop_instr.gb
      7807e380ce4531f4f9425427b47d7216a92ef2283ab706ea4a33eb84f589ac42
    daid/stop_instr.dmg.png
      4a17cdbaa7d108eab02da64e95bb08b350f32b290819319af9d6c611b66bb1b0
    daid/ppu_scanline_bgp.gbc.png
      49e0438aca7c762b8392db65ee77a59e55155925624461a161e9530a982fb25b
    daid/stop_instr.gbc.png
      dde322b8d635522880d31e8a336c3f6d2308e0b943456bf13279faab89502614
    daid/stop_instr_gbc_mode3.gb
      a16550bc85a2f5f8462694094e49cfd087780d731a4148e9056adfa3fbda7cff
    daid/stop_instr_gbc_mode3.png
      63bab5e13e22dadaa1257de56a02e5dc0a51f5cb7239cb83133d3daa5aeea37d
    daid/speed_switch_timing_div.gbc
      7569d79d9bf2918f8f5a930f01643358a87f58a5fb0dfd33ee82d5b4badc5e94
    daid/speed_switch_timing_div.png
      acb8bd2ccb3e0c720946d6c2365eb58116e627cceea74dd02c06408859253184
    daid/speed_switch_timing_ly.gbc
      acbe324c11b5e168d34c546cb9f3e641f3e85faffac3108fa0a933f6e6b95fb2
    daid/speed_switch_timing_ly.png
      a64252ec9e245773ffc8dc1dab3712fe3be11fd5a5081cc722dab61461165dc0
    daid/speed_switch_timing_stat.gbc
      21e088c4d4c110ef76912a2c4fd05293ac8cbf22740b35f2e362ee7b5450c1be
    daid/speed_switch_timing_stat.png
      9bc6fd0feef711611423f047ce8d3d0bceb9894ec96de6ac5b96938ad6691b3c
    cpp/latch-rtc-test.gb
      2df0db7b8cc5719a208bd59a2a0e3096cc278fe8614c0ee986b587e7803bffa5
    cpp/latch-rtc-test.png
      268f295d7f530e4f3c725e0d6d8fac53dbafd696659faffe40b8694658e96193
    cpp/ramg-mbc3-test.gb
      638dc9e3bcfdcae6dbed6481b37b066f911494c0937835b79403dd2d0d349ced
    cpp/ramg-mbc3-test.png
      0108c6759326505814b3f9555231e25ff6c636c54025c27837845028c1d5c290
    cpp/rtc-invalid-banks-test.gb
      353c72be3227f6dcd85939b54efcf31b745c20beb821a1d370eb8a7797f47bd1
    cpp/rtc-invalid-banks-test.png
      e7a4df7816a7eb7c1c7328e4f58a88f0a6611104d2ac2590c03826021a558e60
    cpp/sgb-ext-test.gb
      ae4084d4888cab6bb452f93b3c27964073e7c3dabea201cfab3ce9a8a985510e
    cpp/sgb-ext-test.png
      25eed4bc01dd787924147a5fbb409b1f74ece488465ba9a0326c075a65f57575)

# docboy's oam_bug ROMs (phase 5 held-out) are fetched file by file the same
# way; their 262 pins live beside their tests, in docboy.cmake.

# nitro2k01's test ROMs (tests/roms/nitro2k01.cmake), each from the release
# its report list names, with the SHA-256 gb-cycle's source data pins,
# checked against the downloaded files. No release holds a reference
# picture (docs/research/phase-15.md, topic 17).
#
# little-things-gb: the pictures are the ones the READMEs show, fetched
# file by file from the repository at a pinned commit; gb-cycle's
# fixtures, made by hand from them, are not used for these two ROMs. The
# two releases are assets of one repository, and ce015ca is the commit of
# both tags.

gb_rom_source(nitro2k01-little-things-gb
  URL https://github.com/nitro2k01/little-things-gb/releases/download
  FILES
    Win-desync-v1.0/windesync-validate.gb
      b4340d89fa49af87484484bc7869afc5f19e2d3cfecc95199670fcd62b88c501
    Double-halt-cancel-v1.0/double-halt-cancel.gb
      a223bafbd93c0e89a36ecb99683953d1ca31403f0abcfe0376afb8fd7c7da0c3
    Double-halt-cancel-v1.0/double-halt-cancel-gbconly.gb
      d06dd30b525a7e251e2f6d748441b35237c3f37848fb02f5113fdee40afa65d9)

gb_rom_source(nitro2k01-little-things-gb-pictures
  URL https://raw.githubusercontent.com/nitro2k01/little-things-gb/ce015ca2949b4db2babd03fe387b8b1999a8f60a
  FILES
    windesync-validate/images/windesync-reference-sgb.png
      af7cf7cf30c185f6a93c792e12e5bf658010d97d3354752ab028e000d01b1d07
    double-halt-cancel/images/bgb-dmg.png
      f1aa9ec57573feff3caff972e78adbbc09780fb4e27315313f4b386a47abb247
    double-halt-cancel/images/bgb-gbc.png
      a2f310c10ff95cde06148b68feb439638ffb4d42763933b1e0b77a4402eed903)

# whichboot.gb v1.1, the release gb-cycle's report runs (the hashes of its
# source data, checked against the download); the ROM is the only file in
# the archive. The author publishes no reference picture of v1.1: the
# README's show v1.0. So its references are gb-cycle's fixtures, fetched
# from its repository at a pinned commit: the one use of them AGENTS.md
# allows ("Oracles and their role"; maintainer's decision, 2026-12-14;
# tests/roms/nitro2k01.cmake).

gb_rom_source(nitro2k01-whichboot
  URL https://github.com/nitro2k01/whichboot.gb/releases/download/v1.1/whichboot-v1_1.zip
  SHA256 c2d1d064ce8871c476043f486be51f478650709943dbfab5052c77b34ce48569
  PATHS whichboot.gb)

gb_rom_source(gb-cycle-whichboot-fixtures
  URL https://raw.githubusercontent.com/pakitovic/gb-cycle/fca4fb1f35d734df0f575cc037351566a21c6211/crates/gb-test-runner/data/nitro2k01/fixtures
  FILES
    whichboot-dmg0.png
      303510a96694cf494155c3b5922dba6ba25ce318d9694c94d161ec8e1fc31dbb
    whichboot-dmg.png
      0704c3ceae51eb6eeb939dbc3feb32efb937e0fe1c45c6f569b55b92b9eb4d06
    whichboot-mgb.png
      0431d7fd21549f44e4ff8c26590ab421b3ddf3e6ba9d98fc6089804f5246828e
    whichboot-sgb.png
      0f0a1b2253acc39f7e7919e7cfaa533ea1505ac5b65d13e6909e3e8313e0573f
    whichboot-sgb2.png
      f4d7b8f4c467b58f8872b11688a5bdde6f6d9cc4773c52fab990a9c1813dfccc
    whichboot-cgb0.png
      110a60903f5801eb619562597ec778ab085a08cc5a7c26a61083af006b9c8454)

# vulcandth/vibe-gb-tests at 8610656 (MIT): eleven PPU ROMs its author
# checked on a CGB-B, a CGB-C, a CGB-D and a Game Boy Advance, for the
# vibe-gb-tests ROM report (tests/roms/vibe-gb-tests.cmake). Its release
# v1.0.0 holds four of them and the other seven are only CI artifacts,
# which expire, so the ROMs come from the copy their author keeps in
# vibeEmu (vulcandth/vibeEmu at 6034ccd). All eleven were rebuilt from the
# source above with RGBDS 1.0.4 and give the same bytes. The pictures come
# from vibe-gb-tests itself.
gb_rom_source(vibe-gb-tests
  URL https://raw.githubusercontent.com/vulcandth/vibeEmu/6034ccdc8f0bf266da96679d4d98e4ab27877fee/crates/vibe-emu-core/tests/reference_data
  FILES
    oam_dma_frame_start_and_obj_fetch_pixels_verify-v1-cgbBCD-agb.gbc
      2d43ca86fdcdaf6853b0423a3de33716f963da00f0fff0004653c5336d4990ce
    oam_dma_obj_fetch_latch_verify-v1-cgbBCD-agb.gbc
      eaaf650f63abce5e93ff1195b14c2e68bcd6ac303fd849776db2fa109acd09bb
    oam_dma_obj_tile_fetch_verify-v1-cgbBCD-agb.gbc
      f02e340903dc25ec9a8de63f65de1a5ce0ee0aea863fa729eda4f8137f373029
    oam_dma_obj_tile_source_verify-v1-cgbBCD-agb.gbc
      60d14d26df0090efdaa68a346c23a1b079762b485fa5d04a28d5d41dd102badc
    oam_dma_obj_word_update_verify-v1-cgbBCD-agb.gbc
      3c8f97b5bfbf16a8116c3cf1488e72969c5c94be8791832086fdb517a0dd0d97
    oam_dma_release_sprite_selection_verify-v1-cgbBCD-agb.gbc
      721b590e696aed2878db395556c3643af096a2a685c23a07e2a43d6982a91d6b
    oam_dma_scan_resume_verify-v1-cgbBCD-agb.gbc
      23b8b76ab90226650c0ebe202b06a2bc02d63d915fb00a7782782aa533d21dee
    oam_dma_sprite_fetch_hblank_verify-v3-cgbBCD-agb.gbc
      e8ea218d2297facccd37f79b6eb6c3f7055a9445a2dfd98ee44bd113ece91456
    oam_dma_top_edge_sprite_pixels_verify-v1-cgbBCD-agb.gbc
      e19b883d9a982404f4ae876c55e90c3e89ef22be64d335fac50dcd08d2d65b3a
    oam_dma_vblank_obj_latch_verify-v1-cgbBCD-agb.gbc
      de4ab81e9ceed20b1879b7b9c15f6987cb01df9a2736d39a921e07eb1d0428de
    window_wx_trigger_timing_verify-v1-cgbBCD-agb.gbc
      7b6e7d557ba8b8ef5c8c63a777289800c6f400003908d62c6ca7264fd623f475)

gb_rom_source(vibe-gb-tests-pictures
  URL https://raw.githubusercontent.com/vulcandth/vibe-gb-tests/8610656e85b30c7804439f1f8550fa0fb17811cb/tests/ppu
  FILES
    oam_dma_frame_start_and_obj_fetch_pixels/reference/verify-pass-cgb.png
      a80523eee6b5b5f8a98b0cd60dc6ffded0d17107fe1ed1fc759b1f28ea02fbb3
    oam_dma_frame_start_and_obj_fetch_pixels/reference/verify-pass-gba.png
      53d8ec91dec2bbb021be12a14c38c7a000dda9473d4f1fe850ea501f80adaf44
    oam_dma_obj_tile_fetch/reference/verify-cgb-a.png
      a14847ef61dfd8dcc3ff22e528f8c90aef37cfac023d7b763e82830f7c0e344c
    oam_dma_obj_tile_fetch/reference/verify-cgb-b.png
      2e18b978799317f69664d727665bd32b5b5df4521ddfdbc766bdad900b2343e9
    oam_dma_obj_tile_fetch/reference/verify-gba-a.png
      a4f2df3be6001ceae1755338403be5c2a512f42b1c060619bcd40fa269324303
    oam_dma_obj_tile_fetch/reference/verify-gba-b.png
      f3a3d18a59b2bb781edca07d83a55e44b330b298bffe87ce4d2e6122b216d52a
    oam_dma_obj_tile_fetch/reference/verify-map-cgb-a.png
      f4dd02874a1d23b59456608caa1e2b64aa07bdfe7f0e2138b0108b267b5e0fc5
    oam_dma_obj_tile_fetch/reference/verify-map-cgb-b.png
      ce725f14075039a6e39c269008bafd9aef219985829e3eb664b4941f9d16e1a5
    oam_dma_obj_tile_fetch/reference/verify-map-gba-a.png
      5f49b22622d747bffa59e280c91a1072721861518585e574e6894570168ba11c
    oam_dma_obj_tile_fetch/reference/verify-map-gba-b.png
      ce725f14075039a6e39c269008bafd9aef219985829e3eb664b4941f9d16e1a5
    oam_dma_obj_tile_fetch/reference/verify-tag-cgb-a.png
      e78b2c051a80b97aeaac956616a9a6b1af60f00dedcd56e29c01392f5ed6c454
    oam_dma_obj_tile_fetch/reference/verify-tag-cgb-b.png
      a096d1b3d971424d2930bff230046e7022ce213e445f2e56c4ef4880c780d307
    oam_dma_obj_tile_fetch/reference/verify-tag-gba-a.png
      2c724484b1febdd477b5a6e58317fc494079c7364046c32197e659f0662820c8
    oam_dma_obj_tile_fetch/reference/verify-tag-gba-b.png
      e3c8b2303f34164398348223cb48d41581903281a5faaef11aae3de80908f51c
    oam_dma_obj_word_update/reference/verify-lane-cgb.png
      634c286741a5a7c0e62fdf251c0f8bb78b7187e4128238b26405e0323270bfe7
    oam_dma_obj_word_update/reference/verify-lane-gba.png
      08dba8bd7145e5c9db0f0e9e480bf2005d03501f0174a983137b6ee417c7bd87
    oam_dma_release_sprite_selection/reference/verify-pass.png
      7a0dd2a17dcb7336d00c8f4f4ad500a18753e95078cf483c170fe5357f4dc104
    oam_dma_scan_resume/reference/verify-scan.png
      9c26a5915afe9557b6fe49d5bc740635e585868e2a83e451f145788a14ec0ca2
    oam_dma_sprite_fetch_hblank/reference/verify-pass-cgb.png
      e1b19f469bfef1c27620fe15b1dad80e094c4dfa0a5e813be2d3e9490b33c400
    oam_dma_sprite_fetch_hblank/reference/verify-pass-gba.png
      3766707d6842c08e8f6d9bb822877b6da347b3361cca3c9619f8aa1680b9ba5e
    oam_dma_top_edge_sprite_pixels/reference/verify-pass.png
      3b1e6317d47215d6c09b9bcf1a96343102aa1e57710e2fce9c439cbec99813af
    oam_dma_vblank_obj_latch/reference/verify-hold.png
      4bd0581a0228952c819296dccc050effdfce5b335ed6d5dd5a93e045c8df779d
    window_wx_trigger_timing/reference/verify-wx00.png
      4d9b1b441e2c8260d37171c1394820ca56b5051e577eb4025cd1ba15d05087c0
    window_wx_trigger_timing/reference/verify-wx01.png
      f574309680826a5cba99976c4feb6b6447c0a930f9ab32ebe5fb9bb40c4bf323
    window_wx_trigger_timing/reference/verify-wx02.png
      0a7277e3e241db8126be1f2bbf2b35f846a4e46bc75d053401c15ed1c0d76cae
    window_wx_trigger_timing/reference/verify-edge.png
      622dfc1e0de9135d0590b9057e60836f285a97d58622f7c42d7fc24e595c4bf2)

# MagenTests 0.5.0 (alloncm/MagenTests, tag 0.5.0 at 3f9c090): its ROMs
# are assets of the release, with the hashes gb-cycle's source data pins
# (crates/gb-test-runner/data/magen/sources.report.toml), checked against
# the download. The release holds no picture (docs/research/phase-15.md,
# "Evidence: reference pictures that live only in a README"). Each ROM is
# fetched with the step of its mechanism (maintainer's decision,
# 2026-12-15), and the six with no step of their own at the closing
# (tests/roms/magen.cmake).

gb_rom_source(magentests
  URL https://github.com/alloncm/MagenTests/releases/download/0.5.0
  FILES
    bg_oam_priority.gbc
      1b2132b354370b1eff22d867da67d8f59eb94872fdad00c277203d8d8b67b84c
    mbc_oob_sram_mbc1.gbc
      83f1fc44cc26581163b58fe3df426f119dd5813c2e94a187ee0909d6ace1a8bb
    mbc_oob_sram_mbc3.gbc
      03e13fa796a9e06fa90f9b396b728c1de9f6e7351aa47a038e33c11d3a8df7dd
    mbc_oob_sram_mbc5.gbc
      e99f526386f72a8992a72137d0bd9a431b380807b551747bb3baa03421d6f54b
    oam_internal_priority.gbc
      f54fb6366b3ea8597d07917729aeb358d961ae6ece7cecd003fe9c45dcb97fe7
    ppu_disabled_state.gbc
      4808fe834ea6a6344d74f007a45628c405aca5acd13d6c25f76d02f442f1eea6
    hblank_vram_dma.gbc
      e8124ce687d37a2402e20af92af1299610bfbda0871d605084c0bba2bf57135c
    key0_lock_after_boot.gbc
      5f71946a80bb4d52b3e9c88cd8634beac6a490ff78c74c3a28f956b24c0c542c)

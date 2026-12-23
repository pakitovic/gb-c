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

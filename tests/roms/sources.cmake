# Test ROM archives, one SHA-256 each ("D3 refined for gate criterion 2").
#
# c-sp/game-boy-test-roms v7.0: an immutable release asset holding every
# suite the phase 3 to 6 gates name (Blargg, Mooneye, SameSuite,
# dmg-acid2, Mealybug, AGE, bully, strikethrough, gbmicrotest,
# little-things-gb). Only PATHS are unpacked,
# into GB_ROM_DIR/game-boy-test-roms; the lists name paths inside it. A phase
# that needs another suite adds its folder here.

gb_rom_source(game-boy-test-roms
  URL https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip
  SHA256 b9a9d7a1075aa35a3d07c07c34974048672d8520dca9e07a50178f5860c3832c
  PATHS blargg gbmicrotest mooneye-test-suite
        dmg-acid2 bully strikethrough
        mealybug-tearoom-tests age-test-roms same-suite
        mooneye-test-suite-wilbertpol little-things-gb)

# gbdev/GBEmulatorShootout at a pinned commit, file by file: it publishes
# no release archive, and a GitHub-generated tarball is not promised to keep
# its bytes (docs/research/phase-4.md, D5). One SHA-256 per file, the ones
# gb-cycle's source data pins, checked against this commit. Only the files
# a test uses are fetched; daid's other two DMG pictures, hardware variants
# that are never accepted (shootout.cmake), are
#   ppu_scanline_bgp_0.dmg.png 146595658062ef1e2fc19b46b665a997d0e6d44cab9bdade31232f5c997918e8
#   ppu_scanline_bgp_2.dmg.png 2400f19f5a82d1c28726cdbb9793f86f01cadb1bbc5ef624e37e69de272241cc

gb_rom_source(gbemu-shootout
  URL https://raw.githubusercontent.com/gbdev/GBEmulatorShootout/e7e6d80768bfea8139bfe1fb51e53acb508ab27a/testroms
  FILES
    daid/ppu_scanline_bgp.gb
      3a32e875d4cdc1defd28a601a64a9a3f1f7965a6679a8f16af45781520b57379
    daid/ppu_scanline_bgp_1.dmg.png
      a07067f06285f94180a246b04208223a01040014b750996de1bbed3eaf56b572)

# docboy's oam_bug ROMs (phase 5 held-out) are fetched file by file the same
# way; their 262 pins live beside their tests, in docboy.cmake.

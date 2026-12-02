# Test ROM archives, one SHA-256 each ("D3 refined for gate criterion 2").
#
# c-sp/game-boy-test-roms v7.0: an immutable release asset holding every
# suite the phase 3, 4 and 4b gates name (Blargg, Mooneye, SameSuite,
# dmg-acid2, Mealybug, AGE, bully, strikethrough). Only PATHS are unpacked,
# into GB_ROM_DIR/game-boy-test-roms; the lists name paths inside it. A phase
# that needs another suite adds its folder here.

gb_rom_source(game-boy-test-roms
  URL https://github.com/c-sp/game-boy-test-roms/releases/download/v7.0/game-boy-test-roms-v7.0.zip
  SHA256 b9a9d7a1075aa35a3d07c07c34974048672d8520dca9e07a50178f5860c3832c
  PATHS blargg gbmicrotest mooneye-test-suite)

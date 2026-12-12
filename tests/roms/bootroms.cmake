# Official boot ROMs: downloaded, never committed (AGENTS.md, rule 10).
#
# From the gbdev directory GBEmulatorShootout also downloads them from,
# with the Internet Archive snapshot gb-cycle pins as a fallback mirror.
# Both must serve the same bytes: a wrong file from the first is fatal and
# never falls through to the second ("D3 refined for gate criterion 2").
# Where both are unreachable the boot ROM is reported missing, and the
# tests that need it report skipped.
#
# Phase 1 listed dmg_boot.bin only. Phase 12 adds the DMG-0's and the MGB's
# (docs/research/phase-12.md, M2, D21), phase 13 the SGB's and the SGB2's
# (docs/research/phase-13.md, M2, D5); cgb comes with its phase.
# The DMG-A, DMG-B and DMG-C share dmg_boot.bin, and the SGB on an NTSC
# Super NES and on a PAL one share sgb_boot.bin.

gb_rom_source(dmg-boot-rom FILE dmg_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/dmg_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/dmg_boot.bin
  SHA256 cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7)

gb_rom_source(dmg0-boot-rom FILE dmg0_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/dmg0_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/dmg0_boot.bin
  SHA256 26e71cf01e301e5dc40e987cd2ecbf6d0276245890ac829db2a25323da86818e)

gb_rom_source(mgb-boot-rom FILE mgb_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/mgb_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/mgb_boot.bin
  SHA256 a8cb5f4f1f16f2573ed2ecd8daedb9c5d1dd2c30a481f9b179b5d725d95eafe2)

gb_rom_source(sgb-boot-rom FILE sgb_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/sgb_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/sgb_boot.bin
  SHA256 0e4ddff32fc9d1eeaae812a157dd246459b00c9e14f2f61751f661f32361e360)

gb_rom_source(sgb2-boot-rom FILE sgb2_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/sgb2_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/sgb2_boot.bin
  SHA256 fd243c4fb27008986316ce3df29e9cfbcdc0cd52704970555a8bb76edbec3988)

# Each model's boot ROM source: what a test's BOOT_ROM becomes on a model
# of its MODELS (cmake/GbRomTest.cmake).
set(GB_BOOT_ROM_dmg-0 dmg0-boot-rom)
set(GB_BOOT_ROM_dmg-b dmg-boot-rom)
set(GB_BOOT_ROM_dmg-c dmg-boot-rom)
set(GB_BOOT_ROM_mgb mgb-boot-rom)
set(GB_BOOT_ROM_sgb sgb-boot-rom)
set(GB_BOOT_ROM_sgb-pal sgb-boot-rom)
set(GB_BOOT_ROM_sgb2 sgb2-boot-rom)

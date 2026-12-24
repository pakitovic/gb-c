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
# (docs/research/phase-13.md, M2, D5), phase 15 the CGB's three
# (docs/research/phase-15.md, D9, "Evidence: the boot ROMs"): cgb0_boot.bin
# for the CGB-0, cgb_boot.bin for the CGB-A to D, and cgbE_boot.bin,
# which differs from it in two bytes, for the CGB-E. They are 2,304 bytes
# each. Phase 16 adds the AGB's two (docs/research/phase-16.md, M1, D2):
# cgb_agb_boot.bin for the AGB-A, and cgb_agb0_boot.bin, the AGB-0's, 2
# bytes apart from it, which runs on the same model.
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

gb_rom_source(cgb0-boot-rom FILE cgb0_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/cgb0_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/cgb0_boot.bin
  SHA256 3a307a41689bee99a9a32ea021bf45136906c86b2e4f06c806738398e4f92e45)

gb_rom_source(cgb-boot-rom FILE cgb_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/cgb_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/cgb_boot.bin
  SHA256 b4f2e416a35eef52cba161b159c7c8523a92594facb924b3ede0d722867c50c7)

gb_rom_source(cgbe-boot-rom FILE cgbE_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/cgbE_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/cgbE_boot.bin
  SHA256 c56299bedd56debdbf36442238636bf5887a65c5173b33995682052353804da9)

gb_rom_source(agb-boot-rom FILE cgb_agb_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/cgb_agb_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/cgb_agb_boot.bin
  SHA256 fe3cceb79930c4cb6c6f62f742c2562fd4c96b827584ef8ea89d49b387bd6860)

gb_rom_source(agb0-boot-rom FILE cgb_agb0_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/cgb_agb0_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/cgb_agb0_boot.bin
  SHA256 fe2d45405531756d87622abde6127c804bd675cb968081b2c052497a470ffeb2)

# Each model's boot ROM source: what a test's BOOT_ROM becomes on a model
# of its MODELS (cmake/GbRomTest.cmake).
set(GB_BOOT_ROM_dmg-0 dmg0-boot-rom)
set(GB_BOOT_ROM_dmg-b dmg-boot-rom)
set(GB_BOOT_ROM_dmg-c dmg-boot-rom)
set(GB_BOOT_ROM_mgb mgb-boot-rom)
set(GB_BOOT_ROM_sgb sgb-boot-rom)
set(GB_BOOT_ROM_sgb-pal sgb-boot-rom)
set(GB_BOOT_ROM_sgb2 sgb2-boot-rom)
set(GB_BOOT_ROM_cgb-0 cgb0-boot-rom)
set(GB_BOOT_ROM_cgb-a cgb-boot-rom)
set(GB_BOOT_ROM_cgb-b cgb-boot-rom)
set(GB_BOOT_ROM_cgb-c cgb-boot-rom)
set(GB_BOOT_ROM_cgb-d cgb-boot-rom)
set(GB_BOOT_ROM_cgb-e cgbe-boot-rom)
set(GB_BOOT_ROM_agb-a agb-boot-rom)

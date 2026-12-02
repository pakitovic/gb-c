# Official boot ROMs: downloaded, never committed (AGENTS.md, rule 10).
#
# From the gbdev directory GBEmulatorShootout also downloads them from,
# with the Internet Archive snapshot gb-cycle pins as a fallback mirror.
# Both must serve the same bytes: a wrong file from the first is fatal and
# never falls through to the second ("D3 refined for gate criterion 2").
# Where both are unreachable the boot ROM is reported missing, and the
# tests that need it report skipped.
#
# Phase 1 lists dmg_boot.bin only; mgb, sgb and cgb come with their phases.

gb_rom_source(dmg-boot-rom FILE dmg_boot.bin
  URL https://gbdev.gg8.se/files/roms/bootroms/dmg_boot.bin
      https://web.archive.org/web/2024id_/https://gbdev.gg8.se/files/roms/bootroms/dmg_boot.bin
  SHA256 cf053eccb4ccafff9e67339d4e78e98dce7d1ed59be819d2a1ba2232c6fce1c7)

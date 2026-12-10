# The save-state round trip (docs/ROADMAP.md, phase 11, first gate
# criterion; docs/research/phase-11.md, D22, D23; cmake/GbStateTest.cmake).
#
# Each ROM runs uncut and cut by a state after every 7,919th instruction,
# loaded into the core filled with $A5, $00, $5A and $FF in turn, and the
# two runs must print the same frames and audio digests. One ROM per unit or board
# at least (D23), all from lists already fetched:
#
#   dmg-acid2                           the PPU: background, window, objects
#   Blargg cpu_instrs                   the CPU, the timer, the serial port
#   Blargg oam_bug.gb                   the OAM corruption bug (phase 5)
#   Blargg dmg_sound.gb                 the APU, with the boot ROM
#   little-things-gb tellinglys         the joypad, with its input script
#   Mooneye intr_2_mode0_timing_sprites mode 3's length with objects
#   Mooneye oam_dma_restart             an OAM DMA restarted in flight
#   Mooneye mbc1/multicart_rom_8Mb      MBC1M
#   Mooneye mbc5/rom_8Mb                MBC5
#   CasualPokePlayer latch-rtc-test     MBC3's RTC
#   docboy mbc/huc3/huc3_command_3x     HuC3's microcontroller and clock
#   c-sp mbc3-tester                    MBC30
#
# The MBC2, MMM01, M161 and HuC1 states are checked by unit tests (D23).
# The five ROMs of the phase 9 headless tests also run through the
# headless mode across two processes (HEADLESS_AT): a state file saved at
# that frame by one and loaded by the other, a test of its own named
# <name>-headless. Cuts seldom land inside an OAM DMA, a HALT or a STOP
# (review of PR #158, S2): unit tests cut at every M-cycle of them, with
# the serialiser (D16, second step).
#
# Budgets: the ROM's own where its result comes late (cpu_instrs reports
# at frame 3,194, mbc3-tester and the pictures are judged at their
# budget), 60 frames where it comes within a few, so the cuts still fall
# in a few thousand instructions of the ROM's code; the run never stops
# before its budget (--stop frame).
#
# PHASE 11, pending until the serialiser lands (D16, second step).

gb_state_test(state-dmg-acid2 PHASE 11
  SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
  BUDGET_FRAMES 90 HEADLESS_AT 60
  LABELS gate)

gb_state_test(state-blargg-cpu-instrs PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/cpu_instrs/cpu_instrs.gb"
  BUDGET_FRAMES 3200
  LABELS gate)

gb_state_test(state-blargg-oam-bug PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/oam_bug/oam_bug.gb"
  BUDGET_FRAMES 1500
  LABELS gate)

gb_state_test(state-blargg-dmg-sound PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/dmg_sound/dmg_sound.gb"
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 2700 HEADLESS_AT 1800
  LABELS gate)

gb_state_test(state-tellinglys PHASE 11
  SOURCE game-boy-test-roms ROM little-things-gb/tellinglys.gb
  BUDGET_FRAMES 800 HEADLESS_AT 200
  INPUTS 2621440:a:press 3932160:a:release
         6553600:b:press 7864320:b:release
         9175040:start:press 10485760:start:release
         11796480:select:press 13107200:select:release
         14417920:left:press 15728640:left:release
         17039360:right:press 19660800:right:release
         22282240:up:press 23592960:up:release
         24903680:down:press 26214400:down:release
  LABELS gate)

gb_state_test(state-mooneye-intr-2-mode0-timing-sprites PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ppu/intr_2_mode0_timing_sprites.gb
  BUDGET_FRAMES 300 HEADLESS_AT 200
  LABELS gate)

gb_state_test(state-mooneye-oam-dma-restart PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/oam_dma_restart.gb
  BUDGET_FRAMES 60
  LABELS gate)

gb_state_test(state-mooneye-multicart-rom-8mb PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/emulator-only/mbc1/multicart_rom_8Mb.gb
  BUDGET_FRAMES 60
  LABELS gate)

gb_state_test(state-mooneye-mbc5-rom-8mb PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/emulator-only/mbc5/rom_8Mb.gb
  BUDGET_FRAMES 60
  LABELS gate)

gb_state_test(state-latch-rtc-test PHASE 11
  SOURCE gbemu-shootout ROM cpp/latch-rtc-test.gb
  BUDGET_FRAMES 30 HEADLESS_AT 20
  LABELS gate)

gb_state_test(state-docboy-huc3-command-3x PHASE 11
  SOURCE docboy ROM "mbc/huc3/huc3_command_3x.gb"
  BUDGET_FRAMES 60
  LABELS gate)

gb_state_test(state-mbc3-tester PHASE 11
  SOURCE game-boy-test-roms ROM mbc3-tester/mbc3-tester.gb
  BUDGET_FRAMES 700
  LABELS gate)

# Held-out (D23): run only when the phase closes (GB_RUN_HELD_OUT=ON).
# docboy's four STOP branches with their clock inputs (docboy.cmake),
# Mooneye's halt_ime1_timing2-GS, Blargg's mem_timing-2, and four local
# commercial ROMs from power-on, played by the scripts of their frame
# comparisons (tests/sameboy-compare/CMakeLists.txt), skipped in CI.
foreach(rom_input
    stop_joypad0_interrupt0/8192 stop_joypad0_interrupt1/8192
    stop_joypad1_interrupt0/0 stop_joypad1_interrupt1/0)
  string(REPLACE "/" ";" rom_input "${rom_input}")
  list(GET rom_input 0 rom)
  list(GET rom_input 1 at)
  string(REPLACE "_" "-" name "${rom}")
  gb_state_test(state-docboy-${name} PHASE 11
    SOURCE docboy ROM "cpu/interactive/${rom}.gb"
    BUDGET_FRAMES 60
    INPUTS ${at}:up:press
    LABELS held-out)
endforeach()

gb_state_test(state-mooneye-halt-ime1-timing2-gs PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/halt_ime1_timing2-GS.gb
  BUDGET_FRAMES 60
  LABELS held-out)

gb_state_test(state-blargg-mem-timing-2 PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/mem_timing-2/mem_timing.gb"
  BUDGET_FRAMES 200
  LABELS held-out)

set(gb_state_scripts "${PROJECT_SOURCE_DIR}/tests/sameboy-compare/scripts")
gb_state_test(state-zelda PHASE 11
  LOCAL ROM "Legend of Zelda, The - Link's Awakening (USA, Europe) (Rev 2).gb"
  SHA256 ed42628d5cd8c73a6f8c6a8965f19674876a4fa04e616834e26b81b35963ad87
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 6500
  LABELS held-out local)
gb_state_test(state-pokemon-gold PHASE 11
  LOCAL
  ROM "Pokemon - Edicion Oro (Spain) (SGB Enhanced) (GB Compatible).gbc"
  SHA256 7b78e33a348a0729e38ee0fd778cf49b3e07c35d2175ebc74d8f9be41f41455b
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 10000 INPUT_FILE "${gb_state_scripts}/pokemon-gold.txt"
  LABELS held-out local)
gb_state_test(state-pocket-family-gb PHASE 11
  LOCAL ROM "Pocket Family GB (Japan) (SGB Enhanced).gb"
  SHA256 2e8cdceaed2f5d911047bda5a8be2620f5bbda94497e12af348a47dc29356140
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 3500 INPUT_FILE "${gb_state_scripts}/menu-start-3500.txt"
  LABELS held-out local)
gb_state_test(state-pokemon-card-gb PHASE 11
  LOCAL ROM "Pokemon Card GB (Japan) (SGB Enhanced) (GB Compatible).gbc"
  SHA256 89eb164c0102792c5f340bc299c215c1a40376b8de7589ef0d86be1e3861cec1
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 6000 INPUT_FILE "${gb_state_scripts}/menu-start-6000.txt"
  LABELS held-out local)

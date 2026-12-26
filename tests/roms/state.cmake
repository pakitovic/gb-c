# The save-state round trip (docs/ROADMAP.md, phase 11, first gate
# criterion; docs/research/phase-11.md, D22, D23; cmake/GbStateTest.cmake).
#
# Each ROM runs uncut and cut by a state after every 7,919th instruction,
# loaded into the core filled with $A5, $00, $5A and $FF in turn, and the
# two runs must print the same frames and audio digests. The state where
# the uncut run ends must match the SHA-256 committed here on every CI
# target (second gate criterion; M3): a commit that changes what a state
# holds raises STATE_VERSION in src/core/state.c and these digests
# together (D8). One ROM per unit or board at least (D23), all from lists
# already fetched:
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
# (review of PR #158, S2): tests/unit/test_state.c cuts at every step of
# them.
#
# Budgets: the ROM's own where its result comes late (cpu_instrs reports
# at frame 3,194, mbc3-tester and the pictures are judged at their
# budget), 60 frames where it comes within a few, so the cuts still fall
# in a few thousand instructions of the ROM's code; the run never stops
# before its budget (--stop frame).
#
# PHASE 11. The gb-romtest round trips pass since the serialiser (D16,
# second step); the *-headless ones are pending until the frontend's step
# (tests/roms/pending.cmake).

gb_state_test(state-dmg-acid2 PHASE 11
  SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
  BUDGET_FRAMES 90 HEADLESS_AT 60
  STATE_SHA256
    50e87de95408c4a31378a1c721679ef7fab63524505d437bfdd5f3870efe0cd0
  LABELS gate)

gb_state_test(state-blargg-cpu-instrs PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/cpu_instrs/cpu_instrs.gb"
  BUDGET_FRAMES 3200
  STATE_SHA256
    6ad6386cca35d117efa86ca317e1f9f75bac241e93623ab2338b965a36981fb9
  LABELS gate)

gb_state_test(state-blargg-oam-bug PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/oam_bug/oam_bug.gb"
  BUDGET_FRAMES 1500
  STATE_SHA256
    83046cba951c9293532aa5294af6692fbd5f1e809498110e025131deaaf752f4
  LABELS gate)

gb_state_test(state-blargg-dmg-sound PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/dmg_sound/dmg_sound.gb"
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 2700 HEADLESS_AT 1800
  STATE_SHA256
    eb432aacd6a7d89915a737518eaebb16f6303d5c3019f9276cfa57fae6c9a276
  LABELS gate)

# The headless cut, frame 210 (clock 14,747,040), falls while left is held,
# so a button held through the state file is in the gate (review of PR
# #161, S1).
gb_state_test(state-tellinglys PHASE 11
  SOURCE game-boy-test-roms ROM little-things-gb/tellinglys.gb
  BUDGET_FRAMES 800 HEADLESS_AT 210
  INPUTS 2621440:a:press 3932160:a:release
         6553600:b:press 7864320:b:release
         9175040:start:press 10485760:start:release
         11796480:select:press 13107200:select:release
         14417920:left:press 15728640:left:release
         17039360:right:press 19660800:right:release
         22282240:up:press 23592960:up:release
         24903680:down:press 26214400:down:release
  STATE_SHA256
    14bba2e226740053bce7e83019639d9acf3123ab3dfaa48b5b3915aa636896ef
  LABELS gate)

gb_state_test(state-mooneye-intr-2-mode0-timing-sprites PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/ppu/intr_2_mode0_timing_sprites.gb
  BUDGET_FRAMES 300 HEADLESS_AT 200
  STATE_SHA256
    9db788fc647c460d1ba28c1fc59866b0f994fa5e5ce38ecc4447368eff90ac76
  LABELS gate)

gb_state_test(state-mooneye-oam-dma-restart PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/oam_dma_restart.gb
  BUDGET_FRAMES 60
  STATE_SHA256
    e0483e700429494725d91e66cd4b5bbcdbd8a31a13569a2791f94df1c931b1c5
  LABELS gate)

gb_state_test(state-mooneye-multicart-rom-8mb PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/emulator-only/mbc1/multicart_rom_8Mb.gb
  BUDGET_FRAMES 60
  STATE_SHA256
    5adb026c23b95e2c38355b98d6640e542d4ff0b290a2ba71eee69311880bf247
  LABELS gate)

gb_state_test(state-mooneye-mbc5-rom-8mb PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/emulator-only/mbc5/rom_8Mb.gb
  BUDGET_FRAMES 60
  STATE_SHA256
    47eecb15e0761a19377eb1b054cb44c4480fadada6cab06e18813a77d9bbb2a2
  LABELS gate)

gb_state_test(state-latch-rtc-test PHASE 11
  SOURCE gbemu-shootout ROM cpp/latch-rtc-test.gb
  BUDGET_FRAMES 30 HEADLESS_AT 20
  STATE_SHA256
    1e6db487aa0e70b42155d7bc6346784f94f31c8a10d7c4fb166e8ea6515788d6
  LABELS gate)

gb_state_test(state-docboy-huc3-command-3x PHASE 11
  SOURCE docboy ROM "mbc/huc3/huc3_command_3x.gb"
  BUDGET_FRAMES 60
  STATE_SHA256
    d2eed80ee3c407513d73b23784463e71184f6ba940df83b1ec66d786c60281de
  LABELS gate)

gb_state_test(state-mbc3-tester PHASE 11
  SOURCE game-boy-test-roms ROM mbc3-tester/mbc3-tester.gb
  BUDGET_FRAMES 700
  STATE_SHA256
    e04557029af50f7d7976ec240e4735c10dc3ba6c27de0068c748dddd88061e0a
  LABELS gate)

# Held-out (D23), run when the phase closed (ten of ten on the first run)
# and gate tests since.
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
    LABELS held-out gate)
endforeach()

gb_state_test(state-mooneye-halt-ime1-timing2-gs PHASE 11
  SOURCE game-boy-test-roms
  ROM mooneye-test-suite/acceptance/halt_ime1_timing2-GS.gb
  BUDGET_FRAMES 60
  LABELS held-out gate)

gb_state_test(state-blargg-mem-timing-2 PHASE 11
  SOURCE game-boy-test-roms ROM "blargg/mem_timing-2/mem_timing.gb"
  BUDGET_FRAMES 200
  LABELS held-out gate)

set(gb_state_scripts "${PROJECT_SOURCE_DIR}/tests/sameboy-compare/scripts")
gb_state_test(state-zelda PHASE 11
  LOCAL ROM "Legend of Zelda, The - Link's Awakening (USA, Europe) (Rev 2).gb"
  SHA256 ed42628d5cd8c73a6f8c6a8965f19674876a4fa04e616834e26b81b35963ad87
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 6500
  LABELS held-out gate local)
gb_state_test(state-pokemon-gold PHASE 11
  LOCAL
  ROM "Pokemon - Edicion Oro (Spain) (SGB Enhanced) (GB Compatible).gbc"
  SHA256 7b78e33a348a0729e38ee0fd778cf49b3e07c35d2175ebc74d8f9be41f41455b
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 10000 INPUT_FILE "${gb_state_scripts}/pokemon-gold.txt"
  LABELS held-out gate local)
gb_state_test(state-pocket-family-gb PHASE 11
  LOCAL ROM "Pocket Family GB (Japan) (SGB Enhanced).gb"
  SHA256 2e8cdceaed2f5d911047bda5a8be2620f5bbda94497e12af348a47dc29356140
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 3500 INPUT_FILE "${gb_state_scripts}/menu-start-3500.txt"
  LABELS held-out gate local)
gb_state_test(state-pokemon-card-gb PHASE 11
  LOCAL ROM "Pokemon Card GB (Japan) (SGB Enhanced) (GB Compatible).gbc"
  SHA256 89eb164c0102792c5f340bc299c215c1a40376b8de7589ef0d86be1e3861cec1
  BOOT_ROM dmg-boot-rom
  BUDGET_FRAMES 6000 INPUT_FILE "${gb_state_scripts}/menu-start-6000.txt"
  LABELS held-out gate local)

# --- Phase 12: one round trip per new model (docs/research/phase-12.md,
# D14, D24; docs/ROADMAP.md, phase 12 gate) ----------------------------------
#
# dmg-acid2 from each model's own boot ROM, so the state holds what that
# boot ROM and that model leave: 334 frames of boot ROM and the ROM's 90,
# with the headless pair cutting at frame 380, in the ROM's own picture.
# Each gets its STATE_SHA256 (gb_state_sha256_<model>) with the step that
# lands its model in the core; until then they are pending with their
# model (models.cmake). A
# state of another model is refused, which tests/unit/test_state.c checks.
#
# Held-out (D24), a ROM outside the gate's list: Blargg's halt_bug on each
# new model, from its boot ROM. Those of a closed phase run as gate tests.
set(gb_state_sha256_dmg-0
  82d155f76acb4661779680c5fc0c4bdc320ef0cf4e0d1852cabaf8a2afaa3772)
set(gb_state_sha256_dmg-c
  257d1d485e4122b4be9730fb844965adcb32404c869dcf4215bd9b19c4870fcb)
set(gb_state_sha256_mgb
  827349d1d8806c6e9b1c6e3cf6be7baf2d78fd75b6bdb446048748b048f6484c)
foreach(model IN ITEMS dmg-0 dmg-c mgb)
  set(gb_state_sha256)
  if(DEFINED gb_state_sha256_${model})
    set(gb_state_sha256 STATE_SHA256 ${gb_state_sha256_${model}})
  endif()
  gb_state_test(state-dmg-acid2@${model} PHASE 12
    SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 424 HEADLESS_AT 380 ${gb_state_sha256}
    LABELS gate model-${model})
  gb_state_test(state-blargg-halt-bug@${model} PHASE 12
    SOURCE game-boy-test-roms ROM "blargg/halt_bug.gb"
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 454
    LABELS held-out model-${model})
endforeach()

# --- Phase 13: the SGB models, core and library (docs/research/phase-13.md,
# D15; docs/ROADMAP.md, phase 13 gate) ----------------------------------------
#
# On an SGB model gb-romtest's host is the Super Game Boy library, and a
# cut saves and loads its state with the core's, into a library filled
# with the same garbage; the frames hashed are the core's and then the
# library's 256x224 picture, and STATE_SHA256 is of the core's state
# followed by the library's, as the envelope keeps them (gb_persist.h).
#
# dmg-acid2 from each model's boot ROM: the cuts fall inside the six
# header packets the boot ROM sends and through the library's start.
# sgb-ext-test on the SGB: MLT_REQ packets and four players. A transfer
# and a border's fade, which no fetched ROM has, are cut at every frame by
# tests/unit/test_sgb_state.c.
#
# The headless pair saves the file, core and library, at a frame of the
# player's loop, which counts the 106 the console holds the CPU: at the
# 60th, with 46 of them to go; at the 150th, with the boot ROM's packets
# on the wire; and at the 300th and the 400th, in the ROM.
#
# Held-out (D24), a ROM outside the gate's list: Blargg's halt_bug.
#
# The four digests are those of the library's state version 2, which
# added the start's jingle (docs/research/sgb-start.md, D6); gb-romtest
# plays no sound, so here its members are as the reset leaves them.
set(gb_state_sha256_sgb
  b1bae9b07e0371b925c682def28aabec345231b7ce79e8c0232bc8da8627bc92)
set(gb_state_sha256_sgb-pal
  190090e8592b0d2aac35561e20bf6e565468287af34107f537c49c65704f08e1)
set(gb_state_sha256_sgb2
  76edc9842c4eb190997e71397055bde9bf0c5480d2d992e11f29b7d167cd2061)
set(gb_state_headless_at_sgb 60)
set(gb_state_headless_at_sgb-pal 150)
set(gb_state_headless_at_sgb2 300)
foreach(model IN ITEMS sgb sgb-pal sgb2)
  gb_state_test(state-dmg-acid2@${model} PHASE 13
    SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 424 HEADLESS_AT ${gb_state_headless_at_${model}}
    STATE_SHA256 ${gb_state_sha256_${model}}
    LABELS gate model-${model})
  gb_state_test(state-blargg-halt-bug@${model} PHASE 13
    SOURCE game-boy-test-roms ROM "blargg/halt_bug.gb"
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 454
    LABELS held-out model-${model})
endforeach()
gb_state_test(state-sgb-ext-test@sgb PHASE 13
  SOURCE gbemu-shootout ROM cpp/sgb-ext-test.gb
  MODEL sgb BOOT_ROM sgb-boot-rom
  BUDGET_FRAMES 460 HEADLESS_AT 400
  STATE_SHA256
    d2631728b12d9c13b7048fddc131e82e2a2e7c7ed312036c29792b40e5d0ded1
  LABELS gate model-sgb)

# --- Phase 15: the CGB models (docs/research/phase-15.md, D13; docs/
# ROADMAP.md, phase 15 gate) ---------------------------------------------------
#
# cgb-acid2 from each model's own boot ROM: the palettes, both banks of
# VRAM and the registers of cgb.c, over the boot ROM's own frames too. The
# headless pair cuts at a frame of its own on each model, in the boot ROM
# on the first three and in the ROM on the others.
#
# The CGB-E carries the ROMs of what the others share: Blargg's cgb_sound
# (the APU), interrupt_time (the speed switch and double speed),
# MagenTests' hblank_vram_dma (an HBlank transfer in flight) and dmg-acid2
# (compatibility mode).
#
# hblank_vram_dma runs from the boot ROM because that puts one cut, the
# 146th, inside its first transfer, on line 53 with 11 blocks left; the
# rest see a transfer armed under the HALT the ROM ends in, which never
# copies. A change of GB_STATE_EVERY or of the ROM's start can lose that
# cut (review of PR #327).
#
# Held-out (D25), a ROM outside the gate's list: Blargg's halt_bug on each
# model.
set(gb_state_sha256_cgb-0
  bbbd0150954b2935e8428d771af646988ce4cf5a5df8cbd57817bd8fd2508909)
set(gb_state_sha256_cgb-a
  3cc1fbe7a70b2da24ec03125e1140cef92d3969f25464b1c550c2c0ff5e43429)
set(gb_state_sha256_cgb-b
  7a1ff1c6a1d100ff6aeb2e3e60facdc9a58fb33c8b99c64574cbebeacc762cd9)
set(gb_state_sha256_cgb-c
  d1ed1158c5e15b04d58dafcd1ba7c86de44383b981331dc971e42e6b66e4bc70)
set(gb_state_sha256_cgb-d
  4a846a1b7dd31f866d354f324ff1c8ce487ab371274bfd868074688d6d63e997)
set(gb_state_sha256_cgb-e
  7f3ae8e61b82ca44bf580ac4b080e3d20b1b65105d000efeeb71ca23f4061e83)
set(gb_state_headless_at_cgb-0 60)
set(gb_state_headless_at_cgb-a 100)
set(gb_state_headless_at_cgb-b 150)
set(gb_state_headless_at_cgb-c 270)
set(gb_state_headless_at_cgb-d 280)
set(gb_state_headless_at_cgb-e 290)
foreach(model IN ITEMS cgb-0 cgb-a cgb-b cgb-c cgb-d cgb-e)
  gb_state_test(state-cgb-acid2@${model} PHASE 15
    SOURCE game-boy-test-roms ROM cgb-acid2/cgb-acid2.gbc
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 300 HEADLESS_AT ${gb_state_headless_at_${model}}
    STATE_SHA256 ${gb_state_sha256_${model}}
    LABELS gate model-${model})
  gb_state_test(state-blargg-halt-bug@${model} PHASE 15
    SOURCE game-boy-test-roms ROM "blargg/halt_bug.gb"
    MODEL ${model} BOOT_ROM ${GB_BOOT_ROM_${model}}
    BUDGET_FRAMES 454
    LABELS held-out model-${model})
endforeach()
gb_state_test(state-blargg-cgb-sound@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM blargg/cgb_sound/cgb_sound.gb
  MODEL cgb-e BOOT_ROM cgbe-boot-rom
  BUDGET_FRAMES 2700
  STATE_SHA256
    53dc3ea0b437479a5846289cbfe4a2243c6056caf0954b297220e681e4ad7888
  LABELS gate model-cgb-e)
gb_state_test(state-blargg-interrupt-time@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM blargg/interrupt_time/interrupt_time.gb
  MODEL cgb-e
  BUDGET_FRAMES 120 HEADLESS_AT 60
  STATE_SHA256
    a061da5ddc1670964f055e61db5d2d4fefc2b5604c2e201ec075b9ccc4210c99
  LABELS gate model-cgb-e)
gb_state_test(state-magen-hblank-vram-dma@cgb-e PHASE 15
  SOURCE magentests ROM hblank_vram_dma.gbc
  MODEL cgb-e BOOT_ROM cgbe-boot-rom
  BUDGET_FRAMES 300
  STATE_SHA256
    e256767f06fdedfe9904132ca89e7e0b60ede4cd184c81c8afa5d96faa1e3f3d
  LABELS gate model-cgb-e)
gb_state_test(state-dmg-acid2@cgb-e PHASE 15
  SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
  MODEL cgb-e BOOT_ROM cgbe-boot-rom
  BUDGET_FRAMES 300 HEADLESS_AT 280
  STATE_SHA256
    f0677eff54a5e88e1cf323b7b2659088cacc66abdb623f4dcc0ff1d56a553374
  LABELS gate model-cgb-e)

# --- Phase 16: the AGB-A (docs/ROADMAP.md, phase 16 gate) ----------------------
#
# The CGB-E's list: cgb-acid2, dmg-acid2 (compatibility mode) and
# MagenTests' hblank_vram_dma from the AGB's boot ROM, Blargg's cgb_sound
# (the APU) and interrupt_time (double speed). tests/unit/test_cgb_line.c
# takes the clocks the AGB repeats a picture for through a state.
#
# As on the CGB-E, a single cut falls inside hblank_vram_dma's transfer,
# on line 53 with 11 blocks left. cgb_sound does not see every field of the
# APU that a load could lose; tests/unit/test_state.c, every_field_stored,
# holds each.
#
# Held-out (docs/ROADMAP.md, phase 16 gate), a ROM outside that list:
# Blargg's halt_bug, as on the other models.
gb_state_test(state-cgb-acid2@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM cgb-acid2/cgb-acid2.gbc
  MODEL agb-a BOOT_ROM ${GB_BOOT_ROM_agb-a}
  BUDGET_FRAMES 300 HEADLESS_AT 290
  STATE_SHA256
    02051b021fcaac1b53ab1e7b85189f0c1387212ab12dffc24f35f67b43d47bfb
  LABELS gate model-agb-a)
gb_state_test(state-dmg-acid2@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM dmg-acid2/dmg-acid2.gb
  MODEL agb-a BOOT_ROM ${GB_BOOT_ROM_agb-a}
  BUDGET_FRAMES 300 HEADLESS_AT 280
  STATE_SHA256
    15170e97075ff7028f899d77e2a170cb72a3664f2176d08071b02787d917cbd3
  LABELS gate model-agb-a)
gb_state_test(state-blargg-cgb-sound@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM blargg/cgb_sound/cgb_sound.gb
  MODEL agb-a BOOT_ROM ${GB_BOOT_ROM_agb-a}
  BUDGET_FRAMES 2700
  STATE_SHA256
    0d9998154bb2d393d2665dfbcfe654f3694fcbd17679af18056dbed02fccd045
  LABELS gate model-agb-a)
gb_state_test(state-blargg-interrupt-time@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM blargg/interrupt_time/interrupt_time.gb
  MODEL agb-a
  BUDGET_FRAMES 120 HEADLESS_AT 60
  STATE_SHA256
    cef23d3225fee4295a5f924863ac89c7ea4fa6e7ef277ca93b02471f34fb7ff0
  LABELS gate model-agb-a)
gb_state_test(state-magen-hblank-vram-dma@agb-a PHASE 16
  SOURCE magentests ROM hblank_vram_dma.gbc
  MODEL agb-a BOOT_ROM ${GB_BOOT_ROM_agb-a}
  BUDGET_FRAMES 300
  STATE_SHA256
    45477d4659a6c821fd3eb1eaee8dae20f0633698c09d985d5d207a1dafa8c3c6
  LABELS gate model-agb-a)
gb_state_test(state-blargg-halt-bug@agb-a PHASE 16
  SOURCE game-boy-test-roms ROM "blargg/halt_bug.gb"
  MODEL agb-a BOOT_ROM ${GB_BOOT_ROM_agb-a}
  BUDGET_FRAMES 454
  LABELS held-out model-agb-a)

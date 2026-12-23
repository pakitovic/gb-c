# Long ROM tests (cmake/GbRomTest.cmake; .github/workflows/ci.yml).
#
# A test listed here gets the label long. The QEMU cross jobs skip long
# tests on pull requests, unless the test belongs to the active phase
# (label active-phase); a push to main and the nightly run keep them, and
# the native jobs always run them. The cross jobs exist to catch byte-order,
# data-model and char-signedness faults, and undefined behaviour on those
# machines, and almost every ROM test reaches the code paths that could
# hold one. The cost, on the other hand, sits in a tail: in run 47939824051
# (main, 2026-12-07) the 61 tests below, each over 20 s on arm32-asan-ubsan,
# took 2,459 s of the preset's 3,638 s summed over tests, and the other 945
# took 1,179 s. Most of them repeat other tests (Blargg's combined ROMs run
# the singles again) or run a fixed budget of frames (Mealybug, AGE).
#
# The rule: a ROM test that takes over 20 s on arm32-asan-ubsan in CI is
# listed here. A name with no gb_rom_test() stops the configure
# (gb_rom_check_long()), so the list cannot keep a test that was renamed or
# removed. Sorted by name. docboy-huc3-tick runs 3,900 frames, longer
# than docboy-mbc3-rtc-stopped-recover (PR #145 review).
set(GB_ROM_LONG
  age-m3-bg-bgp
  age-m3-bg-lcdc
  age-m3-bg-scx
  ashiepaws-bully
  blargg-cpu-instrs
  blargg-cpu-instrs-09-op-r-r
  blargg-cpu-instrs-10-bit-ops
  blargg-cpu-instrs-11-op-a-hl
  blargg-dmg-sound
  blargg-dmg-sound-01-registers
  blargg-dmg-sound-02-len-ctr
  blargg-dmg-sound-03-trigger
  blargg-dmg-sound-04-sweep
  blargg-dmg-sound-05-sweep-details
  blargg-dmg-sound-06-overflow-on-trigger
  blargg-dmg-sound-07-len-sweep-period-sync
  blargg-dmg-sound-08-len-ctr-during-power
  blargg-dmg-sound-09-wave-read-while-on
  blargg-dmg-sound-10-wave-trigger-while-on
  blargg-dmg-sound-11-regs-after-power
  blargg-dmg-sound-12-wave-write-while-on
  blargg-oam-bug
  docboy-huc3-tick
  docboy-mbc3-rtc-gb-stopped-recover
  docboy-mbc3-rtc-stopped-recover
  docboy-stop-immediate-exit
  docboy-stop-immediate-exit-joypad-interrupt
  headless-blargg-cgb-sound@cgb-e
  headless-blargg-dmg-sound
  headless-blargg-oam-bug
  headless-mooneye-intr-2-mode0-timing-sprites
  headless-tellinglys
  little-things-gb-tellinglys
  mealybug-mbc-mbc3-rtc
  mealybug-ppu-m2-win-en-toggle
  mealybug-ppu-m3-bgp-change
  mealybug-ppu-m3-bgp-change-sprites
  mealybug-ppu-m3-lcdc-bg-en-change
  mealybug-ppu-m3-lcdc-bg-map-change
  mealybug-ppu-m3-lcdc-obj-en-change
  mealybug-ppu-m3-lcdc-obj-en-change-variant
  mealybug-ppu-m3-lcdc-obj-size-change
  mealybug-ppu-m3-lcdc-obj-size-change-scx
  mealybug-ppu-m3-lcdc-tile-sel-change
  mealybug-ppu-m3-lcdc-tile-sel-win-change
  mealybug-ppu-m3-lcdc-win-en-change-multiple
  mealybug-ppu-m3-lcdc-win-en-change-multiple-wx
  mealybug-ppu-m3-lcdc-win-map-change
  mealybug-ppu-m3-obp0-change
  mealybug-ppu-m3-scx-high-5-bits
  mealybug-ppu-m3-scx-low-3-bits
  mealybug-ppu-m3-scy-change
  mealybug-ppu-m3-window-timing
  mealybug-ppu-m3-window-timing-wx-0
  mealybug-ppu-m3-wx-4-change
  mealybug-ppu-m3-wx-4-change-sprites
  mealybug-ppu-m3-wx-5-change
  mealybug-ppu-m3-wx-6-change
  mooneye-acceptance-bits-unused-hwio-gs
  mooneye-acceptance-boot-hwio-dmgabcmgb
  mooneye-emulator-only-mbc1-bits-ramg
  mooneye-emulator-only-mbc2-bits-ramg
  rtc3test-basic-tests
  rtc3test-range-tests
  rtc3test-sub-second-writes
  same-suite-apu-div-write-trigger
  same-suite-apu-div-write-trigger-10
  state-blargg-cpu-instrs
  state-blargg-dmg-sound
  state-blargg-dmg-sound-headless
  state-blargg-oam-bug
  state-mbc3-tester
  state-mooneye-intr-2-mode0-timing-sprites
  state-mooneye-intr-2-mode0-timing-sprites-headless
  state-pocket-family-gb
  state-pokemon-card-gb
  state-pokemon-gold
  state-tellinglys
  state-tellinglys-headless
  state-zelda)

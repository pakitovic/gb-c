# MagenTests 0.5.0 on the CGB-E (docs/research/phase-15.md, D11, D17; the
# source is in sources.cmake). Each ROM is registered with the step of its
# mechanism, against the reference its README states (maintainer's
# decision, 2026-12-15).
#
# key0_lock_after_boot (step 5): the boot ROM locks KEY0 as it unmaps
# itself through $FF50, so the ROM's write of $04 to KEY0 afterwards does
# not leave CGB mode (Pan Docs, "Power-Up Sequence"; SameBoy
# memory.c:1633-1638). Its README says "The screen should be all green!",
# and its source draws every pixel with GREEN, $03E0: the reference is
# that colour on every pixel, written by references/make_references.py.
# The ROM halts with no end signal, so the last complete frame of the
# budget is judged: past the boot ROM's 190 frames with it, a second
# without. It runs from the boot ROM, which writes KEY0 and locks it, and
# from the handoff the core sets itself, where KEY0 is already locked.
foreach(boot "" "-boot-rom")
  if(boot STREQUAL "")
    set(gb_magen_boot "")
    set(gb_magen_frames 60)
  else()
    set(gb_magen_boot BOOT_ROM cgbe-boot-rom)
    set(gb_magen_frames 300)
  endif()
  gb_rom_test(magen-key0-lock-after-boot${boot}@cgb-e PHASE 15
    SOURCE magentests
    ROM key0_lock_after_boot.gbc
    MODEL cgb-e ${gb_magen_boot}
    DETECTOR framebuffer STOP frame BUDGET_FRAMES ${gb_magen_frames}
    REFERENCE "${CMAKE_CURRENT_SOURCE_DIR}/references/magen-all-green.png"
    COLOURS replicate
    LABELS gate model-cgb-e)
endforeach()

# hblank_vram_dma (step 10): an HBlank transfer copies a block in each
# HBlank, and none while the CPU is halted (Pan Docs, "LCD VRAM DMA
# Transfers"; SameBoy display.c:2113-2117). Its README says "The screen
# should be all green!", red when the transfer did not run and blue when
# it ran with the CPU halted, so the reference is key0_lock_after_boot's.
foreach(boot "" "-boot-rom")
  if(boot STREQUAL "")
    set(gb_magen_boot "")
    set(gb_magen_frames 60)
  else()
    set(gb_magen_boot BOOT_ROM cgbe-boot-rom)
    set(gb_magen_frames 300)
  endif()
  gb_rom_test(magen-hblank-vram-dma${boot}@cgb-e PHASE 15
    SOURCE magentests
    ROM hblank_vram_dma.gbc
    MODEL cgb-e ${gb_magen_boot}
    DETECTOR framebuffer STOP frame BUDGET_FRAMES ${gb_magen_frames}
    REFERENCE "${CMAKE_CURRENT_SOURCE_DIR}/references/magen-all-green.png"
    COLOURS replicate
    LABELS gate model-cgb-e)
endforeach()

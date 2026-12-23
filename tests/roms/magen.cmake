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

# The other six, registered at the closing (docs/research/phase-15.md,
# "Step 21: the report rows"), from the post-boot state, a second each.
#
#   - bg_oam_priority: the three places that order the background and an
#     object. The README's photograph of a CGB's screen, sampled
#     (references/make_references.py): a hardware reference.
#   - oam_internal_priority: named for the order of objects by their place
#     in OAM, but its objects never overlap (src/oam_internal_priority/
#     graphics_data.asm: X 40 and 46, opaque in columns 1 to 6), so it
#     passes with either order and is no evidence for OPRI, which cgb-acid2
#     tests. The README's picture is SameBoy's window, by its name.
#   - ppu_disabled_state: STAT reads mode 0 with the LCD off; and
#     mbc_oob_sram_*: a RAM bank past the cartridge's RAM wraps, on the
#     MBC3 and the MBC5. The MBC1's ROM never leaves mode 0, where the
#     bank register is ignored, so it reads bank 0 and shows no wrap. The
#     README asks for a green screen.
foreach(rom bg_oam_priority oam_internal_priority ppu_disabled_state
    mbc_oob_sram_mbc1 mbc_oob_sram_mbc3 mbc_oob_sram_mbc5)
  string(REPLACE "_" "-" name ${rom})
  set(picture magen-all-green)
  if(rom MATCHES "priority$")
    set(picture magen-${name})
  endif()
  gb_rom_test(magen-${name}@cgb-e PHASE 15
    SOURCE magentests
    ROM ${rom}.gbc
    MODEL cgb-e
    DETECTOR framebuffer STOP frame BUDGET_FRAMES 60
    REFERENCE "${CMAKE_CURRENT_SOURCE_DIR}/references/${picture}.png"
    COLOURS replicate
    LABELS gate model-cgb-e)
endforeach()

# Single source of truth for the portable core's translation units.
#
# Plain GNU-make syntax so that a future Makefile.libretro can do:
#
#     include $(CORE_DIR)/src/core/sources.mk
#     SOURCES_C += $(addprefix $(CORE_DIR)/src/core/,$(GB_CORE_SOURCES))
#
# CMake parses this same file (see CMakeLists.txt), so keep the format
# strict: one "GB_CORE_SOURCES += <file>.c" per line, paths relative to
# src/core, no variables, no line continuations.
#
# The core's last-resort hacks (docs/HACKS.md) compile only when GB_HACKS is
# defined. CMake defines it by default (option GB_HACKS); a build that uses
# this list without CMake, such as a future Makefile.libretro, must add
# -DGB_HACKS itself, or it builds the core without them.
#
GB_CORE_SOURCES :=
GB_CORE_SOURCES += cpu.c
GB_CORE_SOURCES += apu.c
GB_CORE_SOURCES += bus.c
GB_CORE_SOURCES += cart/board.c
GB_CORE_SOURCES += cart/cart.c
GB_CORE_SOURCES += cgb.c
GB_CORE_SOURCES += dma.c
GB_CORE_SOURCES += gb.c
GB_CORE_SOURCES += cart/huc1.c
GB_CORE_SOURCES += cart/huc3.c
GB_CORE_SOURCES += joypad.c
GB_CORE_SOURCES += oam_bug.c
GB_CORE_SOURCES += cart/m161.c
GB_CORE_SOURCES += cart/mbc1.c
GB_CORE_SOURCES += cart/mbc2.c
GB_CORE_SOURCES += cart/mbc3.c
GB_CORE_SOURCES += cart/mbc3_rtc.c
GB_CORE_SOURCES += cart/mbc5.c
GB_CORE_SOURCES += cart/mmm01.c
GB_CORE_SOURCES += model.c
GB_CORE_SOURCES += ppu.c
GB_CORE_SOURCES += serial.c
GB_CORE_SOURCES += state.c
GB_CORE_SOURCES += state_cgb.c
GB_CORE_SOURCES += timer.c
GB_CORE_SOURCES += write_land.c

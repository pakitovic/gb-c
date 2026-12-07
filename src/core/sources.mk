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
GB_CORE_SOURCES :=
GB_CORE_SOURCES += cpu.c
GB_CORE_SOURCES += apu.c
GB_CORE_SOURCES += bus.c
GB_CORE_SOURCES += cart.c
GB_CORE_SOURCES += dma.c
GB_CORE_SOURCES += gb.c
GB_CORE_SOURCES += joypad.c
GB_CORE_SOURCES += mbc1.c
GB_CORE_SOURCES += mbc2.c
GB_CORE_SOURCES += mbc3.c
GB_CORE_SOURCES += mbc5.c
GB_CORE_SOURCES += ppu.c
GB_CORE_SOURCES += serial.c
GB_CORE_SOURCES += timer.c

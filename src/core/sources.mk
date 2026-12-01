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
# Phase 0: intentionally empty. No emulation code yet.

GB_CORE_SOURCES :=

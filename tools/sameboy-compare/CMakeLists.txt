# sameboy-compare: runs SameBoy and gb-c side by side, instruction by
# instruction, and stops at the first divergence; also dumps SameBoy's
# post-boot state (docs/research/phase-1.md, D5 and "D5 refined for gate
# criteria 4 and 5").

# Trace entries, the comparator and the synthetic ROMs: strict C17 like the
# rest of the repository, no SameBoy, unit-tested (tests/sameboy-compare/)
# on every CI job.
add_library(gbsc STATIC compare.c rom.c ppu_rom.c dispatch_rom.c dma_rom.c
  dma_ppu_rom.c hdma_rom.c oam_bug_rom.c joypad_rom.c stop_rom.c speed_rom.c link_rom.c stat_rom.c icd_rom.c apu_rom.c
  sgb_rom.c battery.c audio.c pcm.c colour.c)
target_include_directories(gbsc PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gbsc PUBLIC gb_compile_options)
if(NOT MSVC)
  target_link_libraries(gbsc PUBLIC m) # pcm.c: sqrt()
endif()
if(MSVC)
  target_compile_definitions(gbsc PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

# The SGB synthetic ROMs as files, for tests that run with no SameBoy
# (make_rom.c).
add_executable(gbsc-make-rom make_rom.c)
target_link_libraries(gbsc-make-rom PRIVATE gbsc)
if(MSVC)
  target_compile_definitions(gbsc-make-rom PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# --- SameBoy ----------------------------------------------------------------
# SameBoy needs GNU C, so MSVC cannot build it, and the QEMU jobs would add
# nothing: the tool is a measuring bench, not a portability claim. It is
# built natively with GCC or Clang on Linux and macOS, the three native
# GCC/Clang CI jobs; the core's portability is still proven on every job.
if(CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
   AND NOT CMAKE_CROSSCOMPILING AND NOT WIN32)
  set(gb_sameboy_default ON)
else()
  set(gb_sameboy_default OFF)
endif()
option(GB_SAMEBOY_COMPARE
  "Fetch SameBoy and build tools/sameboy-compare (GCC or Clang, native)"
  ${gb_sameboy_default})

# Read by tests/sameboy-compare: OK, MISSING or OFF.
set(GB_SAMEBOY_STATUS OFF CACHE INTERNAL "")
if(NOT GB_SAMEBOY_COMPARE)
  return()
endif()

include(GbSameBoy)
include("${CMAKE_CURRENT_SOURCE_DIR}/sameboy.cmake")
set(gb_sameboy_dir "${GB_ASSET_CACHE_DIR}/sameboy/${GB_SAMEBOY_COMMIT}")
gb_fetch_sameboy("${GB_SAMEBOY_URL}" ${GB_SAMEBOY_COMMIT}
                 "${gb_sameboy_dir}" gb_sameboy_status)
set(GB_SAMEBOY_STATUS ${gb_sameboy_status} CACHE INTERNAL "")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/sameboy.cmake")
if(NOT gb_sameboy_status STREQUAL "OK")
  message(WARNING "SameBoy ${GB_SAMEBOY_COMMIT} is not available; the "
                  "sameboy-compare tests that need it will report skipped.")
  return()
endif()

# SameBoy's Core as a static library private to the tool, built as its own
# Makefile builds it: GNU C11, GB_INTERNAL, its warnings left alone, never
# sanitized (it is the oracle, not code under test). GB_DISABLE_TIMEKEEPING
# keeps it from pacing itself against the wall clock.
file(GLOB gb_sameboy_core_sources "${gb_sameboy_dir}/Core/*.c")
add_library(sameboy_core STATIC ${gb_sameboy_core_sources})
set_target_properties(sameboy_core PROPERTIES
  C_STANDARD 11 C_EXTENSIONS ON)
target_include_directories(sameboy_core SYSTEM PUBLIC "${gb_sameboy_dir}")
target_compile_definitions(sameboy_core
  PUBLIC GB_INTERNAL GB_DISABLE_TIMEKEEPING
  PRIVATE _GNU_SOURCE
          GB_VERSION="${GB_SAMEBOY_COMMIT}"
          GB_COPYRIGHT_YEAR="2026")
target_compile_options(sameboy_core PRIVATE -w)
if(NOT APPLE)
  target_link_libraries(sameboy_core PUBLIC m)
endif()

# The SameBoy side: GNU C because SameBoy's headers are (AGENTS.md, rule
# 9). It shares the project's warnings and sanitizers.
add_library(gbsc_sameboy STATIC sameboy_side.c)
set_target_properties(gbsc_sameboy PROPERTIES
  C_STANDARD 11 C_EXTENSIONS ON)
target_compile_definitions(gbsc_sameboy PRIVATE
  GBSC_SAMEBOY_COMMIT="${GB_SAMEBOY_COMMIT}")
# The input script and SHA-256 come from the benches' shared code
# (tools/common/), whose headers include nothing of gb-c's API.
target_link_libraries(gbsc_sameboy PUBLIC gbsc sameboy_core bench_common)
# The power-on seed only (src/core/power_on.h; docs/research/phase-4.md,
# D6): the core's other private headers include gb.h, which clashes with
# SameBoy's.
target_include_directories(gbsc_sameboy PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")

# The gb-c side measures the same core as gb-romtest: gb::core, and the
# empty core for the phase 1 self-test (tools/gb-romtest/CMakeLists.txt).
# sameboy_logo.c puts SameBoy's logo in the place of the Super Game Boy
# library's own, so the start's animation is compared too
# (docs/research/sgb-start.md, D5).
add_executable(sameboy-compare main.c link_main.c gbc_side.c sameboy_logo.c)
target_link_libraries(sameboy-compare PRIVATE gbsc_sameboy gb::link
  gb::core gb::audio gb::sgb romtest)

# The borrowed border against SameBoy's (border_main.c): the player's own
# loop on the gb-c side.
add_executable(sameboy-border border_main.c)
target_link_libraries(sameboy-border PRIVATE gbsc_sameboy gb_frontend_loop)

# The player's colour correction against SameBoy's (colour_main.c).
add_executable(sameboy-colour colour_main.c)
target_link_libraries(sameboy-colour PRIVATE gbsc_sameboy gb_frontend_loop)

add_executable(sameboy-compare-empty-core main.c link_main.c gbc_side.c
  sameboy_logo.c
  "${gb_empty_core_source}")
target_link_libraries(sameboy-compare-empty-core PRIVATE gbsc_sameboy
  gb::headers gb::link gb::audio gb::sgb romtest)

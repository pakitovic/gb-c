cmake_minimum_required(VERSION 3.21)

project(gb-c
  VERSION 0.0.0
  DESCRIPTION "Portable Game Boy emulation core"
  LANGUAGES C)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(GbCompilerOptions)

# --- Core sources ---------------------------------------------------------
# The list lives in src/core/sources.mk so that CMake and a future
# Makefile.libretro share one definition. Re-run configure when it changes.
set(gb_sources_mk "${CMAKE_CURRENT_SOURCE_DIR}/src/core/sources.mk")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${gb_sources_mk}")
file(STRINGS "${gb_sources_mk}" gb_source_lines
     REGEX "^GB_CORE_SOURCES[ \t]*\\+=")
set(GB_CORE_SOURCES "")
foreach(line IN LISTS gb_source_lines)
  string(REGEX REPLACE "^GB_CORE_SOURCES[ \t]*\\+=[ \t]*" "" src "${line}")
  string(STRIP "${src}" src)
  list(APPEND GB_CORE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/core/${src}")
endforeach()

# The public API alone (include/gb/gb.h), without the core's code: for
# tools that only speak the API and link another implementation of it,
# such as gb-romtest's detectors.
add_library(gb_headers INTERFACE)
target_include_directories(gb_headers INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/include")
add_library(gb::headers ALIAS gb_headers)

if(GB_CORE_SOURCES)
  add_library(gb_core STATIC ${GB_CORE_SOURCES})
  target_link_libraries(gb_core
    PUBLIC gb_headers
    PRIVATE gb_compile_options)
  # Every last-resort hack (docs/HACKS.md) is compiled only with GB_HACKS,
  # on by default, so the core also builds without them and CI shows what
  # passes by mechanism alone (AGENTS.md, anti-hack rule 8).
  if(GB_HACKS)
    target_compile_definitions(gb_core PRIVATE GB_HACKS)
  endif()
else()
  # Phase 0 has no emulation code yet: keep the target name stable so that
  # tests and frontends can already link against it.
  add_library(gb_core INTERFACE)
  target_link_libraries(gb_core INTERFACE gb_headers)
endif()
add_library(gb::core ALIAS gb_core)

# --- Output module (outside the core) -------------------------------------
# From the mixer's inputs the core reports (gb_callbacks.audio) to host PCM:
# include/gb/gb_audio.h, docs/research/phase-8.md, D20, D28. Shared by the
# frontends and the tools; it follows the core's portability rules.
add_library(gb_audio STATIC src/audio/audio.c)
target_link_libraries(gb_audio
  PUBLIC gb_headers
  PRIVATE gb_compile_options)
add_library(gb::audio ALIAS gb_audio)

# --- Super Game Boy library (outside the core) ------------------------------
# The Super NES side of an SGB in HLE, a host of the core's ICD interface:
# include/gb/gb_sgb.h, docs/research/phase-13.md, D8, D18. It needs none of
# the core's code and follows its portability rules.
add_library(gb_sgb STATIC
  src/sgb/sgb.c src/sgb/default_border.c src/sgb/state.c src/sgb/start.c
  src/sgb/start_logo.c)
target_link_libraries(gb_sgb
  PUBLIC gb_headers
  PRIVATE gb_compile_options)
add_library(gb::sgb ALIAS gb_sgb)

# --- Link library (outside the core) ---------------------------------------
# Two consoles joined by a cable, and the session that keeps them in step:
# include/gb/gb_link.h, docs/research/phase-14.md, D6, D7. It reaches the
# cores only through gb/gb.h, so whoever links it also links a core, and
# it follows the core's portability rules.
add_library(gb_link STATIC src/link/link.c)
target_link_libraries(gb_link
  PUBLIC gb_headers
  PRIVATE gb_compile_options)
add_library(gb::link ALIAS gb_link)

# --- Four Player Adapter library (outside the core) -------------------------
# The DMG-07 with one to four consoles: include/gb/gb_dmg07.h,
# docs/research/phase-17.md, D2, D3. It shares no code with the cable, as
# the hardware shares none, and stands to the cores as it does.
add_library(gb_dmg07 STATIC src/dmg07/dmg07.c src/dmg07/state.c)
target_link_libraries(gb_dmg07
  PUBLIC gb_headers
  PRIVATE gb_compile_options)
add_library(gb::dmg07 ALIAS gb_dmg07)

# --- Game Boy Printer library (outside the core) ----------------------------
# The printer at the far end of a console's cable: include/gb/gb_printer.h,
# docs/research/phase-18.md, D2, D3. It calls nothing of the core's: its
# host joins the two.
add_library(gb_printer STATIC src/printer/printer.c src/printer/state.c)
target_link_libraries(gb_printer
  PUBLIC gb_headers
  PRIVATE gb_compile_options)
add_library(gb::printer ALIAS gb_printer)

# --- Persistence library (outside the core) ---------------------------------
# Save bytes and files between the core and the frontends:
# include/gb/gb_persist.h, docs/research/persistence-layer.md,
# docs/research/phase-9.md, D3, D15, D22. Codecs and files, a budget each;
# the codecs' row counts codec.c and sha256.c (phase-11.md, D18).
add_library(gb_persist STATIC src/persist/codec.c src/persist/sha256.c
  src/persist/file.c)
target_link_libraries(gb_persist
  PUBLIC gb_headers
  PRIVATE gb_compile_options)
if(WIN32)
  # fopen() and friends are standard C; MSVC's C4996 would turn them into
  # errors under /WX (as tools/gb-romtest). PUBLIC: the tests use them too.
  target_compile_definitions(gb_persist PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
  # fileno() and fsync() for the atomic write (src/persist/file.c).
  target_compile_definitions(gb_persist PRIVATE _POSIX_C_SOURCE=200809L)
  if(APPLE)
    # F_FULLFSYNC, which _POSIX_C_SOURCE alone hides on macOS.
    target_compile_definitions(gb_persist PRIVATE _DARWIN_C_SOURCE)
  endif()
endif()
add_library(gb::persist ALIAS gb_persist)

# --- Test assets (phase 1, D3) ----------------------------------------------
# Downloaded assets (SingleStepTests, test ROMs, SameBoy) and local ones
# (commercial ROMs, demos) are never committed (AGENTS.md, rule 10).
# Defined before tools/, since sameboy-compare fetches SameBoy too.
option(GB_DOWNLOAD_ASSETS
  "Download test assets (SingleStepTests, test ROMs, boot ROMs) at configure time" ON)

if(DEFINED ENV{GB_ASSET_CACHE_DIR})
  file(TO_CMAKE_PATH "$ENV{GB_ASSET_CACHE_DIR}" gb_default_asset_dir)
else()
  set(gb_default_asset_dir "${PROJECT_BINARY_DIR}/assets")
endif()
set(GB_ASSET_CACHE_DIR "${gb_default_asset_dir}" CACHE PATH
  "Where downloaded test assets are kept; share it between build trees")

# --- Development tools (outside the core) ---------------------------------
add_subdirectory(tools)

# --- Frontends (outside the core) -------------------------------------------
# The SDL3 frontend's loop and its headless mode (docs/research/phase-9.md,
# D12, D15). After tools/: the headless mode links the bench's input script
# and hashes.
add_subdirectory(src/frontends/sdl3)

# --- Tests ----------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

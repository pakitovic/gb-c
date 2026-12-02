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

if(GB_CORE_SOURCES)
  add_library(gb_core STATIC ${GB_CORE_SOURCES})
  target_link_libraries(gb_core PRIVATE gb_compile_options)
  target_include_directories(gb_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
else()
  # Phase 0 has no emulation code yet: keep the target name stable so that
  # tests and frontends can already link against it.
  add_library(gb_core INTERFACE)
  target_include_directories(gb_core INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
endif()
add_library(gb::core ALIAS gb_core)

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

# --- Tests ----------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

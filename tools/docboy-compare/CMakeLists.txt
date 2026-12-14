# docboy-compare: runs docboy and gb-c side by side, on demand, to see how
# docboy models a case (tools/docboy-compare/README.md). Informative only:
# SameBoy stays the reference (AGENTS.md, "Oracles and their role"), and
# docboy reproduces another DMG revision in places
# (docs/research/dmg-revisions.md). No gate test, CTest test or CI step uses
# it, so it is off by default.
option(GB_DOCBOY_COMPARE
  "Fetch docboy and build tools/docboy-compare (C++17, on demand only)" OFF)
if(NOT GB_DOCBOY_COMPARE)
  return()
endif()

# docboy is C++17. The language is enabled here only, so the default build
# never needs a C++ compiler.
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GbSameBoy) # gb_fetch_git_commit
include("${CMAKE_CURRENT_SOURCE_DIR}/docboy.cmake")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/docboy.cmake")
set(gb_docboy_dir "${GB_ASSET_CACHE_DIR}/docboy/${GB_DOCBOY_COMMIT}")
# Only src/ is checked out: docboy's tests/ (ROMs and images) would take
# about 270 MB, against about 11 MB.
gb_fetch_git_commit(docboy "${GB_DOCBOY_URL}" ${GB_DOCBOY_COMMIT}
                    "${gb_docboy_dir}" gb_docboy_status SPARSE src)
if(NOT gb_docboy_status STREQUAL "OK")
  message(WARNING "docboy ${GB_DOCBOY_COMMIT} is not available; "
                  "tools/docboy-compare is not built.")
  return()
endif()

# docboy's core and utilities, built with its own source lists
# (src/docboy/CMakeLists.txt, src/utils/CMakeLists.txt). Its top-level
# CMakeLists.txt is not used: it pulls in SDL, libpng and the frontends.
# The switches its lists read are set here, as docboy's top level would:
#   ENABLE_BOOTROM   both cores run the official boot ROM, so the
#                    comparison can start at power-on or at $0100.
#   ENABLE_CGB OFF   a DMG only.
#   ENABLE_AUDIO     docboy's default; the APU's registers are visible.
#   ENABLE_TWO_PLAYERS_MODE, ENABLE_ACCURATE_INPUT_POLLING and
#   ENABLE_RTC_SYSTEM_TIME OFF: no link cable, no random input polling,
#   no wall clock, so every run is the same.
# ENABLE_TESTS is defined as docboy's own test build defines it: it only
# records the last opcode and lets a class named Runner read the CPU's and
# the MMU's private state (docboy/common/macros.h), which docboy_side.cpp
# does. It changes no emulated behaviour.
set(ENABLE_BOOTROM ON)
set(ENABLE_CGB OFF)
set(ENABLE_AUDIO ON)
set(ENABLE_TWO_PLAYERS_MODE OFF)
set(ENABLE_ACCURATE_INPUT_POLLING OFF)
set(ENABLE_RTC_SYSTEM_TIME OFF)
set(ENABLE_DEBUGGER OFF)
set(ENABLE_DIRECT_LCD_RENDERING OFF)
add_subdirectory("${gb_docboy_dir}/src/utils" docboy-utils EXCLUDE_FROM_ALL)
add_subdirectory("${gb_docboy_dir}/src/docboy" docboy-core EXCLUDE_FROM_ALL)
foreach(target utils docboy)
  # The oracle, not code under test: its warnings are left alone and it is
  # never sanitized.
  target_compile_options(${target} PRIVATE -w)
  if(WIN32)
    target_compile_definitions(${target} PRIVATE WINDOWS)
  else()
    target_compile_definitions(${target} PRIVATE POSIX)
  endif()
endforeach()
target_compile_definitions(docboy PUBLIC ENABLE_TESTS)

# The docboy side: C++17 behind a C interface (docboy_side.h). It takes
# only compare.h's entry type from gbsc and script.h's input script from
# bench_common (linked into the executable), not their strict C warnings,
# which docboy's headers do not meet.
add_library(gbdc_docboy STATIC docboy_side.cpp)
target_include_directories(gbdc_docboy PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
  "${PROJECT_SOURCE_DIR}/tools/sameboy-compare"
  "${PROJECT_SOURCE_DIR}/tools/common")
target_compile_definitions(gbdc_docboy PRIVATE
  GBDC_DOCBOY_COMMIT="${GB_DOCBOY_COMMIT}")
target_link_libraries(gbdc_docboy PRIVATE docboy utils)

# The gb-c side is sameboy-compare's, and so are the trace entries and the
# comparator (gbsc, built on every configuration).
add_executable(docboy-compare main.c
  "${PROJECT_SOURCE_DIR}/tools/sameboy-compare/gbc_side.c")
# gbc_side.c feeds gb-c's audio callback to the output module (gb::audio),
# hands its serial bits to the cable (gb::link), its SGB side to the
# library (gb::sgb), and its input script comes
# from bench_common (tools/common/script.h).
target_link_libraries(docboy-compare PRIVATE gbdc_docboy gbsc bench_common
  gb::core gb::audio gb::link gb::sgb)
set_target_properties(docboy-compare PROPERTIES LINKER_LANGUAGE CXX)

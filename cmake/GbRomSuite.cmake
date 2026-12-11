# ROM suites: whole test suites counted ROM by ROM, beside the gates.
#
# A phase's gate lists the tests that phase must pass. A suite is the other
# way round: every ROM of a published suite (Blargg's, Mooneye's, Mealybug
# Tearoom's, GBEmulatorShootout's own modules), each with the result gb-c
# is known to give, so CI can show "Mooneye: 97 of 115" and turn red only
# when a ROM leaves its noted result (maintainer's decisions, 2026-12-11).
# The suites add no test of their own: they label the tests the lists
# already register, and name the ROMs no list can run yet.
#
#   gb_rom_suite(<suite> PATHS <source> <prefix>...)
#
# declares a suite as every ROM of those gb_rom_source()s whose path starts
# with the prefix (an empty prefix takes the whole source). From then on,
# every gb_rom_test() of such a ROM on the real core takes the label
# suite-<suite>, and gb_rom_check_suites() writes which ROM each of them
# runs to <build>/rom-suites-tests.txt, a line each (<suite> <test>
# <source>:<path>). A ROM counts once, with the best result among its
# tests: a list registers a ROM on a model only where its reference was
# verified on it (docs/research/phase-12.md, D21), but the tests older
# than the models also run a ROM on the DMG-B against another revision's
# picture (AGENTS.md, "The DMG is a DMG-B"), so a ROM that fails there and passes
# on its reference's model is a ROM gb-c passes. What a test is shows in
# its other labels and properties:
#
#   known-failure  it is registered with the result it fails with (EXPECT),
#                  so it passes while gb-c keeps failing the same way.
#   pending        its mechanism or its model has not landed in the active
#                  phase (GB_ROM_PENDING, GB_ROM_PENDING_MODELS).
#   DISABLED       a held-out test of the active phase (label held-out),
#                  or a test of a later phase: not run.
#
#   gb_rom_suite_absent(<suite> REASON no-model|no-verdict
#                       [SOURCE <source>] ROMS <path>...)
#
# names the suite's ROMs that no list registers, each with the reason, so
# they are counted and never run. They are no CTest tests: gb_rom_check_
# suites() writes them to <build>/rom-suites-absent.txt, a line each
# (<suite> <reason> <path>), which the count reads beside the tests' file:
#
#   no-model    the ROM needs a model the core does not have yet (CGB, AGB,
#               SGB). It counts in the suite's total and leaves this list
#               when its phase registers it.
#   no-verdict  the ROM is not a test with a result: a utility, a ROM the
#               suite itself only shows for information, or one that cannot
#               end. It stays out of the suite's total.
#
# With SOURCE the paths are files of that source and are checked like a
# test's ROM; without it they are names only, for ROMs gb-c does not fetch
# (a second model's run of a ROM is written <path>@<model>).
#
#   gb_rom_check_suites()
#
# is called once every list is read. Every ROM file under a suite's paths
# must be registered by a list or named by gb_rom_suite_absent(): a ROM
# nobody decided about stops the configure, and so does a ROM named absent
# that a list registers. Only verified sources are looked at; a missing
# one has no files, and its tests report skipped.

function(gb_rom_suite suite)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "PATHS")
  list(LENGTH arg_PATHS len)
  math(EXPR odd "${len} % 2")
  if(arg_UNPARSED_ARGUMENTS OR len EQUAL 0 OR odd)
    message(FATAL_ERROR "gb_rom_suite(${suite}): PATHS takes <source> "
                        "<prefix> pairs")
  endif()
  if(NOT suite MATCHES "^[a-z0-9-]+$")
    message(FATAL_ERROR "gb_rom_suite(${suite}): the name becomes a label, "
                        "so lower case, digits and hyphens only")
  endif()
  get_property(suites GLOBAL PROPERTY GB_ROM_SUITES)
  if(suite IN_LIST suites)
    message(FATAL_ERROR "gb_rom_suite(${suite}): declared twice")
  endif()
  set_property(GLOBAL APPEND PROPERTY GB_ROM_SUITES ${suite})
  # An empty prefix would vanish from a list, so the pairs are kept as
  # "<source>:<prefix>".
  set(pairs "")
  while(arg_PATHS)
    list(POP_FRONT arg_PATHS source prefix)
    list(APPEND pairs "${source}:${prefix}")
  endwhile()
  set_property(GLOBAL PROPERTY GB_ROM_SUITE_PATHS_${suite} "${pairs}")
endfunction()

# The suite a ROM of a source belongs to, or nothing.
function(_gb_rom_suite_of out source rom)
  set(${out} "" PARENT_SCOPE)
  get_property(suites GLOBAL PROPERTY GB_ROM_SUITES)
  foreach(suite IN LISTS suites)
    get_property(pairs GLOBAL PROPERTY GB_ROM_SUITE_PATHS_${suite})
    foreach(pair IN LISTS pairs)
      string(FIND "${source}:${rom}" "${pair}" at)
      if(at EQUAL 0)
        set(${out} ${suite} PARENT_SCOPE)
        return()
      endif()
    endforeach()
  endforeach()
endfunction()

# Called by gb_rom_test() for each test of the real core: sets out to the
# suite label of the test's ROM, or to nothing, and notes the ROM it runs.
function(_gb_rom_suite_label out name source rom)
  set(${out} "" PARENT_SCOPE)
  _gb_rom_suite_of(suite "${source}" "${rom}")
  if(NOT suite)
    return()
  endif()
  get_property(absent GLOBAL PROPERTY GB_ROM_SUITE_ABSENT_${suite})
  if("${source}:${rom}" IN_LIST absent)
    message(FATAL_ERROR "gb_rom_test(${name}): ${rom} is named by "
                        "gb_rom_suite_absent(${suite}); a ROM a list "
                        "registers leaves that list")
  endif()
  get_property(seen GLOBAL PROPERTY GB_ROM_SUITE_SEEN_${suite})
  if(NOT "${source}:${rom}" IN_LIST seen)
    set_property(GLOBAL APPEND PROPERTY GB_ROM_SUITE_SEEN_${suite}
      "${source}:${rom}")
  endif()
  set_property(GLOBAL APPEND PROPERTY GB_ROM_SUITE_TEST_LINES
    "${suite} ${name} ${source}:${rom}")
  set(${out} suite-${suite} PARENT_SCOPE)
endfunction()

function(gb_rom_suite_absent suite)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "REASON;SOURCE" "ROMS")
  get_property(suites GLOBAL PROPERTY GB_ROM_SUITES)
  if(NOT suite IN_LIST suites)
    message(FATAL_ERROR "gb_rom_suite_absent(${suite}): there is no "
                        "gb_rom_suite(${suite}) before it")
  endif()
  if(arg_UNPARSED_ARGUMENTS OR NOT arg_ROMS
     OR NOT "${arg_REASON}" MATCHES "^(no-model|no-verdict)$")
    message(FATAL_ERROR "gb_rom_suite_absent(${suite}): needs REASON "
                        "no-model or no-verdict, and ROMS")
  endif()
  set(root "")
  set(verified OFF)
  if(DEFINED arg_SOURCE)
    gb_rom_source_status(${arg_SOURCE} root status)
    if(NOT status)
      message(FATAL_ERROR "gb_rom_suite_absent(${suite}): there is no "
                          "gb_rom_source(${arg_SOURCE}) before it")
    endif()
    if(status STREQUAL "VERIFIED")
      set(verified ON)
    endif()
  endif()
  foreach(rom IN LISTS arg_ROMS)
    if(DEFINED arg_SOURCE)
      _gb_rom_suite_of(owner "${arg_SOURCE}" "${rom}")
      if(NOT owner STREQUAL suite)
        message(FATAL_ERROR "gb_rom_suite_absent(${suite}): ${rom} of "
                            "${arg_SOURCE} is not under the suite's paths")
      endif()
      if(verified AND NOT EXISTS "${root}/${rom}")
        message(FATAL_ERROR "gb_rom_suite_absent(${suite}): ${rom} is not "
                            "in the verified source ${arg_SOURCE}")
      endif()
      set(key "${arg_SOURCE}:${rom}")
    else()
      set(key ":${rom}")
    endif()
    get_property(seen GLOBAL PROPERTY GB_ROM_SUITE_SEEN_${suite})
    if(key IN_LIST seen)
      message(FATAL_ERROR "gb_rom_suite_absent(${suite}): ${rom} is "
                          "already registered or named")
    endif()
    set_property(GLOBAL APPEND PROPERTY GB_ROM_SUITE_SEEN_${suite} "${key}")
    set_property(GLOBAL APPEND PROPERTY GB_ROM_SUITE_ABSENT_${suite} "${key}")
    set_property(GLOBAL APPEND PROPERTY GB_ROM_SUITE_ABSENT_LINES
      "${suite} ${arg_REASON} ${rom}")
  endforeach()
endfunction()

function(gb_rom_check_suites)
  get_property(suites GLOBAL PROPERTY GB_ROM_SUITES)
  get_property(lines GLOBAL PROPERTY GB_ROM_SUITE_ABSENT_LINES)
  list(JOIN lines "\n" text)
  file(WRITE "${PROJECT_BINARY_DIR}/rom-suites-absent.txt" "${text}\n")
  get_property(lines GLOBAL PROPERTY GB_ROM_SUITE_TEST_LINES)
  list(JOIN lines "\n" text)
  file(WRITE "${PROJECT_BINARY_DIR}/rom-suites-tests.txt" "${text}\n")
  set(undecided "")
  foreach(suite IN LISTS suites)
    get_property(pairs GLOBAL PROPERTY GB_ROM_SUITE_PATHS_${suite})
    get_property(seen GLOBAL PROPERTY GB_ROM_SUITE_SEEN_${suite})
    foreach(pair IN LISTS pairs)
      string(REGEX MATCH "^([^:]+):(.*)$" matched "${pair}")
      set(source ${CMAKE_MATCH_1})
      set(prefix "${CMAKE_MATCH_2}")
      gb_rom_source_status(${source} root status)
      if(NOT status)
        message(FATAL_ERROR "gb_rom_suite(${suite}): there is no "
                            "gb_rom_source(${source})")
      endif()
      if(NOT status STREQUAL "VERIFIED")
        continue()
      endif()
      file(GLOB_RECURSE roms RELATIVE "${root}"
        "${root}/*.gb" "${root}/*.gbc")
      foreach(rom IN LISTS roms)
        string(FIND "${rom}" "${prefix}" at)
        if(at EQUAL 0 AND NOT "${source}:${rom}" IN_LIST seen)
          list(APPEND undecided "  ${suite}: ${rom} (${source})\n")
        endif()
      endforeach()
    endforeach()
  endforeach()
  if(undecided)
    list(JOIN undecided "" text)
    message(FATAL_ERROR "ROMs of a suite that no list registers and "
                        "gb_rom_suite_absent() does not name "
                        "(tests/roms/suites.cmake):\n${text}")
  endif()
endfunction()

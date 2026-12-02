# gb_rom_test(): registers one ROM test, run by gb-romtest
# (docs/research/phase-1.md, D4).
#
#   gb_rom_test(<name>
#     PHASE <n>
#     ROM <path> [SOURCE <source> | LOCAL] [SHA256 <hex>]
#     [MODEL dmg-b]
#     DETECTOR serial|mooneye-registers|memory-byte|framebuffer
#     STOP serial|ld-b-b|memory-result|frame
#     BUDGET_FRAMES <n>
#     [MEMORY ADDRESS <addr> PASS <value> [RUNNING <value>]
#             [FAIL <value>...] [SIGNATURE <addr> <byte>...]]
#     [REFERENCE <png> PALETTE <RRGGBB> <RRGGBB> <RRGGBB> <RRGGBB>]
#     [EXPECT pass|fail|timeout|hang|skipped]
#     [LABELS <label>...])
#
# PHASE is the roadmap phase whose gate needs the test. It is compared with
# GB_ACTIVE_PHASE: up to the active phase the test is registered and must
# pass; a later phase registers it DISABLED, listed by CTest as "Not Run
# (Disabled)" and never red ("D3 refined for gate criterion 2"). The test
# gets the label phase<n>, plus any LABELS.
#
# With SOURCE, ROM and REFERENCE are relative to that gb_rom_source(). When
# the source was verified, a path missing from it is a typo and stops the
# configure: gb-romtest would report it skipped, and a skip never turns
# anything red. When the source is missing, the test reports skipped.
#
# Otherwise ROM and REFERENCE paths are absolute, or relative to GB_ROM_DIR,
# where downloaded suites are unpacked. With LOCAL, ROM is relative to
# GB_LOCAL_ROMS instead: commercial ROMs and demos, provided by the
# maintainer and never downloaded, so they must name their SHA-256
# (AGENTS.md, rule 10). A missing ROM or reference makes the test report
# skipped, never fail.
#
# Every test declares its detector, stop condition and budget; nothing is
# guessed (D1, D2). PALETTE lists the colours of the reference's shades 0
# to 3 (D1). EXPECT is for gb-romtest's own self-tests: a listed ROM test
# always expects pass.

include("${CMAKE_CURRENT_LIST_DIR}/GbRomSource.cmake")

# Unpacked per build tree, outside the asset cache: unpacking the listed
# paths takes a fraction of a second, so only the archives are cached.
set(GB_ROM_DIR "${PROJECT_BINARY_DIR}/roms" CACHE PATH
  "Where downloaded test ROM suites are unpacked")

if(DEFINED ENV{GB_LOCAL_ROMS})
  file(TO_CMAKE_PATH "$ENV{GB_LOCAL_ROMS}" gb_default_local_roms)
else()
  set(gb_default_local_roms "")
endif()
set(GB_LOCAL_ROMS "${gb_default_local_roms}" CACHE PATH
  "Directory with local commercial ROMs and demos (never committed)")

function(_gb_rom_path out path root)
  if(IS_ABSOLUTE "${path}")
    set(${out} "${path}" PARENT_SCOPE)
  elseif(root STREQUAL "")
    # Unset root: a path that cannot exist, so the test reports skipped
    # and says why.
    set(${out} "GB_LOCAL_ROMS-is-not-set/${path}" PARENT_SCOPE)
  else()
    set(${out} "${root}/${path}" PARENT_SCOPE)
  endif()
endfunction()

function(gb_rom_test name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "LOCAL"
    "PHASE;ROM;SOURCE;SHA256;MODEL;DETECTOR;STOP;BUDGET_FRAMES;REFERENCE;EXPECT"
    "MEMORY;PALETTE;LABELS")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR
      "gb_rom_test(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  foreach(required PHASE ROM DETECTOR STOP BUDGET_FRAMES)
    if(NOT DEFINED arg_${required})
      message(FATAL_ERROR "gb_rom_test(${name}): ${required} is required")
    endif()
  endforeach()
  if(NOT arg_PHASE MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "gb_rom_test(${name}): PHASE must be a phase number, "
                        "got '${arg_PHASE}'")
  endif()
  if(NOT GB_ACTIVE_PHASE)
    message(FATAL_ERROR "gb_rom_test(${name}): GB_ACTIVE_PHASE is not set")
  endif()
  if(arg_LOCAL AND DEFINED arg_SOURCE)
    message(FATAL_ERROR "gb_rom_test(${name}): LOCAL and SOURCE exclude "
                        "each other")
  endif()
  if(arg_LOCAL AND NOT arg_SHA256)
    message(FATAL_ERROR "gb_rom_test(${name}): a LOCAL ROM must give its "
                        "SHA256 (AGENTS.md, rule 10)")
  endif()
  if(NOT arg_MODEL)
    set(arg_MODEL dmg-b)
  endif()

  set(root "${GB_ROM_DIR}")
  set(verified OFF)
  if(DEFINED arg_SOURCE)
    gb_rom_source_status(${arg_SOURCE} root status)
    if(NOT status)
      message(FATAL_ERROR "gb_rom_test(${name}): there is no gb_rom_source("
                          "${arg_SOURCE}) before this test")
    endif()
    if(status STREQUAL "VERIFIED")
      set(verified ON)
    endif()
  endif()

  if(arg_LOCAL)
    _gb_rom_path(rom "${arg_ROM}" "${GB_LOCAL_ROMS}")
  else()
    _gb_rom_path(rom "${arg_ROM}" "${root}")
  endif()
  if(verified)
    _gb_rom_check_in_source(${name} "${rom}" ${arg_SOURCE})
  endif()
  set(args
    --rom "${rom}" --model ${arg_MODEL}
    --detector ${arg_DETECTOR} --stop ${arg_STOP}
    --budget-frames ${arg_BUDGET_FRAMES})
  if(arg_SHA256)
    list(APPEND args --rom-sha256 ${arg_SHA256})
  endif()

  if(DEFINED arg_MEMORY)
    cmake_parse_arguments(mem "" "ADDRESS;PASS;RUNNING" "FAIL;SIGNATURE"
                          ${arg_MEMORY})
    if(mem_UNPARSED_ARGUMENTS OR NOT DEFINED mem_ADDRESS
       OR NOT DEFINED mem_PASS)
      message(FATAL_ERROR "gb_rom_test(${name}): MEMORY needs ADDRESS and "
                          "PASS, and takes RUNNING, FAIL and SIGNATURE")
    endif()
    list(APPEND args --memory-address ${mem_ADDRESS} --memory-pass ${mem_PASS})
    if(DEFINED mem_RUNNING)
      list(APPEND args --memory-running ${mem_RUNNING})
    endif()
    if(mem_FAIL)
      list(JOIN mem_FAIL "," fail_values)
      list(APPEND args --memory-fail ${fail_values})
    endif()
    if(mem_SIGNATURE)
      list(POP_FRONT mem_SIGNATURE signature_address)
      list(JOIN mem_SIGNATURE "," signature_bytes)
      list(APPEND args
        --memory-signature "${signature_address}=${signature_bytes}")
    endif()
  endif()

  if(DEFINED arg_REFERENCE)
    list(LENGTH arg_PALETTE palette_len)
    if(NOT palette_len EQUAL 4)
      message(FATAL_ERROR "gb_rom_test(${name}): REFERENCE needs a PALETTE "
                          "of four colours, shade 0 to 3")
    endif()
    _gb_rom_path(reference "${arg_REFERENCE}" "${root}")
    if(verified)
      _gb_rom_check_in_source(${name} "${reference}" ${arg_SOURCE})
    endif()
    list(JOIN arg_PALETTE "," palette)
    list(APPEND args --reference "${reference}" --palette ${palette})
  endif()

  if(arg_EXPECT)
    list(APPEND args --expect ${arg_EXPECT})
  endif()

  add_test(NAME ${name} COMMAND gb-romtest ${args})
  set_tests_properties(${name} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "phase${arg_PHASE};${arg_LABELS}")
  if(arg_PHASE GREATER GB_ACTIVE_PHASE)
    set_tests_properties(${name} PROPERTIES DISABLED TRUE)
  endif()
endfunction()

function(_gb_rom_check_in_source name path source)
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "gb_rom_test(${name}): ${path} is not in the verified "
                        "source ${source}: check the path in the test list")
  endif()
endfunction()

# gb_rom_test(): registers one ROM test, run by gb-romtest
# (docs/research/phase-1.md, D4).
#
#   gb_rom_test(<name>
#     PHASE <n>
#     ROM <path> [SOURCE <source> | LOCAL] [SHA256 <hex>]
#     [BOOT_ROM <source>]
#     [MODEL dmg-0|dmg-b|dmg-c|mgb|sgb|sgb-pal|sgb2|cgb-0|cgb-a|cgb-b|cgb-c
#            |cgb-d|cgb-e|agb-a] [MODELS <model>...]
#     DETECTOR serial|mooneye-registers|memory-byte|framebuffer|outaudio
#              |gambatte-hex|battery-ram
#     STOP serial|ld-b-b|ed|memory-result|frame
#     BUDGET_FRAMES <n>
#     [FRAMES_AFTER_STOP <n>]
#     [MEMORY ADDRESS <addr> PASS <value> [RUNNING <value>]
#             [FAIL <value>...] [SIGNATURE <addr> <byte>...]]
#     [REFERENCE <png> [REFERENCE_SOURCE <source>]
#      (PALETTE <RRGGBB> <RRGGBB> <RRGGBB> <RRGGBB> | COLOURS <replicate|gambatte>)]
#     [SOUND 0|1] [HEX <digits>] [BATTERY <dump> [BATTERY_BYTES <n>]]
#     [INPUTS <when>:<button>:press|release...]
#     [EXPECT pass|fail|timeout|hang|skipped]
#     [EMPTY_CORE] [HASHES]
#     [SECOND_ROM <path> [SECOND_SOURCE <source> | SECOND_LOCAL]
#      SECOND_DETECTOR <detector> SECOND_STOP <stop>
#      [SECOND_<keyword> ...]]
#     [LABELS <label>...])
#
# PHASE is the roadmap phase whose gate needs the test. It is compared with
# GB_ACTIVE_PHASE: up to the active phase the test is registered and must
# pass; a later phase registers it DISABLED, listed by CTest as "Not Run
# (Disabled)" and never red ("D3 refined for gate criterion 2"). The test
# gets the label phase<n>, plus any LABELS. A test that runs the real core
# (not EMPTY_CORE) also gets the label rom, so a run can select or skip the
# ROM tests as a whole (ctest -L '^rom$', ctest -LE '^rom$'; anchored,
# because a bare rom also matches the label romtest): the cross CI jobs run
# them in one preset only (.github/workflows/ci.yml, matrix.rom_preset).
# A test of the active phase also gets the label active-phase, and one named
# in GB_ROM_LONG (tests/roms/long.cmake) the label long: on pull requests
# the cross jobs skip the long tests of every phase but the active one.
#
# Pending tests (docs/research/phase-2.md, D10, applied to ROM tests when
# phase 3 became active): a test named in GB_ROM_PENDING, or whose model
# is named in GB_ROM_PENDING_MODELS, belongs to the
# active phase but its mechanism has not landed yet, so it is registered
# WILL_FAIL and is green while it fails. The change that lands the
# mechanism removes it from the list, which turns it red until it passes
# (test first). A closed phase cannot have pending tests, a held-out test
# is never pending (it is disabled instead), and gb_rom_check_pending()
# stops the configure for a pending name with no test.
#
# Held-out tests (LABELS held-out; AGENTS.md, phase cycle) of the active
# phase are registered DISABLED, so neither a local run nor CI shows their
# result while the phase is developed. Closing the phase configures with
# GB_RUN_HELD_OUT=ON to run them. Those of closed phases run as gate tests.
#
# With SOURCE, ROM and REFERENCE are relative to that gb_rom_source();
# REFERENCE_SOURCE names another one for REFERENCE, when a suite keeps its
# pictures apart from its ROMs (docboy). When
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
# BOOT_ROM names a single-file gb_rom_source() (FILE, tests/roms/bootroms.cmake)
# whose file gb-romtest loads as the boot ROM. A test that reads what the
# boot ROM leaves behind, such as the logo in VRAM, needs it
# (docs/research/phase-4.md, D9). A missing boot ROM reports skipped.
#
# Models (docs/research/phase-12.md, M6, D21). MODEL is the model the core
# is set up as, the DMG-B when not given; with a BOOT_ROM, that source is
# the model's own boot ROM. MODELS names the other models the test's
# reference was verified on: the test is registered once more for each,
# as <name>@<model>, the same run but for the model and its boot ROM.
# Where the test names a BOOT_ROM, each of those takes its model's
# (GB_BOOT_ROM_<model>, tests/roms/bootroms.cmake). These registrations
# belong to the phase that brought their model, GB_MODEL_PHASE_<model>
# (12 for the DMG-0, the DMG-C and the MGB, 13 for the three SGBs, 15 for
# the six CGBs, 16 for the AGB; docs/research/phase-13.md, D12;
# phase-15.md, D11; phase-16.md, D2),
# whatever PHASE says, with the labels
# gate and model-<model>; one named in
# GB_ROM_MODEL_HELD_OUT (tests/roms/models.cmake) is held-out instead of
# gate. They do not take the test's EXPECT, which is the verdict on its
# own model, nor its LABELS but local (a needs-hack test takes no MODELS and
# is registered apart for each model); one named in GB_ROM_MODEL_OWN is
# left to its list, which registers that name itself; a model named in
# GB_ROM_PENDING_MODELS has every gate test of its own pending. The lists
# name real models only, never the aliases dmg-a, mgl and sgb-ntsc.
#
# SECOND_ROM gives the test a second console (gb-romtest --rom2;
# docs/research/phase-14.md, D10). Its ROM, model, detector, stop
# condition, reference and input script take the first console's keywords
# with SECOND_ before each: SECOND_SOURCE, SECOND_LOCAL, SECOND_SHA256,
# SECOND_BOOT_ROM, SECOND_MODEL, SECOND_DETECTOR, SECOND_STOP,
# SECOND_FRAMES_AFTER_STOP, SECOND_MEMORY, SECOND_REFERENCE,
# SECOND_REFERENCE_SOURCE, SECOND_PALETTE, SECOND_SOUND, SECOND_HEX,
# SECOND_BATTERY, SECOND_BATTERY_BYTES and SECOND_INPUTS. The budget is
# the run's, and the test passes when both consoles pass. Such a test takes no MODELS: each console names its own.
#
# Every test declares its detector, stop condition and budget; nothing is
# guessed (D1, D2). PALETTE lists the colours of the reference's shades 0
# to 3 (D1). COLOURS takes its place for a reference of a CGB's picture,
# which is compared as 15-bit colours: it names the rule that widened each
# 5-bit channel to the picture's 8 bits, replicate for (X << 3) | (X >> 2),
# or gambatte for the mix of channels in Gambatte's own pictures
# (gb-romtest --colours; tools/gb-romtest/detect.h;
# docs/research/phase-15.md, D10). The model says which of the two a test
# takes: COLOURS on a CGB model, a PALETTE on any other. EXPECT and EMPTY_CORE are for
# gb-romtest's own self-tests: a listed ROM test expects pass, on the real
# core. The one exception is a
# held-out test of a closed phase whose failure was analysed at closing and
# kept by the maintainer's decision: it is registered EXPECT fail, with its
# reason beside it in the test list. EMPTY_CORE runs gb-romtest-empty-core,
# the phase 1 stand-in that emulates nothing.
#
# FRAMES_AFTER_STOP, with STOP ed only, lets the run draw that many whole
# frames after $ED locks the CPU and judges the last of them, for a test
# that ends before its picture is complete (gb-romtest
# --frames-after-stop; tools/gb-romtest/detect.h).
#
# SOUND is outaudio's expectation, 1 for sound and 0 for silence over the
# last frame of the budget, and HEX gambatte-hex's digits: Gambatte's
# *_outaudio<n> and *_out<hex> (tools/gb-romtest/detect.h;
# docs/research/phase-8.md, D21).
#
# BATTERY is battery-ram's dump, the cartridge's battery RAM as read back
# after a run on a real console, relative to the source as REFERENCE is.
# The comparison covers the dump, or its first BATTERY_BYTES when the dump
# is of the whole chip and the ROM writes only its start
# (tools/gb-romtest/detect.h; docs/research/phase-16.md, D6).
#
# INPUTS is the run's input script, one gb-romtest --input each: a button
# pressed or released at a clock count from the $0100 handoff, or right
# after the next ld-b-b or ld-c-c (tools/common/script.h;
# docs/research/phase-6.md, D7 and D12).
#
# HASHES adds gb-romtest --hashes: the run also prints the SHA-256 of its
# complete frames and of its audio change stream (tools/common/hashes.h;
# docs/research/phase-9.md, D20). The verdict is unchanged.
#
# ROM reports (tools/rom-report; tests/roms/reports/). A test with an
# EXPECT other than pass takes the label known-failure, and a pending one
# pending. gb_rom_write_tests(), called once every list is read, writes
# <build>/rom-tests.txt: a line for each test of the real core whose ROM
# comes from a source, with the test's name, the source, the ROM's path
# in it and the model, tab-separated. The reports find the tests of their
# rows there: a row names a ROM of a source and a model, and a test only
# to tell the subtests of one ROM apart (rtc3test).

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

# The models a test list may name, and the phase the tests of each belong
# to when MODELS registers them (the DMG-B's are their own test's).
set(GB_MODELS dmg-0 dmg-b dmg-c mgb sgb sgb-pal sgb2
  cgb-0 cgb-a cgb-b cgb-c cgb-d cgb-e agb-a)
set(GB_MODEL_PHASE_dmg-0 12)
set(GB_MODEL_PHASE_dmg-c 12)
set(GB_MODEL_PHASE_mgb 12)
set(GB_MODEL_PHASE_sgb 13)
set(GB_MODEL_PHASE_sgb-pal 13)
set(GB_MODEL_PHASE_sgb2 13)
set(GB_MODEL_PHASE_cgb-0 15)
set(GB_MODEL_PHASE_cgb-a 15)
set(GB_MODEL_PHASE_cgb-b 15)
set(GB_MODEL_PHASE_cgb-c 15)
set(GB_MODEL_PHASE_cgb-d 15)
set(GB_MODEL_PHASE_cgb-e 15)
set(GB_MODEL_PHASE_agb-a 16)
# What every tool prints when gb_init() refuses the model it was given.
set(GB_MODEL_REFUSED "the core does not run the model")

# The second console's keywords: the first's, with SECOND_ before each.
set(GB_ROM_CONSOLE_ONE ROM SOURCE SHA256 BOOT_ROM MODEL DETECTOR STOP
  FRAMES_AFTER_STOP REFERENCE REFERENCE_SOURCE COLOURS SOUND HEX
  BATTERY BATTERY_BYTES)
set(GB_ROM_CONSOLE_MULTI MEMORY PALETTE INPUTS)
list(TRANSFORM GB_ROM_CONSOLE_ONE PREPEND SECOND_
     OUTPUT_VARIABLE GB_ROM_SECOND_ONE)
list(TRANSFORM GB_ROM_CONSOLE_MULTI PREPEND SECOND_
     OUTPUT_VARIABLE GB_ROM_SECOND_MULTI)

function(gb_rom_test name)
  cmake_parse_arguments(PARSE_ARGV 1 arg
    "LOCAL;EMPTY_CORE;HASHES;SECOND_LOCAL"
    "PHASE;ROM;SOURCE;SHA256;BOOT_ROM;MODEL;DETECTOR;STOP;BUDGET_FRAMES;FRAMES_AFTER_STOP;REFERENCE;REFERENCE_SOURCE;COLOURS;EXPECT;SOUND;HEX;BATTERY;BATTERY_BYTES;${GB_ROM_SECOND_ONE}"
    "MEMORY;PALETTE;INPUTS;LABELS;MODELS;${GB_ROM_SECOND_MULTI}")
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
  if(DEFINED arg_FRAMES_AFTER_STOP AND NOT arg_STOP STREQUAL "ed")
    message(FATAL_ERROR "gb_rom_test(${name}): FRAMES_AFTER_STOP needs "
                        "STOP ed")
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
  foreach(model IN LISTS arg_MODEL arg_MODELS)
    if(NOT model IN_LIST GB_MODELS)
      message(FATAL_ERROR "gb_rom_test(${name}): '${model}' is not a model "
                          "(${GB_MODELS})")
    endif()
  endforeach()
  if(arg_MODEL IN_LIST arg_MODELS)
    message(FATAL_ERROR "gb_rom_test(${name}): MODELS repeats the test's "
                        "own model, ${arg_MODEL}")
  endif()
  if(DEFINED arg_SECOND_ROM AND (arg_MODELS OR arg_HASHES OR arg_EMPTY_CORE))
    message(FATAL_ERROR "gb_rom_test(${name}): a test with a second console "
                        "takes no MODELS, HASHES or EMPTY_CORE; each "
                        "console names its MODEL")
  endif()

  # The test itself, then one more per model of MODELS. _gb_rom_register()
  # reads this function's arg_* variables, so each round sets the few
  # that differ.
  set(base "${name}")
  _gb_rom_register(${name})
  set(own_labels "${arg_LABELS}")
  unset(arg_EXPECT)
  foreach(model IN LISTS arg_MODELS)
    if(NOT DEFINED GB_MODEL_PHASE_${model})
      message(FATAL_ERROR "gb_rom_test(${name}): MODELS names ${model}, "
                          "which has no GB_MODEL_PHASE_${model}")
    endif()
    set(arg_PHASE ${GB_MODEL_PHASE_${model}})
    set(arg_MODEL ${model})
    if(DEFINED arg_BOOT_ROM)
      set(arg_BOOT_ROM ${GB_BOOT_ROM_${model}})
    endif()
    set(arg_LABELS gate model-${model})
    if("${name}@${model}" IN_LIST GB_ROM_MODEL_OWN)
      # Registered by its list with arguments of its own (models.cmake).
      continue()
    endif()
    if("${name}@${model}" IN_LIST GB_ROM_MODEL_HELD_OUT)
      set(arg_LABELS held-out model-${model})
    endif()
    # A test that needs a hack has a verdict of its own without GB_HACKS
    # (EXPECT), which a model's registration does not inherit: its list
    # registers it apart for the model, as mealybug.cmake does.
    if("needs-hack" IN_LIST own_labels)
      message(FATAL_ERROR "gb_rom_test(${name}): a needs-hack test takes "
                          "no MODELS; register ${name}@${model} apart")
    endif()
    if("local" IN_LIST own_labels)
      list(APPEND arg_LABELS local)
    endif()
    _gb_rom_register(${name}@${model})
  endforeach()
endfunction()

# The gb-romtest arguments that describe one console, from the arg_*
# variables of its caller: a test's own, or its SECOND's.
function(_gb_rom_console_args name out)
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
    --detector ${arg_DETECTOR} --stop ${arg_STOP})
  if(arg_SHA256)
    list(APPEND args --rom-sha256 ${arg_SHA256})
  endif()
  if(DEFINED arg_BOOT_ROM)
    gb_rom_source_status(${arg_BOOT_ROM} boot_dir boot_status)
    get_property(boot_file GLOBAL PROPERTY GB_ROM_SOURCE_FILE_${arg_BOOT_ROM})
    if(NOT boot_status OR NOT boot_file)
      message(FATAL_ERROR "gb_rom_test(${name}): BOOT_ROM must name a "
                          "single-file gb_rom_source(... FILE ...), got "
                          "'${arg_BOOT_ROM}'")
    endif()
    list(APPEND args --boot-rom "${boot_dir}/${boot_file}")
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
    if(DEFINED arg_COLOURS)
      if(NOT palette_len EQUAL 0
         OR NOT arg_COLOURS MATCHES "^(replicate|gambatte)$")
        message(FATAL_ERROR "gb_rom_test(${name}): COLOURS takes the rule "
                            "replicate or gambatte, and no PALETTE beside it")
      endif()
    elseif(NOT palette_len EQUAL 4)
      message(FATAL_ERROR "gb_rom_test(${name}): REFERENCE needs a PALETTE "
                          "of four colours, shade 0 to 3, or COLOURS")
    endif()
    # The model says which: a CGB's picture is in colours and any other
    # console's in shades (docs/research/phase-15.md, D10).
    if(arg_MODEL MATCHES "^(cgb|agb)-" AND NOT DEFINED arg_COLOURS)
      message(FATAL_ERROR "gb_rom_test(${name}): a reference on the model "
                          "${arg_MODEL} is a CGB's picture and takes "
                          "COLOURS, not a PALETTE")
    elseif(DEFINED arg_COLOURS AND NOT arg_MODEL MATCHES "^(cgb|agb)-")
      message(FATAL_ERROR "gb_rom_test(${name}): COLOURS needs a CGB model, "
                          "and the model ${arg_MODEL} draws shades: it "
                          "takes a PALETTE")
    endif()
    set(reference_root "${root}")
    set(reference_verified ${verified})
    set(reference_source ${arg_SOURCE})
    if(DEFINED arg_REFERENCE_SOURCE)
      set(reference_source ${arg_REFERENCE_SOURCE})
      gb_rom_source_status(${reference_source} reference_root status)
      if(NOT status)
        message(FATAL_ERROR "gb_rom_test(${name}): there is no "
                            "gb_rom_source(${reference_source}) before this "
                            "test")
      endif()
      set(reference_verified OFF)
      if(status STREQUAL "VERIFIED")
        set(reference_verified ON)
      endif()
    endif()
    _gb_rom_path(reference "${arg_REFERENCE}" "${reference_root}")
    if(reference_verified)
      _gb_rom_check_in_source(${name} "${reference}" ${reference_source})
    endif()
    list(APPEND args --reference "${reference}")
    if(DEFINED arg_COLOURS)
      list(APPEND args --colours ${arg_COLOURS})
    else()
      list(JOIN arg_PALETTE "," palette)
      list(APPEND args --palette ${palette})
    endif()
  endif()

  if(DEFINED arg_FRAMES_AFTER_STOP)
    list(APPEND args --frames-after-stop ${arg_FRAMES_AFTER_STOP})
  endif()
  if(DEFINED arg_SOUND)
    list(APPEND args --sound ${arg_SOUND})
  endif()
  if(DEFINED arg_HEX)
    list(APPEND args --hex ${arg_HEX})
  endif()
  if(DEFINED arg_BATTERY)
    _gb_rom_path(battery "${arg_BATTERY}" "${root}")
    if(verified)
      _gb_rom_check_in_source(${name} "${battery}" ${arg_SOURCE})
    endif()
    list(APPEND args --battery "${battery}")
  endif()
  if(DEFINED arg_BATTERY_BYTES)
    list(APPEND args --battery-bytes ${arg_BATTERY_BYTES})
  endif()

  foreach(input IN LISTS arg_INPUTS)
    list(APPEND args --input ${input})
  endforeach()

  set(${out} ${args} PARENT_SCOPE)
endfunction()

# The second console's arguments: the SECOND_ keywords, read as the
# test's own are, with --rom2 in place of --rom.
function(_gb_rom_second_args name out)
  foreach(key IN LISTS GB_ROM_CONSOLE_ONE GB_ROM_CONSOLE_MULTI ITEMS LOCAL)
    if(DEFINED arg_SECOND_${key})
      set(arg_${key} "${arg_SECOND_${key}}")
    else()
      unset(arg_${key})
    endif()
  endforeach()
  foreach(required DETECTOR STOP)
    if(NOT DEFINED arg_${required})
      message(FATAL_ERROR "gb_rom_test(${name}): the second console needs "
                          "SECOND_${required}")
    endif()
  endforeach()
  if(arg_LOCAL AND (DEFINED arg_SOURCE OR NOT arg_SHA256))
    message(FATAL_ERROR "gb_rom_test(${name}): SECOND_LOCAL takes no "
                        "SECOND_SOURCE and must give its SECOND_SHA256 "
                        "(AGENTS.md, rule 10)")
  endif()
  if(NOT arg_MODEL)
    set(arg_MODEL dmg-b)
  endif()
  if(NOT arg_MODEL IN_LIST GB_MODELS)
    message(FATAL_ERROR "gb_rom_test(${name}): SECOND_MODEL '${arg_MODEL}' "
                        "is not a model (${GB_MODELS})")
  endif()
  if(DEFINED arg_FRAMES_AFTER_STOP AND NOT arg_STOP STREQUAL "ed")
    message(FATAL_ERROR "gb_rom_test(${name}): SECOND_FRAMES_AFTER_STOP "
                        "needs SECOND_STOP ed")
  endif()
  _gb_rom_console_args(${name} args)
  list(POP_FRONT args)
  set(${out} --rom2 ${args} PARENT_SCOPE)
endfunction()

# gb_phase_labels(<out> <phase>): the labels that say which phase a test
# belongs to, phase<n> and, while that phase is the active one,
# active-phase. A list that registers a test with add_test() takes them from
# here, so that the label leaves the test when its phase closes
# (gb_rom_check_active_phase()).
function(gb_phase_labels out phase)
  set(labels phase${phase})
  if(phase EQUAL GB_ACTIVE_PHASE)
    list(APPEND labels active-phase)
  endif()
  set(${out} "${labels}" PARENT_SCOPE)
endfunction()

# Registers one test of gb_rom_test(), whose arg_* variables and base (the
# name GB_ROM_LONG knows the run by) it reads from its caller.
function(_gb_rom_register name)
  _gb_rom_console_args(${name} args)
  list(APPEND args --budget-frames ${arg_BUDGET_FRAMES})
  if(DEFINED arg_SECOND_ROM)
    _gb_rom_second_args(${name} second)
    list(APPEND args ${second})
  endif()

  if(arg_EXPECT)
    list(APPEND args --expect ${arg_EXPECT})
  endif()
  if(arg_HASHES)
    list(APPEND args --hashes)
  endif()

  set(tool gb-romtest)
  gb_phase_labels(phase_labels ${arg_PHASE})
  set(labels ${phase_labels} rom ${arg_LABELS})
  if(base IN_LIST GB_ROM_LONG)
    list(APPEND labels long)
  endif()
  if(arg_EMPTY_CORE)
    set(tool gb-romtest-empty-core)
    list(REMOVE_ITEM labels rom)
  else()
    # The reports' list of tests, and the label of a test registered
    # with the result it fails with (tools/rom-report).
    if(DEFINED arg_SOURCE)
      set_property(GLOBAL APPEND PROPERTY GB_ROM_TEST_LINES
        "${name}\t${arg_SOURCE}\t${arg_ROM}\t${arg_MODEL}")
    endif()
    if(arg_EXPECT AND NOT arg_EXPECT STREQUAL "pass")
      list(APPEND labels known-failure)
    endif()
  endif()
  add_test(NAME ${name} COMMAND ${tool} ${args})
  set_tests_properties(${name} PROPERTIES
    SKIP_RETURN_CODE 77
    LABELS "${labels}")
  if(arg_PHASE GREATER GB_ACTIVE_PHASE)
    set_tests_properties(${name} PROPERTIES DISABLED TRUE)
  endif()

  set(held_out OFF)
  if("held-out" IN_LIST arg_LABELS)
    set(held_out ON)
  endif()
  set(pending OFF)
  if(name IN_LIST GB_ROM_PENDING)
    set(pending ON)
  elseif(arg_MODEL IN_LIST GB_ROM_PENDING_MODELS AND NOT held_out
         AND NOT arg_EMPTY_CORE)
    # Its model is not in the core yet: every test of it is pending.
    set(pending ON)
  endif()
  if(pending)
    if(arg_PHASE LESS GB_ACTIVE_PHASE)
      message(FATAL_ERROR "gb_rom_test(${name}): a test of a closed phase "
                          "cannot be pending (GB_ROM_PENDING)")
    endif()
    if(held_out)
      message(FATAL_ERROR "gb_rom_test(${name}): a held-out test cannot be "
                          "pending (GB_ROM_PENDING); it is disabled instead")
    endif()
    set_property(TEST ${name} APPEND PROPERTY LABELS pending)
    if(name IN_LIST GB_ROM_PENDING)
      set_tests_properties(${name} PROPERTIES WILL_FAIL TRUE)
    else()
      # Pending by model: it passes only on the core's refusal of the
      # model, so a usage error, a crash or a hang stays red.
      set_tests_properties(${name} PROPERTIES
        PASS_REGULAR_EXPRESSION "${GB_MODEL_REFUSED}")
    endif()
  endif()
  if(held_out AND arg_PHASE EQUAL GB_ACTIVE_PHASE AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(${name} PROPERTIES DISABLED TRUE)
  endif()
endfunction()

# gb_rom_write_tests(): called once every list is read. Writes the list of
# tests the ROM reports read (see "ROM reports" above).
function(gb_rom_write_tests)
  get_property(lines GLOBAL PROPERTY GB_ROM_TEST_LINES)
  list(JOIN lines "\n" text)
  file(WRITE "${PROJECT_BINARY_DIR}/rom-tests.txt" "${text}\n")
endfunction()

# gb_rom_check_pending(): called once every list is read. A name in
# GB_ROM_PENDING with no test is a typo, or a test whose mechanism landed
# while its name stayed behind; either way the list no longer says what is
# pending.
function(gb_rom_check_pending)
  foreach(name IN LISTS GB_ROM_PENDING)
    if(NOT TEST ${name})
      message(FATAL_ERROR "${name} is pending but there is no gb_rom_test() "
                          "with that name (GB_ROM_PENDING)")
    endif()
  endforeach()
endfunction()

# gb_rom_check_models(): called once every list is read. A name in
# GB_ROM_MODEL_HELD_OUT with no test is a typo, or a test whose MODELS
# changed while its name stayed behind (tests/roms/models.cmake); a model
# in GB_ROM_PENDING_MODELS must be one of GB_MODELS.
function(gb_rom_check_models)
  foreach(name IN LISTS GB_ROM_MODEL_HELD_OUT)
    if(NOT TEST ${name})
      message(FATAL_ERROR "${name} is held-out but there is no gb_rom_test() "
                          "with that name (GB_ROM_MODEL_HELD_OUT)")
    endif()
  endforeach()
  foreach(name IN LISTS GB_ROM_MODEL_OWN)
    if(NOT TEST ${name})
      message(FATAL_ERROR "${name} is left to its list but there is no "
                          "gb_rom_test() with that name (GB_ROM_MODEL_OWN)")
    endif()
  endforeach()
  foreach(model IN LISTS GB_ROM_PENDING_MODELS)
    if(NOT model IN_LIST GB_MODELS)
      message(FATAL_ERROR "'${model}' is pending but is not a model "
                          "(GB_ROM_PENDING_MODELS)")
    endif()
  endforeach()
endfunction()

# gb_rom_check_long(): called once every list is read. A name in
# GB_ROM_LONG with no test is a typo, or a test renamed or removed while its
# name stayed behind (tests/roms/long.cmake).
function(gb_rom_check_long)
  foreach(name IN LISTS GB_ROM_LONG)
    if(NOT TEST ${name})
      message(FATAL_ERROR "${name} is long but there is no gb_rom_test() "
                          "with that name (GB_ROM_LONG)")
    endif()
  endforeach()
endfunction()

# gb_rom_check_active_phase(): called once every list is read. The label
# active-phase must be on every ROM test of the active phase and on no test
# of another one, or the CI jobs that select by it run the wrong tests
# (.github/workflows/ci.yml, matrix.more_tests): a list that wrote it by
# hand kept 26 ROM tests of phases 13 to 17 in phase 18's job (review of PR
# #370, N1).
#
# GB_ROM_ACTIVE_TESTS, in the cache, is the number of ROM tests of the
# active phase that Clang's sanitizer job of the fast tier runs, outside
# docboy's and Gambatte's CGB ones: the filter of its more_tests
# (.github/ci-matrix.json), which gb_rom_source_verifies_sha256 compares.
# A disabled test, as a held-out one is, does not count, since CTest's
# --no-tests=error does not count it either. It is 0 from the start of a
# phase until its first ROM test that runs, when the job rightly runs none.
function(gb_rom_check_active_phase)
  set(active 0)
  get_property(tests DIRECTORY PROPERTY TESTS)
  foreach(name IN LISTS tests)
    get_property(labels TEST ${name} PROPERTY LABELS)
    if("active-phase" IN_LIST labels)
      if(NOT "phase${GB_ACTIVE_PHASE}" IN_LIST labels)
        message(FATAL_ERROR "${name} has the label active-phase but is not "
                            "of phase ${GB_ACTIVE_PHASE}: take its labels "
                            "from gb_phase_labels()")
      endif()
      get_property(disabled TEST ${name} PROPERTY DISABLED)
      if("rom" IN_LIST labels AND NOT disabled
         AND NOT name MATCHES "docboy|gambatte-cgb")
        math(EXPR active "${active} + 1")
      endif()
    elseif("rom" IN_LIST labels
           AND "phase${GB_ACTIVE_PHASE}" IN_LIST labels)
      message(FATAL_ERROR "${name} is a ROM test of the active phase without "
                          "the label active-phase: take its labels from "
                          "gb_phase_labels()")
    endif()
  endforeach()
  set(GB_ROM_ACTIVE_TESTS ${active} CACHE INTERNAL
    "ROM tests of the active phase that Clang's sanitizers run")
endfunction()

function(_gb_rom_check_in_source name path source)
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "gb_rom_test(${name}): ${path} is not in the verified "
                        "source ${source}: check the path in the test list")
  endif()
endfunction()

# gb_state_test(): registers the save-state round trip of one ROM
# (docs/research/phase-11.md, D22; docs/ROADMAP.md, phase 11, first gate
# criterion).
#
#   gb_state_test(<name>
#     PHASE <n>
#     ROM <path> SOURCE <source> | ROM <file> LOCAL SHA256 <hex>
#     [BOOT_ROM <source>] [MODEL <model>, one of GB_MODELS]
#     BUDGET_FRAMES <n>
#     [INPUTS <when>:<button>:press|release...] [INPUT_FILE <file>]
#     [HEADLESS_AT <frame>]
#     [STATE_SHA256 <hex>]
#     [LABELS <label>...])
#
# One test, run by tests/cmake/compare_state.cmake, makes two runs with
# the same boot ROM, budget and input script, and fails unless they print
# the same frames and audio digests:
#
#   gb-romtest --hashes, the run that is never cut; with STATE_SHA256,
#     the state where it ends must have that SHA-256 (--state-sha256),
#     committed for each gate ROM so that every CI target checks a state
#     holds the same bytes whatever its byte order and data model (M3;
#     docs/ROADMAP.md, phase 11, second gate criterion). A change to what a
#     state holds raises the format version and these digests together
#     (D8), but one that changes the length of a CGB's state alone, whose
#     length refuses the older one and whose digests alone change
#     (docs/research/phase-15.md, "Step 21: the repeated frame").
#   gb-romtest --state-every 7919 --scramble 0xA5,0x00,0x5A,0xFF: a state
#     saved after every 7,919th instruction and loaded into the same core
#     filled, but for what a state leaves out (tests/harness/scramble.h),
#     with $A5, $00, $5A and $FF at successive cuts. $A5 and $5A flip every
#     bit both ways; $00 and $FF catch a forgotten flag read as zero or not
#     zero (maintainer's decision, 2026-12-10, on the review of PR #158,
#     S1; docs/research/phase-11.md, D22).
#
# With HEADLESS_AT, a second test, <name>-headless, makes two runs of the
# SDL3 frontend's headless mode: the first saves a state file once that
# many frames have run and prints the digests of what follows, the second,
# a new process, starts from the file and must print those digests. It
# proves the file and a fresh core, with no garbage, which a separate
# process cannot pour in through the public API (D22). It is a test of its
# own because its options come with the frontend (D16, fourth step), two
# steps after the serialiser that lets the gb-romtest round trip pass, and
# each leaves the pending list (GB_ROM_PENDING) with its own step.
#
# 7,919 is prime, so the cuts fall at many points of a frame, in every PPU
# mode. They seldom fall inside an OAM DMA, a HALT or a STOP, where test
# ROMs spend few instructions (the CPU waits out a DMA in HRAM): those are
# left to unit tests that cut at every M-cycle of them (review of PR #158,
# S2). gb-romtest runs with --stop frame, so every
# run covers the whole budget; the ROM's own gb_rom_test() judges it. ROM,
# SOURCE, LOCAL, SHA256, BOOT_ROM, PHASE and LABELS read as in
# gb_rom_test() (cmake/GbRomTest.cmake), held-out, GB_ROM_LONG and
# GB_ROM_PENDING included; a missing ROM or boot ROM reports skipped.
# INPUT_FILE adds the inputs of a sameboy-compare script file, one
# WHEN:BUTTON:ACTION per line, '#' starting a comment (tests/sameboy-
# compare/scripts/), so a local ROM is played as its frame comparison
# plays it. A local ROM is not run through the headless mode, which takes
# no SHA-256.
#
# MODEL is the model both programs set the core up as (--model), the
# DMG-B when not given; BOOT_ROM is then that model's boot ROM. A test of
# a model named in GB_ROM_PENDING_MODELS is pending, as in gb_rom_test()
# (docs/research/phase-12.md, D14; tests/roms/models.cmake).
# On an SGB model the state is the core's and its host's, the Super Game
# Boy library's (docs/research/phase-13.md, D15; tests/roms/state.cmake).

set(GB_STATE_EVERY 7919)

function(gb_state_test name)
  set(one_value PHASE ROM SOURCE SHA256 BOOT_ROM BUDGET_FRAMES HEADLESS_AT
                INPUT_FILE STATE_SHA256 MODEL)
  cmake_parse_arguments(PARSE_ARGV 1 arg "LOCAL" "${one_value}"
    "INPUTS;LABELS")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR
      "gb_state_test(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  foreach(required PHASE ROM BUDGET_FRAMES)
    if(NOT DEFINED arg_${required})
      message(FATAL_ERROR "gb_state_test(${name}): ${required} is required")
    endif()
  endforeach()
  if((arg_LOCAL AND DEFINED arg_SOURCE)
     OR (NOT arg_LOCAL AND NOT DEFINED arg_SOURCE))
    message(FATAL_ERROR "gb_state_test(${name}): give SOURCE or LOCAL")
  endif()
  if(arg_LOCAL AND (NOT arg_SHA256 OR DEFINED arg_HEADLESS_AT))
    message(FATAL_ERROR "gb_state_test(${name}): a LOCAL ROM gives its "
                        "SHA256 (AGENTS.md, rule 10) and takes no "
                        "HEADLESS_AT")
  endif()
  if(DEFINED arg_HEADLESS_AT AND NOT arg_HEADLESS_AT LESS arg_BUDGET_FRAMES)
    message(FATAL_ERROR "gb_state_test(${name}): HEADLESS_AT must be below "
                        "BUDGET_FRAMES")
  endif()

  if(arg_LOCAL)
    _gb_rom_path(rom "${arg_ROM}" "${GB_LOCAL_ROMS}")
  else()
    gb_rom_source_status(${arg_SOURCE} root status)
    if(NOT status)
      message(FATAL_ERROR "gb_state_test(${name}): there is no "
                          "gb_rom_source(${arg_SOURCE}) before this test")
    endif()
    _gb_rom_path(rom "${arg_ROM}" "${root}")
    if(status STREQUAL "VERIFIED")
      _gb_rom_check_in_source(${name} "${rom}" ${arg_SOURCE})
    endif()
  endif()

  set(run_args --rom "${rom}" --budget-frames ${arg_BUDGET_FRAMES})
  if(NOT arg_MODEL)
    set(arg_MODEL dmg-b)
  elseif(NOT arg_MODEL IN_LIST GB_MODELS)
    message(FATAL_ERROR "gb_state_test(${name}): '${arg_MODEL}' is not a "
                        "model (${GB_MODELS})")
  else()
    list(APPEND run_args --model ${arg_MODEL})
  endif()
  if(arg_SHA256)
    list(APPEND run_args --rom-sha256 ${arg_SHA256})
  endif()
  if(DEFINED arg_BOOT_ROM)
    gb_rom_source_status(${arg_BOOT_ROM} boot_dir boot_status)
    get_property(boot_file GLOBAL PROPERTY GB_ROM_SOURCE_FILE_${arg_BOOT_ROM})
    if(NOT boot_status OR NOT boot_file)
      message(FATAL_ERROR "gb_state_test(${name}): BOOT_ROM must name a "
                          "single-file gb_rom_source(... FILE ...)")
    endif()
    list(APPEND run_args --boot-rom "${boot_dir}/${boot_file}")
  endif()
  if(DEFINED arg_INPUT_FILE)
    file(STRINGS "${arg_INPUT_FILE}" lines)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
      "${arg_INPUT_FILE}")
    foreach(line IN LISTS lines)
      string(STRIP "${line}" line)
      if(NOT line STREQUAL "" AND NOT line MATCHES "^#")
        list(APPEND arg_INPUTS "${line}")
      endif()
    endforeach()
  endif()
  foreach(input IN LISTS arg_INPUTS)
    list(APPEND run_args --input ${input})
  endforeach()

  # Lists travel to the script with | for ;.
  string(REPLACE ";" "|" run_args "${run_args}")
  string(REPLACE ";" "|" emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")

  set(labels phase${arg_PHASE} rom state ${arg_LABELS})
  if(arg_PHASE EQUAL GB_ACTIVE_PHASE)
    list(APPEND labels active-phase)
  endif()
  if(name IN_LIST GB_ROM_LONG)
    list(APPEND labels long)
  endif()
  set(held_out OFF)
  if("held-out" IN_LIST arg_LABELS)
    set(held_out ON)
  endif()

  set(common_args
    "-DEMULATOR=${emulator}"
    "-DRUN_ARGS=${run_args}")
  set(state_args)
  if(DEFINED arg_STATE_SHA256)
    set(state_args "-DSTATE_SHA256=${arg_STATE_SHA256}")
  endif()
  add_test(NAME ${name}
    COMMAND "${CMAKE_COMMAND}"
            "-DROMTEST=$<TARGET_FILE:gb-romtest>"
            "-DSTATE_EVERY=${GB_STATE_EVERY}"
            ${state_args}
            ${common_args}
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/compare_state.cmake")
  _gb_state_test_properties(${name})
  if(DEFINED arg_HEADLESS_AT)
    add_test(NAME ${name}-headless
      COMMAND "${CMAKE_COMMAND}"
              "-DHEADLESS=$<TARGET_FILE:gb-headless>"
              "-DHEADLESS_AT=${arg_HEADLESS_AT}"
              "-DSTATE_FILE=${CMAKE_CURRENT_BINARY_DIR}/state/${name}.state"
              ${common_args}
              -P "${PROJECT_SOURCE_DIR}/tests/cmake/compare_state.cmake")
    _gb_state_test_properties(${name}-headless)
  endif()
endfunction()

# The properties both tests of a gb_state_test() take; reads the caller's
# labels, held_out, arg_PHASE and arg_MODEL.
macro(_gb_state_test_properties test)
  set_tests_properties(${test} PROPERTIES
    LABELS "${labels}"
    SKIP_REGULAR_EXPRESSION "skipped: ")
  if(arg_PHASE GREATER GB_ACTIVE_PHASE)
    set_tests_properties(${test} PROPERTIES DISABLED TRUE)
  endif()
  if(${test} IN_LIST GB_ROM_PENDING
     OR (arg_MODEL IN_LIST GB_ROM_PENDING_MODELS AND NOT held_out))
    if(arg_PHASE LESS GB_ACTIVE_PHASE)
      message(FATAL_ERROR "gb_state_test(${test}): a test of a closed phase "
                          "cannot be pending (GB_ROM_PENDING)")
    endif()
    if(held_out)
      message(FATAL_ERROR "gb_state_test(${test}): a held-out test cannot be "
                          "pending (GB_ROM_PENDING); it is disabled instead")
    endif()
    if(${test} IN_LIST GB_ROM_PENDING)
      set_tests_properties(${test} PROPERTIES WILL_FAIL TRUE)
    else()
      # Pending by model: only the core's refusal passes it.
      set_tests_properties(${test} PROPERTIES
        PASS_REGULAR_EXPRESSION "${GB_MODEL_REFUSED}")
    endif()
  endif()
  if(held_out AND arg_PHASE EQUAL GB_ACTIVE_PHASE AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(${test} PROPERTIES DISABLED TRUE)
  endif()
endmacro()

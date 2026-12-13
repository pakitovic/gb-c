# gb_headless_test(): registers the phase 9 hash comparisons of one ROM
# (docs/research/phase-9.md, D8, D20, D21).
#
#   gb_headless_test(<name>
#     PHASE <n>
#     ROM <path> SOURCE <source>
#     [BOOT_ROM <source>] [MODEL dmg-0|dmg-b|dmg-c|mgb|sgb|sgb-pal|sgb2]
#     BUDGET_FRAMES <n>
#     [INPUTS <when>:<button>:press|release...]
#     [LABELS <label>...])
#
# One test, run by tests/cmake/compare_hashes.cmake, makes three runs with
# the same boot ROM, budget and input script, which must print the same
# frames and audio digests:
#
#   gb-romtest --hashes
#   the SDL3 frontend's headless mode (gb-headless): gate, first criterion
#   the headless mode again, going back through its rewind buffer once two
#   thirds of the budget have run, by 120 frames or as many as have run,
#   and replaying: gate, second criterion
#
# One test rather than two keeps gb-romtest to one run per ROM, which the
# QEMU jobs feel (tests/roms/long.cmake).
#
# gb-romtest runs with --stop frame, so both programs run the whole budget
# (the headless mode has no stop condition), and its verdict is not read:
# the ROM's own gb_rom_test() judges it. ROM, SOURCE, BOOT_ROM, PHASE and
# LABELS read as in gb_rom_test() (cmake/GbRomTest.cmake), held-out and
# GB_ROM_LONG included; a missing ROM or boot ROM reports skipped. MODEL is
# the model both programs set the core up as (--model), the DMG-B when not
# given; BOOT_ROM is then that model's boot ROM (docs/research/phase-12.md,
# D23).

function(gb_headless_test name)
  cmake_parse_arguments(PARSE_ARGV 1 arg ""
    "PHASE;ROM;SOURCE;BOOT_ROM;BUDGET_FRAMES;MODEL" "INPUTS;LABELS")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR
      "gb_headless_test(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  foreach(required PHASE ROM SOURCE BUDGET_FRAMES)
    if(NOT DEFINED arg_${required})
      message(FATAL_ERROR "gb_headless_test(${name}): ${required} is required")
    endif()
  endforeach()

  gb_rom_source_status(${arg_SOURCE} root status)
  if(NOT status)
    message(FATAL_ERROR "gb_headless_test(${name}): there is no "
                        "gb_rom_source(${arg_SOURCE}) before this test")
  endif()
  _gb_rom_path(rom "${arg_ROM}" "${root}")
  if(status STREQUAL "VERIFIED")
    _gb_rom_check_in_source(${name} "${rom}" ${arg_SOURCE})
  endif()

  set(run_args --rom "${rom}" --budget-frames ${arg_BUDGET_FRAMES})
  if(DEFINED arg_BOOT_ROM)
    gb_rom_source_status(${arg_BOOT_ROM} boot_dir boot_status)
    get_property(boot_file GLOBAL PROPERTY GB_ROM_SOURCE_FILE_${arg_BOOT_ROM})
    if(NOT boot_status OR NOT boot_file)
      message(FATAL_ERROR "gb_headless_test(${name}): BOOT_ROM must name a "
                          "single-file gb_rom_source(... FILE ...)")
    endif()
    list(APPEND run_args --boot-rom "${boot_dir}/${boot_file}")
  endif()
  if(DEFINED arg_MODEL)
    if(NOT arg_MODEL IN_LIST GB_MODELS)
      message(FATAL_ERROR "gb_headless_test(${name}): '${arg_MODEL}' is not "
                          "a model (${GB_MODELS})")
    endif()
    list(APPEND run_args --model ${arg_MODEL})
  endif()
  foreach(input IN LISTS arg_INPUTS)
    list(APPEND run_args --input ${input})
  endforeach()

  math(EXPR rewind_at "${arg_BUDGET_FRAMES} * 2 / 3")
  set(rewind_frames 120)
  if(rewind_at LESS rewind_frames)
    set(rewind_frames ${rewind_at})
  endif()

  # Lists travel to the script with | for ;.
  string(REPLACE ";" "|" run_args "${run_args}")
  string(REPLACE ";" "|" emulator "${CMAKE_CROSSCOMPILING_EMULATOR}")

  set(labels phase${arg_PHASE} rom ${arg_LABELS})
  if(arg_PHASE EQUAL GB_ACTIVE_PHASE)
    list(APPEND labels active-phase)
  endif()
  set(held_out OFF)
  if("held-out" IN_LIST arg_LABELS)
    set(held_out ON)
  endif()

  set(rewind_args "--rewind-at|${rewind_at}|--rewind-frames|${rewind_frames}")
  add_test(NAME ${name}
    COMMAND "${CMAKE_COMMAND}"
            "-DROMTEST=$<TARGET_FILE:gb-romtest>"
            "-DHEADLESS=$<TARGET_FILE:gb-headless>"
            "-DEMULATOR=${emulator}"
            "-DRUN_ARGS=${run_args}"
            "-DREWIND_ARGS=${rewind_args}"
            -P "${PROJECT_SOURCE_DIR}/tests/cmake/compare_hashes.cmake")
  if(name IN_LIST GB_ROM_LONG)
    list(APPEND labels long)
  endif()
  set_tests_properties(${name} PROPERTIES
    LABELS "${labels}"
    SKIP_REGULAR_EXPRESSION "skipped: ")
  if(arg_PHASE GREATER GB_ACTIVE_PHASE)
    set_tests_properties(${name} PROPERTIES DISABLED TRUE)
  endif()
  if(held_out AND arg_PHASE EQUAL GB_ACTIVE_PHASE AND NOT GB_RUN_HELD_OUT)
    set_tests_properties(${name} PROPERTIES DISABLED TRUE)
  endif()
endfunction()

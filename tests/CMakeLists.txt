# Minimal in-house harness: no external dependencies.
add_library(gbt STATIC harness/gbt.c)
target_include_directories(gbt PUBLIC harness)
target_link_libraries(gbt PUBLIC gb_compile_options)

# gb_add_test(<name> <source>...): one executable per test file, run by CTest.
function(gb_add_test name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE gbt gb::core)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

# --- Unit tests -----------------------------------------------------------
gb_add_test(test_empty unit/test_empty.c)
gb_add_test(test_api_contract unit/test_api_contract.c)

if(GB_C_STANDARD STREQUAL "17")
  set(gb_expected_stdc_version 201710L)
else()
  set(gb_expected_stdc_version 201112L)
endif()
gb_add_test(test_build_mode unit/test_build_mode.c)
target_compile_definitions(test_build_mode PRIVATE
  GB_EXPECTED_STDC_VERSION=${gb_expected_stdc_version})

# Byte-order canary: only when the build states which byte order it expects
# (CI does). Proves the tests really run on the intended machine, e.g. that
# the s390x job executes big-endian code under QEMU.
if(GB_EXPECTED_BYTE_ORDER)
  if(GB_EXPECTED_BYTE_ORDER STREQUAL "BIG_ENDIAN")
    set(gb_expect_big_endian 1)
  elseif(GB_EXPECTED_BYTE_ORDER STREQUAL "LITTLE_ENDIAN")
    set(gb_expect_big_endian 0)
  else()
    message(FATAL_ERROR "GB_EXPECTED_BYTE_ORDER must be BIG_ENDIAN or "
                        "LITTLE_ENDIAN, got '${GB_EXPECTED_BYTE_ORDER}'")
  endif()
  gb_add_test(test_byte_order unit/test_byte_order.c)
  target_compile_definitions(test_byte_order PRIVATE
    GB_EXPECT_BIG_ENDIAN=${gb_expect_big_endian})
endif()

# Data-model canary: only when the build states which C data model and
# plain-char signedness it expects (CI does, per job). Proves each job really
# builds for the int/long/pointer widths it was added to cover.
set(gb_data_model_defs "")
if(GB_EXPECTED_DATA_MODEL)
  if(GB_EXPECTED_DATA_MODEL STREQUAL "LP64")
    list(APPEND gb_data_model_defs
      GB_EXPECT_INT_BITS=32u GB_EXPECT_LONG_BITS=64u GB_EXPECT_POINTER_BITS=64u)
  elseif(GB_EXPECTED_DATA_MODEL STREQUAL "ILP32")
    list(APPEND gb_data_model_defs
      GB_EXPECT_INT_BITS=32u GB_EXPECT_LONG_BITS=32u GB_EXPECT_POINTER_BITS=32u)
  elseif(GB_EXPECTED_DATA_MODEL STREQUAL "LLP64")
    list(APPEND gb_data_model_defs
      GB_EXPECT_INT_BITS=32u GB_EXPECT_LONG_BITS=32u GB_EXPECT_POINTER_BITS=64u)
  else()
    message(FATAL_ERROR "GB_EXPECTED_DATA_MODEL must be LP64, ILP32 or "
                        "LLP64, got '${GB_EXPECTED_DATA_MODEL}'")
  endif()
endif()
if(GB_EXPECTED_CHAR_SIGN)
  if(GB_EXPECTED_CHAR_SIGN STREQUAL "SIGNED")
    list(APPEND gb_data_model_defs GB_EXPECT_CHAR_SIGNED=1)
  elseif(GB_EXPECTED_CHAR_SIGN STREQUAL "UNSIGNED")
    list(APPEND gb_data_model_defs GB_EXPECT_CHAR_SIGNED=0)
  else()
    message(FATAL_ERROR "GB_EXPECTED_CHAR_SIGN must be SIGNED or UNSIGNED, "
                        "got '${GB_EXPECTED_CHAR_SIGN}'")
  endif()
endif()
if(gb_data_model_defs)
  gb_add_test(test_data_model unit/test_data_model.c)
  target_compile_definitions(test_data_model PRIVATE ${gb_data_model_defs})
endif()

# CPU control (docs/research/phase-2.md, D2): interrupt dispatch, EI, DI,
# RETI, HALT, the HALT bug, STOP (phase-6.md, M5, M7) and illegal opcodes,
# which SingleStepTests does not cover. The CPU is linked with the test's
# own fake memory, which owns IE and IF (D3), as the SingleStepTests runner
# links it with its flat machine (src/core/cpu.h).
add_executable(test_cpu_control unit/test_cpu_control.c
  "${PROJECT_SOURCE_DIR}/src/core/cpu.c")
target_include_directories(test_cpu_control PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
target_link_libraries(test_cpu_control PRIVATE gbt)
add_test(NAME test_cpu_control COMMAND test_cpu_control)
set_tests_properties(test_cpu_control PROPERTIES LABELS "phase2;cpu")

# The core behind gb.h (docs/research/phase-3.md): lifecycle, execution and
# the memory map, on synthetic ROMs.
gb_add_test(test_core unit/test_core.c)
set_tests_properties(test_core PROPERTIES LABELS "phase3;core")

# MBC1 on the cartridge unit itself (phase-3.md, M5): links the core and
# reads its private header, as test_cpu_control reads cpu.h.
gb_add_test(test_mbc1 unit/test_mbc1.c)
target_include_directories(test_mbc1 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_mbc1 PROPERTIES LABELS "phase3;core")

# The save-state round trip's scrambler (docs/research/phase-11.md, D22):
# it pours its pattern into every emulated field and keeps what a state
# leaves out (M2).
gb_add_test(test_scramble unit/test_scramble.c)
target_include_directories(test_scramble PRIVATE
  "${PROJECT_SOURCE_DIR}/src/core")
target_link_libraries(test_scramble PRIVATE core_scramble)
set_tests_properties(test_scramble PROPERTIES LABELS "phase11;core")

# Save states: layout, refusals, boot ROM, clock, untrusted input and cuts
# inside an OAM DMA, a HALT and a STOP (docs/research/phase-11.md, D14,
# D17, D20-D22).
gb_add_test(test_state unit/test_state.c)
target_include_directories(test_state PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
target_link_libraries(test_state PRIVATE core_scramble)
set_tests_properties(test_state PROPERTIES LABELS "phase11;core")

gb_add_test(test_cgb unit/test_cgb.c)
target_include_directories(test_cgb PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_ppu unit/test_cgb_ppu.c)
target_include_directories(test_cgb_ppu PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb_ppu PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_line unit/test_cgb_line.c)
target_include_directories(test_cgb_line PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb_line PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_apu unit/test_cgb_apu.c)
target_include_directories(test_cgb_apu PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
if(GB_HACKS)
  target_compile_definitions(test_cgb_apu PRIVATE GB_HACKS) # H3's case
  target_compile_definitions(test_cgb_line PRIVATE GB_HACKS) # H4, H5
endif()
set_tests_properties(test_cgb_apu PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_apu_ds unit/test_cgb_apu_ds.c)
target_include_directories(test_cgb_apu_ds PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
if(GB_HACKS)
  target_compile_definitions(test_cgb_apu_ds PRIVATE GB_HACKS) # H6, H7
endif()
set_tests_properties(test_cgb_apu_ds PROPERTIES LABELS "phase15;core")
gb_add_test(test_agb_apu unit/test_agb_apu.c)
target_include_directories(test_agb_apu PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
if(GB_HACKS)
  target_compile_definitions(test_agb_apu PRIVATE GB_HACKS) # H3, H6
endif()
set_tests_properties(test_agb_apu PROPERTIES LABELS "phase16;core")
gb_add_test(test_cgb_stop unit/test_cgb_stop.c)
target_include_directories(test_cgb_stop PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb_stop PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_speed unit/test_cgb_speed.c)
target_include_directories(test_cgb_speed PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
target_link_libraries(test_cgb_speed PRIVATE core_scramble)
set_tests_properties(test_cgb_speed PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_serial unit/test_cgb_serial.c)
target_include_directories(test_cgb_serial PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb_serial PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_dma unit/test_cgb_dma.c)
target_include_directories(test_cgb_dma PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb_dma PROPERTIES LABELS "phase15;core")
gb_add_test(test_cgb_mode3 unit/test_cgb_mode3.c)
target_include_directories(test_cgb_mode3 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cgb_mode3 PROPERTIES LABELS "phase15;core")
gb_add_test(test_hdma unit/test_hdma.c)
target_include_directories(test_hdma PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_hdma PROPERTIES LABELS "phase15;core")
gb_add_test(test_hdma_hblank unit/test_hdma_hblank.c)
target_include_directories(test_hdma_hblank PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_hdma_hblank PROPERTIES LABELS "phase15;core")

# The model predicates over every model (docs/research/phase-16.md, D3, D4).
gb_add_test(test_model unit/test_model.c)
target_include_directories(test_model PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_model PROPERTIES LABELS "phase16;core")

# MBC2 on the cartridge unit (docs/research/phase-7.md, M1, D12).
gb_add_test(test_mbc2 unit/test_mbc2.c)
target_include_directories(test_mbc2 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_mbc2 PROPERTIES LABELS "phase7;core")

# MBC3 and its real-time clock (docs/research/phase-7.md, M2-M4, D12, D14,
# D20, D21), on the cartridge unit, and the clock in STOP through the
# public API.
gb_add_test(test_mbc3 unit/test_mbc3.c)
target_include_directories(test_mbc3 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_mbc3 PROPERTIES LABELS "phase7;core")

# MBC5 and its rumble motor (docs/research/phase-7.md, M5, D13, D16), on
# the cartridge unit, and the motor callback through the public API.
gb_add_test(test_mbc5 unit/test_mbc5.c)
target_include_directories(test_mbc5 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_mbc5 PROPERTIES LABELS "phase7;core")

# MMM01 (docs/research/phase-10.md, M3, D11), on the cartridge unit.
gb_add_test(test_mmm01 unit/test_mmm01.c)
target_include_directories(test_mmm01 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_mmm01 PROPERTIES LABELS "phase10;core")

# M161 and HuC1 (docs/research/phase-10.md, M4, M5, D12), on the
# cartridge unit.
gb_add_test(test_m161 unit/test_m161.c)
target_include_directories(test_m161 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_m161 PROPERTIES LABELS "phase10;core")
gb_add_test(test_huc1 unit/test_huc1.c)
target_include_directories(test_huc1 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_huc1 PROPERTIES LABELS "phase10;core")

# HuC3, its microcontroller and its clock (docs/research/phase-10.md, M6,
# D13, D18, D19), on the cartridge unit and through the public API.
gb_add_test(test_huc3 unit/test_huc3.c)
target_include_directories(test_huc3 PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_huc3 PROPERTIES LABELS "phase10;core")

# The cartridge loader and the cartridges without a mapper chip
# (docs/research/phase-7.md, M6, M8, D10, D23), on the cartridge unit.
gb_add_test(test_cart unit/test_cart.c)
target_include_directories(test_cart PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_cart PROPERTIES LABELS "phase7;core")

# The battery-backed .sav buffer behind gb.h (docs/research/phase-7.md,
# M9, D15).
gb_add_test(test_battery unit/test_battery.c)
target_include_directories(test_battery PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_battery PROPERTIES LABELS "phase7;core")

# The serial port with its internal clock (phase-3.md, M6, D1, D3).
gb_add_test(test_serial unit/test_serial.c)
set_tests_properties(test_serial PROPERTIES LABELS "phase3;core")

# The link library: the cable, the session's rule and the models it
# refuses (include/gb/gb_link.h; phase-14.md, M4, M6, M8, D6-D8).
gb_add_test(test_link unit/test_link.c)
target_link_libraries(test_link PRIVATE gb::link)
set_tests_properties(test_link PROPERTIES LABELS "phase14;link")

# The joypad behind JOYP (phase-6.md, M1, M2, M4, D1, D2).
gb_add_test(test_joypad unit/test_joypad.c)
set_tests_properties(test_joypad PROPERTIES LABELS "phase6;core")

# The ICD interface on the SGB models, against a fake host (phase-13.md,
# D7).
gb_add_test(test_icd unit/test_icd.c)
set_tests_properties(test_icd PROPERTIES LABELS "phase13;core")

# STOP on the whole core (phase-6.md, M5-M7, D4, D5, D9, D11): reads the
# private header.
gb_add_test(test_stop unit/test_stop.c)
target_include_directories(test_stop PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_stop PROPERTIES LABELS "phase6;core")

# The timer on the system counter (phase-3.md, M4, D1, D2), M-cycle by
# M-cycle through the CPU's owner functions: reads the private header.
gb_add_test(test_timer unit/test_timer.c)
target_include_directories(test_timer PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_timer PROPERTIES LABELS "phase3;core")

# The DMG PPU's functional raster (docs/research/phase-4.md, M1-M6, M12;
# rung 1), through the CPU's owner functions: reads the private header.
gb_add_test(test_ppu unit/test_ppu.c)
target_include_directories(test_ppu PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_ppu PROPERTIES LABELS "phase4;core;rung1")

# OAM DMA against the CPU (docs/research/phase-4.md, M10; rung 6), through
# the CPU's owner functions: reads the private header.
gb_add_test(test_dma unit/test_dma.c)
target_include_directories(test_dma PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_dma PROPERTIES LABELS "phase4;core;rung6")

# The DMG OAM corruption bug's triggers (docs/research/phase-5.md, M1-M4,
# D1, D3), through the CPU's owner functions: reads the private header.
gb_add_test(test_oam_bug unit/test_oam_bug.c)
target_include_directories(test_oam_bug PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_oam_bug PROPERTIES LABELS "phase5;core")

# The external data bus that undriven reads return (docs/research/phase-8.md,
# step 8; phase-7.md, D24 reopened), through the CPU's owner functions:
# reads the private header.
gb_add_test(test_ext_bus unit/test_ext_bus.c)
target_include_directories(test_ext_bus PRIVATE "${PROJECT_SOURCE_DIR}/src/core")
set_tests_properties(test_ext_bus PROPERTIES LABELS "phase8;core")

# The APU's registers and power (docs/research/phase-8.md, M2, D22 second
# step), through the public API.
gb_add_test(test_apu unit/test_apu.c)
set_tests_properties(test_apu PROPERTIES LABELS "phase8;core")
gb_add_test(test_apu_pulse unit/test_apu_pulse.c)
set_tests_properties(test_apu_pulse PROPERTIES LABELS "phase8;core")
gb_add_test(test_apu_sweep unit/test_apu_sweep.c)
set_tests_properties(test_apu_sweep PROPERTIES LABELS "phase8;core")
gb_add_test(test_apu_wave unit/test_apu_wave.c)
set_tests_properties(test_apu_wave PROPERTIES LABELS "phase8;core")
gb_add_test(test_apu_noise unit/test_apu_noise.c)
set_tests_properties(test_apu_noise PROPERTIES LABELS "phase8;core")
# The output module (include/gb/gb_audio.h; docs/research/phase-8.md, D20,
# D27, D28), fed by hand and by the core. libm only for the test's own
# floating-point references.
gb_add_test(test_audio unit/test_audio.c)
target_link_libraries(test_audio PRIVATE gb::audio)
if(NOT MSVC)
  target_link_libraries(test_audio PRIVATE m)
endif()
set_tests_properties(test_audio PROPERTIES LABELS "phase8;audio")

# The Super Game Boy library (include/gb/gb_sgb.h; docs/research/phase-13.md,
# M4, M6, D8, D9), fed by hand: it needs no core.
gb_add_test(test_sgb unit/test_sgb.c)
target_link_libraries(test_sgb PRIVATE gb::sgb)
set_tests_properties(test_sgb PROPERTIES LABELS "phase13;sgb")
# The start's logo and animation (docs/research/sgb-start.md). The test
# reads the logo through the library's private header.
gb_add_test(test_sgb_start unit/test_sgb_start.c)
target_link_libraries(test_sgb_start PRIVATE gb::sgb)
target_include_directories(test_sgb_start PRIVATE
  "${PROJECT_SOURCE_DIR}/src/sgb")
set_tests_properties(test_sgb_start PROPERTIES LABELS "phase13;sgb")
# Its save state (src/sgb/state.c; D15): a session cut by states.
gb_add_test(test_sgb_state unit/test_sgb_state.c)
target_link_libraries(test_sgb_state PRIVATE gb::sgb)
set_tests_properties(test_sgb_state PROPERTIES LABELS "phase13;sgb")

# The persistence library (include/gb/gb_persist.h; docs/research/phase-9.md,
# D22): the codecs, checked against the core's own .sav, and the files, in
# a scratch folder of the build tree where blocked.sav.tmp and dirtarget.sav
# are folders, so that a write through them fails.
gb_add_test(test_persist_codec unit/test_persist_codec.c)
target_link_libraries(test_persist_codec PRIVATE gb::persist)
set_tests_properties(test_persist_codec PROPERTIES LABELS "phase9;persist")
set(gb_persist_test_dir "${CMAKE_CURRENT_BINARY_DIR}/persist-scratch")
file(MAKE_DIRECTORY "${gb_persist_test_dir}/blocked.sav.tmp"
                    "${gb_persist_test_dir}/dirtarget.sav")
gb_add_test(test_persist_file unit/test_persist_file.c)
target_link_libraries(test_persist_file PRIVATE gb::persist)
target_compile_definitions(test_persist_file PRIVATE
  GB_PERSIST_TEST_DIR="${gb_persist_test_dir}")
set_tests_properties(test_persist_file PROPERTIES LABELS "phase9;persist")
# The save-state envelope and the codecs' SHA-256, checked against the
# bench's (docs/research/phase-11.md, M8, D18).
gb_add_test(test_persist_state unit/test_persist_state.c)
target_link_libraries(test_persist_state PRIVATE gb::persist gb_sha256)
set_tests_properties(test_persist_state PROPERTIES LABELS "phase11;persist")

# --- Harness self-tests ---------------------------------------------------
# A harness that cannot fail proves nothing: this test contains a false check
# and must make the process exit non-zero.
gb_add_test(selftest_failing_check selftest/failing_check.c)
set_tests_properties(selftest_failing_check PROPERTIES WILL_FAIL TRUE)

# Sanitizer canaries: when a sanitizer is enabled, prove it is really active
# by triggering exactly the bug class it must catch and matching its report.
#
# CTest fails a test killed by a signal even if its output matches
# PASS_REGULAR_EXPRESSION. Sanitizers end the process with exit() by
# default, but abort() when abort_on_error=1, which is the default on
# Darwin (sanitizer_common_flags.inc), so on macOS the canaries died with
# SIGABRT and failed. abort_on_error=0 makes them exit() everywhere; it is
# a common flag, read from both ASAN_OPTIONS and UBSAN_OPTIONS because
# either runtime may produce the report. detect_leaks=0 keeps
# LeakSanitizer (unsupported under QEMU user mode) out of the ASan canary.
set(gb_canary_env
  "ASAN_OPTIONS=abort_on_error=0:detect_leaks=0"
  "UBSAN_OPTIONS=abort_on_error=0")
if("undefined" IN_LIST GB_SANITIZE)
  gb_add_test(selftest_ubsan_canary selftest/ubsan_canary.c)
  set_tests_properties(selftest_ubsan_canary PROPERTIES
    PASS_REGULAR_EXPRESSION "runtime error"
    ENVIRONMENT "${gb_canary_env}")
endif()
if("address" IN_LIST GB_SANITIZE)
  gb_add_test(selftest_asan_canary selftest/asan_canary.c)
  set_tests_properties(selftest_asan_canary PROPERTIES
    PASS_REGULAR_EXPRESSION "AddressSanitizer"
    ENVIRONMENT "${gb_canary_env}")
endif()

# --- SingleStepTests SM83 runner (phase 1, D6) ----------------------------
add_subdirectory(sst)

# --- ROM tests: gb-romtest and its self-tests (phase 1, D1-D4) --------------

# The active phase (cmake/GbActivePhase.cmake): ROM tests of later phases
# are registered disabled ("D3 refined for gate criterion 2").
include(GbActivePhase)
include(GbRomTest)
include(GbHeadlessTest)
include(GbStateTest)
add_subdirectory(romtest)
add_subdirectory(frontend)

# --- The Four Player Adapter library (phase 17) -----------------------------
add_subdirectory(dmg07)

# --- The Game Boy Printer library (phase 18) --------------------------------
add_subdirectory(printer)

# --- Downloaded test ROM suites (phase 1, D3) ----------------------------------
add_subdirectory(roms)

# --- tools/sameboy-compare (phase 1, D5) ---------------------------------------
add_subdirectory(sameboy-compare)

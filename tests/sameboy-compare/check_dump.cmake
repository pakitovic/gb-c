# Regenerates one post-boot dump with sameboy-compare and compares it with
# the committed file (docs/research/phase-1.md, "D5 refined for gate
# criteria 4 and 5"). A SameBoy commit that moves the post-boot state turns
# this red instead of going unnoticed.
#
#   cmake -DTOOL=<sameboy-compare> -DBOOT_ROM=<dmg_boot.bin> -DKIND=<kind>
#         -DEXPECTED=<committed dump> -DOUTPUT=<regenerated dump>
#         -P check_dump.cmake
#
# A missing boot ROM prints "skipped" (the test's SKIP_REGULAR_EXPRESSION).

if(NOT EXISTS "${BOOT_ROM}")
  message("skipped: ${BOOT_ROM} is missing")
  return()
endif()

execute_process(COMMAND "${TOOL}" dump --boot-rom "${BOOT_ROM}"
                        --synthetic "${KIND}" --output "${OUTPUT}"
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "sameboy-compare dump exited with ${rc}")
endif()

execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
                        "${OUTPUT}" "${EXPECTED}"
                RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  file(READ "${OUTPUT}" got)
  file(READ "${EXPECTED}" want)
  message(FATAL_ERROR "the regenerated dump differs from ${EXPECTED}.\n"
    "--- committed ---\n${want}--- regenerated (${OUTPUT}) ---\n${got}"
    "If the SameBoy commit changed on purpose, review the difference and "
    "commit the regenerated file.")
endif()
message(STATUS "${KIND}: identical to ${EXPECTED}")

# Regenerates one post-boot dump with sameboy-compare and compares it with
# the committed file (docs/research/phase-1.md, "D5 refined for gate
# criteria 4 and 5"). A SameBoy commit that moves the post-boot state turns
# this red instead of going unnoticed.
#
#   cmake -DTOOL=<sameboy-compare> -DBOOT_ROM=<dmg_boot.bin> -DKIND=<kind>
#         -DEXPECTED=<committed dump> -DOUTPUT=<regenerated dump>
#         -P check_dump.cmake
#
# -DSB_MODEL=<model> dumps another of SameBoy's models (the MGB, with
# mgb_boot.bin; docs/research/phase-12.md, M2); the DMG-B without it.
#
# With -DMODEL=<model> instead of KIND, TOOL is gb-post-boot-dump and the
# dump is gb-c's own (docs/research/phase-12.md, D20). That tool runs on
# every CI job, so -DEMULATOR=<cross emulator, | for ;> runs it under the
# job's emulator (sameboy-compare is only built natively).
#
# A missing boot ROM prints "skipped" (the test's SKIP_REGULAR_EXPRESSION).

if(NOT EXISTS "${BOOT_ROM}")
  message("skipped: ${BOOT_ROM} is missing")
  return()
endif()

if(DEFINED MODEL)
  set(KIND "${MODEL}")
  string(REPLACE "|" ";" emulator "${EMULATOR}")
  execute_process(COMMAND ${emulator} "${TOOL}" "${MODEL}" "${BOOT_ROM}"
                          "${OUTPUT}"
                  RESULT_VARIABLE rc)
else()
  if(NOT DEFINED SB_MODEL)
    set(SB_MODEL dmg-b)
  endif()
  execute_process(COMMAND "${TOOL}" dump --model "${SB_MODEL}"
                          --boot-rom "${BOOT_ROM}"
                          --synthetic "${KIND}" --output "${OUTPUT}"
                  RESULT_VARIABLE rc)
endif()
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "the dump tool exited with ${rc}")
endif()

# Compared as text: a Windows checkout may hold the committed file with
# CR LF, and the C library there writes them too.
file(READ "${OUTPUT}" got)
file(READ "${EXPECTED}" want)
string(REPLACE "\r" "" got "${got}")
string(REPLACE "\r" "" want "${want}")
if(NOT got STREQUAL want)
  message(FATAL_ERROR "the regenerated dump differs from ${EXPECTED}.\n"
    "--- committed ---\n${want}--- regenerated (${OUTPUT}) ---\n${got}"
    "If the SameBoy commit, or for a dump of gb-c's own the core, changed "
    "on purpose, review the difference and commit the regenerated file.")
endif()
message(STATUS "${KIND}: identical to ${EXPECTED}")

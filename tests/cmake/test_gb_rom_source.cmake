# Tests gb_rom_source() and the source checks of gb_rom_test()
# (cmake/GbRomSource.cmake, cmake/GbRomTest.cmake) with file:// fixtures,
# so no network is needed (docs/research/phase-1.md, "D3 refined for gate
# criterion 2"):
#
#   - an archive with the right SHA-256 is kept in the asset cache and only
#     its listed PATHS are unpacked, once; changing PATHS unpacks again,
#     from the cached archive;
#   - an interrupted extraction is redone;
#   - a listed path the archive does not hold, or no PATHS, is fatal;
#   - an archive with a wrong SHA-256 is rejected and nothing is unpacked;
#   - an unreachable source, or one not downloaded, is reported missing;
#   - a second URL is used when the first is unreachable, but not when the
#     first gives a wrong file;
#   - a source of single files, each with its own SHA-256, is verified only
#     when every file is; a wrong file is fatal, an unreachable one makes
#     the source missing, and a second base URL is used when the first is
#     unreachable;
#   - a listed ROM missing from a verified source stops the configure, while
#     one missing from an unverified source does not (it reports skipped);
#   - a test of a later phase than GB_ACTIVE_PHASE is registered disabled;
#   - a pending test of the active phase must fail (WILL_FAIL), and a
#     pending test of a closed phase, a pending held-out test or a pending
#     name with no test stops the configure;
#   - a held-out test of the active phase is disabled unless
#     GB_RUN_HELD_OUT is set; one of a closed phase runs;
#   - BOOT_ROM passes the file of a single-file source to gb-romtest, and
#     names only such a source;
#   - the build's list of tests for the ROM reports names every test of
#     the real core with its source, ROM and model, and a test registered
#     with the result it fails with, or pending, carries its label
#     (cmake/GbRomTest.cmake, "ROM reports").
#
#   cmake -DGB_SOURCE_DIR=<repo> -DWORK_DIR=<scratch dir>
#         [-DGENERATOR=<CMake generator>] -P test_gb_rom_source.cmake
#
# Checks that must end in a fatal error run in a child cmake, the same
# script with CASE set.

set(bad 0000000000000000000000000000000000000000000000000000000000000000)

# CMake wants file:// URLs with forward slashes, including on Windows.
function(file_url out path)
  file(TO_CMAKE_PATH "${path}" p)
  if(p MATCHES "^/")
    set(${out} "file://${p}" PARENT_SCOPE)
  else()
    set(${out} "file:///${p}" PARENT_SCOPE)
  endif()
endfunction()

function(expect actual expected what)
  if(NOT "${actual}" STREQUAL "${expected}")
    message(FATAL_ERROR "${what}: expected '${expected}', got '${actual}'")
  endif()
endfunction()

set(fixtures "${WORK_DIR}/fixtures")
set(GB_ASSET_CACHE_DIR "${WORK_DIR}/cache")
set(GB_ROM_DIR "${WORK_DIR}/roms")
set(GB_DOWNLOAD_ASSETS ON)
file_url(zip_url "${fixtures}/suite.zip")
file_url(other_url "${fixtures}/other.zip")
file_url(boot_url "${fixtures}/boot.bin")
file_url(cgbe_url "${fixtures}/cgbE_boot.bin")
file_url(missing_url "${fixtures}/missing.zip")
file_url(tree_url "${fixtures}/content")
file_url(no_tree_url "${fixtures}/no-such-tree")

# --- Child cases: each one must stop with a fatal error ----------------------
if(DEFINED CASE)
  include("${GB_SOURCE_DIR}/cmake/GbRomSource.cmake")
  file(SHA256 "${fixtures}/suite.zip" zip_sha)
  file(SHA256 "${fixtures}/boot.bin" boot_sha)
  if(CASE STREQUAL "archive_bad_hash")
    gb_rom_source(suite URL "${zip_url}" SHA256 ${bad} PATHS dir)
  elseif(CASE STREQUAL "path_not_in_archive")
    gb_rom_source(suite URL "${zip_url}" SHA256 ${zip_sha} PATHS dir nowhere)
  elseif(CASE STREQUAL "no_paths")
    gb_rom_source(suite URL "${zip_url}" SHA256 ${zip_sha})
  elseif(CASE STREQUAL "files_bad_hash")
    file(SHA256 "${fixtures}/content/top.gb" top_sha)
    gb_rom_source(files URL "${tree_url}"
      FILES top.gb ${top_sha} dir/test.gb ${bad})
  elseif(CASE STREQUAL "files_odd")
    gb_rom_source(files URL "${tree_url}" FILES top.gb)
  elseif(CASE STREQUAL "files_and_paths")
    gb_rom_source(files URL "${tree_url}" FILES top.gb ${bad} PATHS dir)
  elseif(CASE STREQUAL "files_and_sha256")
    gb_rom_source(files URL "${tree_url}" SHA256 ${bad} FILES top.gb ${bad})
  elseif(CASE STREQUAL "first_url_bad_hash")
    # other.zip is reachable but is not boot.bin: the second URL, which
    # holds the right file, must never be tried.
    gb_rom_source(boot FILE boot.bin
      URL "${other_url}" "${boot_url}" SHA256 ${boot_sha})
  elseif(CASE STREQUAL "cgb_boot_rom_bad_hash")
    # A CGB's boot ROM is a single file as the DMG's is: one whose bytes
    # are not the pinned ones is refused (docs/research/phase-15.md, D9,
    # D17, first step).
    gb_rom_source(cgbe-boot-rom FILE cgbE_boot.bin
      URL "${cgbe_url}" SHA256 ${bad})
  endif()
  message(STATUS "case ${CASE}: no fatal error")
  return()
endif()

function(expect_fatal case pattern)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" "-DGB_SOURCE_DIR=${GB_SOURCE_DIR}"
            "-DWORK_DIR=${WORK_DIR}" "-DCASE=${case}"
            -P "${CMAKE_CURRENT_LIST_FILE}"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE out)
  string(REGEX REPLACE "[ \t\r\n]+" " " out "${out}")
  if(code EQUAL 0)
    message(FATAL_ERROR "case ${case}: expected a fatal error\n${out}")
  endif()
  if(NOT out MATCHES "${pattern}")
    message(FATAL_ERROR "case ${case}: expected '${pattern}' in\n${out}")
  endif()
endfunction()

include("${GB_SOURCE_DIR}/cmake/GbRomSource.cmake")
file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${fixtures}/content/dir")
file(WRITE "${fixtures}/content/dir/test.gb" "gb-c fixture ROM\n")
file(WRITE "${fixtures}/content/top.gb" "another fixture ROM\n")
file(WRITE "${fixtures}/boot.bin" "gb-c fixture boot ROM\n")
file(WRITE "${fixtures}/cgbE_boot.bin" "gb-c fixture CGB-E boot ROM\n")
file(WRITE "${fixtures}/other.zip" "reachable, but not the expected file\n")
# Built from inside the content directory, so the archive holds the
# relative paths dir/test.gb and top.gb.
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E tar cf "${fixtures}/suite.zip" --format=zip
          dir top.gb
  WORKING_DIRECTORY "${fixtures}/content"
  RESULT_VARIABLE code)
expect("${code}" 0 "creating the fixture archive")
file(SHA256 "${fixtures}/suite.zip" zip_sha)
file(SHA256 "${fixtures}/boot.bin" boot_sha)

# --- Archives ------------------------------------------------------------------

# Right SHA-256: the archive is kept in the asset cache, and only PATHS
# are unpacked into GB_ROM_DIR/<name>.
gb_rom_source(suite URL "${zip_url}" SHA256 ${zip_sha} PATHS dir)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "archive with the right SHA-256")
expect("${dir}" "${GB_ROM_DIR}/suite" "source directory")
if(NOT EXISTS "${dir}/dir/test.gb")
  message(FATAL_ERROR "the verified archive was not unpacked")
endif()
if(EXISTS "${dir}/top.gb")
  message(FATAL_ERROR "a path not in PATHS was unpacked")
endif()
file(GLOB cached "${GB_ASSET_CACHE_DIR}/archives/*")
list(LENGTH cached n)
expect("${n}" 1 "archives kept in the asset cache")

# A verified extraction is not repeated: an edited file stays edited.
file(WRITE "${dir}/dir/test.gb" "edited\n")
gb_rom_source(suite URL "${zip_url}" SHA256 ${zip_sha} PATHS dir)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "second call")
file(READ "${dir}/dir/test.gb" content)
expect("${content}" "edited\n" "a verified extraction was repeated")

# New PATHS unpack again, from the cached archive: downloads off and an
# unreachable URL change nothing.
set(GB_DOWNLOAD_ASSETS OFF)
gb_rom_source(suite URL "${missing_url}" SHA256 ${zip_sha} PATHS dir top.gb)
set(GB_DOWNLOAD_ASSETS ON)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "new PATHS from the cached archive")
file(READ "${dir}/dir/test.gb" content)
expect("${content}" "gb-c fixture ROM\n" "new PATHS unpacked again")
if(NOT EXISTS "${dir}/top.gb")
  message(FATAL_ERROR "a path added to PATHS was not unpacked")
endif()

# An interrupted extraction (no marker) is redone from scratch.
file(GLOB markers "${dir}/.gb-rom-source*")
file(REMOVE ${markers})
file(WRITE "${dir}/stray.gb" "left by an interrupted extraction\n")
file(WRITE "${dir}/top.gb" "half written\n")
gb_rom_source(suite URL "${zip_url}" SHA256 ${zip_sha} PATHS dir top.gb)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "interrupted extraction")
file(READ "${dir}/top.gb" content)
expect("${content}" "another fixture ROM\n" "interrupted extraction redone")
if(EXISTS "${dir}/stray.gb")
  message(FATAL_ERROR "an interrupted extraction was not cleaned up")
endif()

# A listed path the archive does not hold is a typo; PATHS is required.
expect_fatal(path_not_in_archive "nowhere: Not found in archive")
expect_fatal(no_paths "PATHS is required")

# Wrong SHA-256: fatal, and nothing is unpacked.
file(REMOVE_RECURSE "${GB_ROM_DIR}" "${GB_ASSET_CACHE_DIR}")
expect_fatal(archive_bad_hash "does not match its pinned SHA-256")
if(EXISTS "${GB_ROM_DIR}/suite")
  message(FATAL_ERROR "an archive with a wrong SHA-256 was unpacked")
endif()

# Unreachable: missing, nothing unpacked, and the configure goes on.
gb_rom_source(gone URL "${missing_url}" SHA256 ${zip_sha} PATHS dir)
gb_rom_source_status(gone dir status)
expect("${status}" MISSING "unreachable archive")
if(EXISTS "${dir}")
  message(FATAL_ERROR "an unreachable archive left a directory")
endif()

# Downloads switched off and nothing cached: missing, nothing fetched.
set(GB_DOWNLOAD_ASSETS OFF)
gb_rom_source(offline URL "${zip_url}" SHA256 ${zip_sha} PATHS dir)
gb_rom_source_status(offline dir status)
expect("${status}" MISSING "downloads off, nothing cached")
if(EXISTS "${dir}")
  message(FATAL_ERROR "an archive was fetched with downloads switched off")
endif()
set(GB_DOWNLOAD_ASSETS ON)

# --- Single files with a fallback URL (boot ROMs) -----------------------------

gb_rom_source(boot FILE boot.bin
  URL "${missing_url}" "${boot_url}" SHA256 ${boot_sha})
gb_rom_source_status(boot dir status)
expect("${status}" VERIFIED "unreachable first URL, good second URL")
file(SHA256 "${dir}/boot.bin" got)
expect("${got}" "${boot_sha}" "file from the second URL")

file(REMOVE_RECURSE "${GB_ROM_DIR}" "${GB_ASSET_CACHE_DIR}")
expect_fatal(first_url_bad_hash "does not match its pinned SHA-256")
gb_rom_source_status(boot dir status)
file(GLOB_RECURSE left "${GB_ROM_DIR}/*boot.bin" "${GB_ASSET_CACHE_DIR}/*boot.bin")
if(left)
  message(FATAL_ERROR "the second URL was tried after a wrong file")
endif()

# A CGB's boot ROM with the right SHA-256 is verified, and with a wrong
# one refused and left out of the cache (phase-15.md, D9).
file(SHA256 "${fixtures}/cgbE_boot.bin" cgbe_sha)
gb_rom_source(cgbe-boot-rom FILE cgbE_boot.bin
  URL "${cgbe_url}" SHA256 ${cgbe_sha})
gb_rom_source_status(cgbe-boot-rom dir status)
expect("${status}" VERIFIED "a CGB boot ROM with its SHA-256")
file(REMOVE_RECURSE "${GB_ROM_DIR}" "${GB_ASSET_CACHE_DIR}")
expect_fatal(cgb_boot_rom_bad_hash "does not match its pinned SHA-256")
file(GLOB_RECURSE left "${GB_ROM_DIR}/*cgbE_boot.bin"
     "${GB_ASSET_CACHE_DIR}/*cgbE_boot.bin")
if(left)
  message(FATAL_ERROR "a CGB boot ROM with a wrong SHA-256 was kept")
endif()

# --- Single files, one SHA-256 each (GBEmulatorShootout; phase-4.md, D5) --------

file(SHA256 "${fixtures}/content/top.gb" top_sha)
file(SHA256 "${fixtures}/content/dir/test.gb" test_sha)

# Every file verified: the source is, and the files keep their paths.
gb_rom_source(files URL "${no_tree_url}" "${tree_url}"
  FILES top.gb ${top_sha} dir/test.gb ${test_sha})
gb_rom_source_status(files dir status)
expect("${status}" VERIFIED "single files with the right SHA-256")
expect("${dir}" "${GB_ASSET_CACHE_DIR}/files/files" "single-file directory")
file(SHA256 "${dir}/dir/test.gb" got)
expect("${got}" "${test_sha}" "single file from the second base URL")

# One file unreachable: the whole source is missing.
gb_rom_source(files_gone URL "${tree_url}"
  FILES top.gb ${top_sha} dir/absent.gb ${test_sha})
gb_rom_source_status(files_gone dir status)
expect("${status}" MISSING "a single file unreachable")

# One wrong file: fatal. Pairs only; FILES excludes PATHS and SHA256.
expect_fatal(files_bad_hash "does not match its pinned SHA-256")
expect_fatal(files_odd "FILES takes pairs")
expect_fatal(files_and_paths "exclude each other")
expect_fatal(files_and_sha256 "FILES gives one SHA-256 per file")

# --- gb_rom_test(): path checks and phases, in a real configure ----------------

if(NOT GENERATOR)
  set(GENERATOR "${CMAKE_GENERATOR}")
endif()

# configure(<name> <body> <result_var> <output_var>): configures a project
# that includes the gb-c modules and runs <body>.
function(configure name body code_var out_var)
  set(project "${WORK_DIR}/${name}")
  file(WRITE "${project}/CMakeLists.txt" "
cmake_minimum_required(VERSION 3.21)
project(${name} NONE)
enable_testing()
list(APPEND CMAKE_MODULE_PATH \"${GB_SOURCE_DIR}/cmake\")
set(GB_ASSET_CACHE_DIR \"${WORK_DIR}/${name}-assets\")
set(GB_DOWNLOAD_ASSETS ON)
set(GB_ACTIVE_PHASE 1)
include(GbRomTest)
gb_rom_source(suite URL \"${zip_url}\" SHA256 ${zip_sha} PATHS dir top.gb)
gb_rom_source(gone URL \"${missing_url}\" SHA256 ${zip_sha} PATHS dir)
${body}
")
  set(gen_args "")
  if(GENERATOR)
    set(gen_args -G "${GENERATOR}")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" ${gen_args} -S "${project}"
            -B "${project}/build"
    RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE out)
  # CMake wraps long messages: match against single-spaced text.
  string(REGEX REPLACE "[ \t\r\n]+" " " out "${out}")
  set(${code_var} "${code}" PARENT_SCOPE)
  set(${out_var} "${out}" PARENT_SCOPE)
endfunction()

set(common "DETECTOR serial STOP serial BUDGET_FRAMES 1")

configure(phases "
gb_rom_test(open_phase PHASE 1 SOURCE suite ROM dir/test.gb ${common})
gb_rom_test(later_phase PHASE 2 SOURCE suite ROM top.gb ${common})
gb_rom_test(unverified PHASE 1 SOURCE gone ROM no/such.gb ${common})
" code out)
expect("${code}" 0 "configure with valid tests:\n${out}")

execute_process(
  COMMAND "${CMAKE_CTEST_COMMAND}" --show-only=json-v1
  WORKING_DIRECTORY "${WORK_DIR}/phases/build"
  RESULT_VARIABLE code OUTPUT_VARIABLE json)
expect("${code}" 0 "ctest --show-only")
string(JSON count LENGTH "${json}" tests)
expect("${count}" 3 "registered tests")
math(EXPR last "${count} - 1")
foreach(i RANGE ${last})
  string(JSON name GET "${json}" tests ${i} name)
  set(disabled OFF)
  set(labels "")
  string(JSON nprops LENGTH "${json}" tests ${i} properties)
  math(EXPR plast "${nprops} - 1")
  foreach(j RANGE ${plast})
    string(JSON pname GET "${json}" tests ${i} properties ${j} name)
    if(pname STREQUAL "DISABLED")
      string(JSON disabled GET "${json}" tests ${i} properties ${j} value)
    elseif(pname STREQUAL "LABELS")
      # Every label, as a list: CTest reports them sorted, not in the
      # order gb_rom_test() set them.
      string(JSON nlabels LENGTH "${json}" tests ${i} properties ${j} value)
      math(EXPR llast "${nlabels} - 1")
      foreach(k RANGE ${llast})
        string(JSON label GET "${json}" tests ${i} properties ${j} value ${k})
        list(APPEND labels "${label}")
      endforeach()
    endif()
  endforeach()
  set(disabled_${name} "${disabled}")
  set(label_${name} "${labels}")
endforeach()
expect("${disabled_open_phase}" OFF "a test of the active phase is disabled")
expect("${disabled_unverified}" OFF "a test of the active phase is disabled")
if(NOT disabled_later_phase)
  message(FATAL_ERROR "a test of a later phase is not disabled")
endif()
function(expect_label name label present)
  # list(FIND), not IN_LIST: a script run with -P has no policy CMP0057.
  list(FIND label_${name} "${label}" at)
  if(at GREATER -1)
    set(found ON)
  else()
    set(found OFF)
  endif()
  if(NOT found STREQUAL present)
    message(FATAL_ERROR "${name}: label ${label} expected ${present}, "
                        "labels are '${label_${name}}'")
  endif()
endfunction()
expect_label(open_phase phase1 ON)
expect_label(later_phase phase2 ON)
# The label active-phase marks the tests of GB_ACTIVE_PHASE only, which the
# cross CI jobs run even when long (tests/roms/long.cmake).
expect_label(open_phase active-phase ON)
expect_label(later_phase active-phase OFF)

# A test registered with add_test() takes its phase's labels from
# gb_phase_labels(), and gb_rom_check_active_phase() stops the configure for
# one that writes them by hand and gets them wrong. It counts the ROM tests
# Clang's sanitizer job of the fast tier selects.
set(by_hand "
function(by_hand name)
  add_test(NAME \${name} COMMAND true)
  set_tests_properties(\${name} PROPERTIES LABELS \"\${ARGN}\")
endfunction()
gb_phase_labels(open 1)
gb_phase_labels(later 2)
")
function(expect_active_count project count)
  file(STRINGS "${WORK_DIR}/${project}/build/CMakeCache.txt" line
    REGEX "^GB_ROM_ACTIVE_TESTS:")
  expect("${line}" "GB_ROM_ACTIVE_TESTS:INTERNAL=${count}"
    "${project}: ROM tests of the active phase")
endfunction()

configure(phase_labels "${by_hand}
if(NOT open STREQUAL \"phase1;active-phase\" OR NOT later STREQUAL phase2)
  message(FATAL_ERROR \"labels '\${open}' and '\${later}'\")
endif()
gb_rom_test(listed PHASE 1 SOURCE suite ROM top.gb ${common})
gb_rom_test(docboy-listed PHASE 1 SOURCE suite ROM top.gb ${common})
gb_rom_test(gambatte-cgb-listed PHASE 1 SOURCE suite ROM top.gb ${common})
gb_rom_test(held_out PHASE 1 SOURCE suite ROM top.gb ${common}
  LABELS held-out)
by_hand(open_rom \${open} rom)
by_hand(open_unit \${open})
by_hand(later_rom \${later} rom)
by_hand(open_unit_unmarked phase1)
by_hand(no_labels)
gb_rom_check_active_phase()
" code out)
expect("${code}" 0 "configure with labels from gb_phase_labels():\n${out}")
expect_active_count(phase_labels 2)
# The job's own filter, which the count repeats: a change of either must
# change the other and the fixtures above.
file(READ "${GB_SOURCE_DIR}/.github/ci-matrix.json" matrix)
string(FIND "${matrix}" "\"-L ^rom$ -L ^active-phase$ \
-E docboy|gambatte-cgb --no-tests=error\"" found)
if(found EQUAL -1)
  message(FATAL_ERROR "the filter of the active phase's ROM tests in "
                      ".github/ci-matrix.json is not the one "
                      "gb_rom_check_active_phase() counts with")
endif()

configure(phase_labels_none "${by_hand}
by_hand(later_rom \${later} rom)
gb_rom_check_active_phase()
" code out)
expect("${code}" 0 "configure with no ROM test of the active phase:\n${out}")
expect_active_count(phase_labels_none 0)

configure(phase_labels_stale "${by_hand}
by_hand(stale phase2 rom active-phase)
gb_rom_check_active_phase()
" code out)
if(code EQUAL 0 OR NOT out MATCHES "stale has the label active-phase but")
  message(FATAL_ERROR "the label active-phase on a test of another phase did "
                      "not stop the configure:\n${out}")
endif()

configure(phase_labels_missing "${by_hand}
by_hand(missing phase1 rom)
gb_rom_check_active_phase()
" code out)
if(code EQUAL 0 OR NOT out MATCHES "missing is a ROM test of the active phase")
  message(FATAL_ERROR "a ROM test of the active phase without its label did "
                      "not stop the configure:\n${out}")
endif()

configure(typo "
gb_rom_test(typo PHASE 1 SOURCE suite ROM dir/tset.gb ${common})
" code out)
if(code EQUAL 0 OR NOT out MATCHES "is not in the verified source")
  message(FATAL_ERROR "a ROM missing from a verified source did not stop "
                      "the configure:\n${out}")
endif()

configure(typo_later_phase "
gb_rom_test(typo PHASE 9 SOURCE suite ROM dir/tset.gb ${common})
" code out)
if(code EQUAL 0 OR NOT out MATCHES "is not in the verified source")
  message(FATAL_ERROR "a disabled test escaped the path check:\n${out}")
endif()

configure(undeclared "
gb_rom_test(undeclared PHASE 1 SOURCE nowhere ROM a.gb ${common})
" code out)
if(code EQUAL 0 OR NOT out MATCHES "no gb_rom_source")
  message(FATAL_ERROR "an undeclared source did not stop the configure:\n${out}")
endif()

configure(no_phase "
gb_rom_test(no_phase SOURCE suite ROM top.gb ${common})
" code out)
if(code EQUAL 0 OR NOT out MATCHES "PHASE is required")
  message(FATAL_ERROR "a test without PHASE did not stop the configure:\n${out}")
endif()

# --- Pending and held-out tests (docs/research/phase-2.md, D10, applied to
# ROM tests when phase 3 became active) -------------------------------------

configure(pending "
set(GB_ACTIVE_PHASE 2)
set(GB_ROM_PENDING pending_open pending_later)
gb_rom_test(pending_open PHASE 2 SOURCE suite ROM top.gb ${common})
gb_rom_test(pending_later PHASE 3 SOURCE suite ROM top.gb ${common})
gb_rom_test(landed PHASE 2 SOURCE suite ROM top.gb ${common})
gb_rom_test(held_open PHASE 2 SOURCE suite ROM top.gb ${common}
  LABELS held-out)
gb_rom_test(held_closed PHASE 1 SOURCE suite ROM top.gb ${common}
  LABELS held-out)
set(GB_RUN_HELD_OUT ON)
gb_rom_test(held_open_run PHASE 2 SOURCE suite ROM top.gb ${common}
  LABELS held-out)
gb_rom_check_pending()
" code out)
expect("${code}" 0 "configure with pending and held-out tests:\n${out}")

execute_process(
  COMMAND "${CMAKE_CTEST_COMMAND}" --show-only=json-v1
  WORKING_DIRECTORY "${WORK_DIR}/pending/build"
  RESULT_VARIABLE code OUTPUT_VARIABLE json)
expect("${code}" 0 "ctest --show-only")
string(JSON count LENGTH "${json}" tests)
expect("${count}" 6 "registered tests")
math(EXPR last "${count} - 1")
foreach(i RANGE ${last})
  string(JSON name GET "${json}" tests ${i} name)
  set(disabled OFF)
  set(will_fail OFF)
  string(JSON nprops LENGTH "${json}" tests ${i} properties)
  math(EXPR plast "${nprops} - 1")
  foreach(j RANGE ${plast})
    string(JSON pname GET "${json}" tests ${i} properties ${j} name)
    if(pname STREQUAL "DISABLED")
      string(JSON disabled GET "${json}" tests ${i} properties ${j} value)
    elseif(pname STREQUAL "WILL_FAIL")
      string(JSON will_fail GET "${json}" tests ${i} properties ${j} value)
    endif()
  endforeach()
  set(disabled_${name} "${disabled}")
  set(will_fail_${name} "${will_fail}")
endforeach()
foreach(name pending_open pending_later landed held_open held_closed
             held_open_run)
  if(disabled_${name})
    set(disabled_${name} ON)
  else()
    set(disabled_${name} OFF)
  endif()
  if(will_fail_${name})
    set(will_fail_${name} ON)
  else()
    set(will_fail_${name} OFF)
  endif()
endforeach()
expect("${will_fail_pending_open}" ON "a pending test must fail")
expect("${disabled_pending_open}" OFF "a pending test of the active phase runs")
expect("${disabled_pending_later}" ON "a pending test of a later phase runs")
expect("${will_fail_landed}" OFF "a test off the pending list must pass")
expect("${disabled_held_open}" ON
  "a held-out test of the active phase is not disabled")
expect("${disabled_held_closed}" OFF
  "a held-out test of a closed phase is disabled")
expect("${disabled_held_open_run}" OFF
  "GB_RUN_HELD_OUT does not run the held-out tests")
expect("${will_fail_held_open_run}" OFF "a held-out test must pass")

configure(pending_closed "
set(GB_ACTIVE_PHASE 2)
set(GB_ROM_PENDING closed)
gb_rom_test(closed PHASE 1 SOURCE suite ROM top.gb ${common})
" code out)
if(code EQUAL 0 OR NOT out MATCHES "closed phase cannot be pending")
  message(FATAL_ERROR "a pending test of a closed phase did not stop the "
                      "configure:\n${out}")
endif()

configure(pending_held_out "
set(GB_ACTIVE_PHASE 2)
set(GB_ROM_PENDING held)
gb_rom_test(held PHASE 2 SOURCE suite ROM top.gb ${common} LABELS held-out)
" code out)
if(code EQUAL 0 OR NOT out MATCHES "held-out test cannot be pending")
  message(FATAL_ERROR "a pending held-out test did not stop the "
                      "configure:\n${out}")
endif()

configure(pending_stray "
set(GB_ACTIVE_PHASE 2)
set(GB_ROM_PENDING no_such_test)
gb_rom_check_pending()
" code out)
if(code EQUAL 0 OR NOT out MATCHES "no_such_test is pending but")
  message(FATAL_ERROR "a pending name with no test did not stop the "
                      "configure:\n${out}")
endif()

# --- Boot ROM per test (phase-4.md, D9) ----------------------------------------

configure(boot_rom "
gb_rom_source(boot FILE boot.bin URL \"${boot_url}\" SHA256 ${boot_sha})
gb_rom_test(with_boot PHASE 1 SOURCE suite ROM top.gb BOOT_ROM boot ${common})
" code out)
expect("${code}" 0 "configure with a boot ROM:\n${out}")
# gb-romtest is no target of this project, so CTest lists no command:
# read the registered arguments from the generated test file instead.
file(READ "${WORK_DIR}/boot_rom/build/CTestTestfile.cmake" ctest_file)
string(FIND "${ctest_file}"
  "\"--boot-rom\" \"${WORK_DIR}/boot_rom-assets/files/boot/boot.bin\""
  found)
if(found EQUAL -1)
  message(FATAL_ERROR "BOOT_ROM did not pass the boot ROM file:\n"
                      "${ctest_file}")
endif()

configure(boot_rom_archive "
gb_rom_test(bad_boot PHASE 1 SOURCE suite ROM top.gb BOOT_ROM suite ${common})
" code out)
if(code EQUAL 0 OR NOT out MATCHES "BOOT_ROM must name a single-file")
  message(FATAL_ERROR "a BOOT_ROM naming an archive did not stop the "
                      "configure:\n${out}")
endif()

# --- CGB models (phase-15.md, D9, D10, D11) ----------------------------------

# A test registered once more on a CGB model takes that model's boot ROM
# and, while the core refuses the model, passes only on the report of the
# refusal; COLOURS hands gb-romtest the rule of a CGB picture's reference.
file(SHA256 "${fixtures}/cgbE_boot.bin" cgbe_sha)
configure(cgb_model "
set(GB_ACTIVE_PHASE 15)
gb_rom_source(boot FILE boot.bin URL \"${boot_url}\" SHA256 ${boot_sha})
gb_rom_source(cgbe FILE cgbE_boot.bin URL \"${cgbe_url}\" SHA256 ${cgbe_sha})
set(GB_BOOT_ROM_cgb-e cgbe)
set(GB_ROM_PENDING_MODELS cgb-e)
gb_rom_test(shared PHASE 1 SOURCE suite ROM top.gb BOOT_ROM boot
  MODELS cgb-e ${common})
gb_rom_test(picture PHASE 15 SOURCE suite ROM top.gb MODEL cgb-e
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1
  REFERENCE dir/test.gb COLOURS replicate)
gb_rom_test(mixed PHASE 15 SOURCE suite ROM top.gb MODEL cgb-e
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1
  REFERENCE dir/test.gb COLOURS gambatte)
" code out)
expect("${code}" 0 "configure with a CGB model:\n${out}")
file(READ "${WORK_DIR}/cgb_model/build/CTestTestfile.cmake" ctest_file)
foreach(wanted
    "\"--boot-rom\" \"${WORK_DIR}/cgb_model-assets/files/cgbe/cgbE_boot.bin\""
    "\"--model\" \"cgb-e\""
    "\"--colours\" \"replicate\""
    "\"--colours\" \"gambatte\""
    "shared@cgb-e"
    "the core does not run the model")
  string(FIND "${ctest_file}" "${wanted}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "a CGB model's tests lack ${wanted}:\n${ctest_file}")
  endif()
endforeach()

configure(colours_and_palette "
gb_rom_test(both PHASE 1 SOURCE suite ROM top.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1 REFERENCE dir/test.gb
  PALETTE 000000 555555 AAAAAA FFFFFF COLOURS replicate)
" code out)
if(code EQUAL 0 OR NOT out MATCHES "COLOURS takes the rule replicate")
  message(FATAL_ERROR "COLOURS beside a PALETTE did not stop the "
                      "configure:\n${out}")
endif()
# The model says which of the two a reference takes: COLOURS on a model
# that draws shades and a PALETTE on a CGB both stop the configure, the
# second also when the CGB comes from MODELS.
configure(colours_on_dmg "
gb_rom_test(shades PHASE 1 SOURCE suite ROM top.gb MODEL mgb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1 REFERENCE dir/test.gb
  COLOURS replicate)
" code out)
if(code EQUAL 0 OR NOT out MATCHES "COLOURS needs a CGB model")
  message(FATAL_ERROR "COLOURS on a model that draws shades did not stop "
                      "the configure:\n${out}")
endif()
foreach(model_args "MODEL cgb-e" "MODELS cgb-e")
  configure(palette_on_cgb "
gb_rom_test(colours PHASE 15 SOURCE suite ROM top.gb ${model_args}
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1 REFERENCE dir/test.gb
  PALETTE 000000 555555 AAAAAA FFFFFF)
" code out)
  if(code EQUAL 0 OR NOT out MATCHES "takes COLOURS, not a PALETTE")
    message(FATAL_ERROR "a PALETTE on a CGB (${model_args}) did not stop "
                        "the configure:\n${out}")
  endif()
endforeach()
configure(colours_unknown "
gb_rom_test(rule PHASE 1 SOURCE suite ROM top.gb
  DETECTOR framebuffer STOP frame BUDGET_FRAMES 1 REFERENCE dir/test.gb
  COLOURS Gambatte)
" code out)
if(code EQUAL 0 OR NOT out MATCHES "COLOURS takes the rule replicate")
  message(FATAL_ERROR "an unknown COLOURS rule did not stop the "
                      "configure:\n${out}")
endif()

# --- The reports' list of tests (tools/rom-report) -------------------------

# gb_rom_write_tests() lists every test of the real core whose ROM comes
# from a source, with its source, its ROM and its model, and a test
# registered with the result it fails with, or pending, says so in its
# labels.
configure(report_tests "
set(GB_ROM_PENDING first)
gb_rom_test(first PHASE 1 SOURCE suite ROM dir/test.gb ${common})
gb_rom_test(second PHASE 1 SOURCE suite ROM dir/test.gb MODEL mgb
  MODELS dmg-c ${common})
gb_rom_test(top PHASE 1 SOURCE suite ROM top.gb EXPECT fail ${common})
gb_rom_test(empty PHASE 1 SOURCE suite ROM top.gb EXPECT fail EMPTY_CORE
  ${common})
gb_rom_write_tests()
" code out)
expect("${code}" 0 "configure with the reports' list:\n${out}")
# Read from CTest's JSON listing, which sorts the labels: the generated
# test file quotes names differently from one CMake release to another.
execute_process(
  COMMAND "${CMAKE_CTEST_COMMAND}" --show-only=json-v1
  WORKING_DIRECTORY "${WORK_DIR}/report_tests/build"
  RESULT_VARIABLE code OUTPUT_VARIABLE json)
expect("${code}" 0 "ctest --show-only with the reports' list")
string(JSON count LENGTH "${json}" tests)
expect("${count}" 5 "tests registered with the reports' list")
math(EXPR last "${count} - 1")
foreach(i RANGE ${last})
  string(JSON name GET "${json}" tests ${i} name)
  string(JSON nprops LENGTH "${json}" tests ${i} properties)
  math(EXPR plast "${nprops} - 1")
  foreach(j RANGE ${plast})
    string(JSON pname GET "${json}" tests ${i} properties ${j} name)
    if(pname STREQUAL "LABELS")
      string(JSON nlabels LENGTH "${json}" tests ${i} properties ${j} value)
      math(EXPR llast "${nlabels} - 1")
      set(labels "")
      foreach(k RANGE ${llast})
        string(JSON label GET "${json}" tests ${i} properties ${j} value ${k})
        list(APPEND labels "${label}")
      endforeach()
      set(report_labels_${name} "${labels}")
    endif()
  endforeach()
endforeach()
expect("${report_labels_first}" "active-phase;pending;phase1;rom"
  "a pending test")
expect("${report_labels_top}" "active-phase;known-failure;phase1;rom"
  "a test registered with the result it fails with")
expect("${report_labels_empty}" "active-phase;phase1"
  "a test of the empty core")

file(READ "${WORK_DIR}/report_tests/build/rom-tests.txt" tests_file)
string(CONCAT tests_expected
  "first\tsuite\tdir/test.gb\tdmg-b\n"
  "second\tsuite\tdir/test.gb\tmgb\n"
  "second@dmg-c\tsuite\tdir/test.gb\tdmg-c\n"
  "top\tsuite\ttop.gb\tdmg-b\n")
expect("${tests_file}" "${tests_expected}"
  "the build's list of tests, each with its source, ROM and model")

file(REMOVE_RECURSE "${WORK_DIR}")
message(STATUS "gb_rom_source: all checks passed")

# Tests the COMMIT kind of gb_rom_source() (cmake/GbRomSource.cmake;
# docs/research/phase-15.md, D20) against a local git repository, so no
# network is needed:
#
#   - the pinned commit's listed directories are checked out, and nothing
#     of the directories left out;
#   - the tree is the pinned commit's, not the tip's;
#   - a second call does not fetch again, and new PATHS do;
#   - an unreachable repository, or downloads off with nothing fetched, is
#     reported missing;
#   - a directory the commit does not hold, a SHA256 beside COMMIT, or no
#     PATHS stops the configure.
#
#   cmake -DGB_SOURCE_DIR=<repo> -DWORK_DIR=<scratch dir>
#         [-DGIT_EXECUTABLE=<git>] -P test_gb_rom_source_commit.cmake
#
# Checks that must end in a fatal error run in a child cmake, the same
# script with CASE, URL and COMMIT set.

include("${GB_SOURCE_DIR}/cmake/GbRomSource.cmake")
set(GB_ASSET_CACHE_DIR "${WORK_DIR}/cache")
set(GB_ROM_DIR "${WORK_DIR}/roms")

if(CASE)
  set(GB_ASSET_CACHE_DIR "${WORK_DIR}/cache-${CASE}")
  if(CASE STREQUAL "absent_directory")
    gb_rom_source(suite URL "${URL}" COMMIT ${COMMIT} PATHS roms/absent)
  elseif(CASE STREQUAL "commit_and_sha256")
    gb_rom_source(suite URL "${URL}" COMMIT ${COMMIT} PATHS roms/a
      SHA256 0000000000000000000000000000000000000000000000000000000000000000)
  elseif(CASE STREQUAL "commit_without_paths")
    gb_rom_source(suite URL "${URL}" COMMIT ${COMMIT})
  endif()
  message(STATUS "case ${CASE}: no fatal error")
  return()
endif()

function(expect actual expected what)
  if(NOT "${actual}" STREQUAL "${expected}")
    message(FATAL_ERROR "${what}: expected '${expected}', got '${actual}'")
  endif()
endfunction()

find_package(Git REQUIRED)
function(git dir)
  execute_process(COMMAND "${GIT_EXECUTABLE}" ${ARGN}
                  WORKING_DIRECTORY "${dir}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "git ${ARGN}: ${out}")
  endif()
endfunction()

file(REMOVE_RECURSE "${WORK_DIR}")
set(upstream "${WORK_DIR}/upstream")
file(MAKE_DIRECTORY "${upstream}/roms/a" "${upstream}/roms/b")

# An upstream with two commits; the pin is the first.
git("${upstream}" init --quiet)
git("${upstream}" config user.name test)
git("${upstream}" config user.email test@example.invalid)
# A plain local repository serves neither a commit by hash nor a partial
# fetch unless told.
git("${upstream}" config uploadpack.allowAnySHA1InWant true)
git("${upstream}" config uploadpack.allowFilter true)
file(WRITE "${upstream}/roms/a/one.gbc" "first\n")
file(WRITE "${upstream}/roms/b/two.gbc" "first\n")
git("${upstream}" add roms)
git("${upstream}" commit --quiet -m first)
execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
                WORKING_DIRECTORY "${upstream}"
                OUTPUT_VARIABLE pinned OUTPUT_STRIP_TRAILING_WHITESPACE)
file(WRITE "${upstream}/roms/a/one.gbc" "second\n")
git("${upstream}" commit --quiet -am second)

file(TO_CMAKE_PATH "${upstream}" upstream_path)
if(upstream_path MATCHES "^/")
  set(url "file://${upstream_path}")
else()
  set(url "file:///${upstream_path}")
endif()

gb_rom_source(suite URL "${url}" COMMIT ${pinned} PATHS roms/a)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "pinned commit")
expect("${dir}" "${GB_ASSET_CACHE_DIR}/git/suite" "the source's directory")
file(READ "${dir}/roms/a/one.gbc" content)
expect("${content}" "first\n" "the pinned commit's file, not the tip's")
if(EXISTS "${dir}/roms/b/two.gbc")
  message(FATAL_ERROR "a directory PATHS does not list was checked out")
endif()

# Fetched once: with the upstream gone, the marker is enough. New PATHS
# need the upstream again.
file(RENAME "${upstream}" "${upstream}.moved")
gb_rom_source(suite URL "${url}" COMMIT ${pinned} PATHS roms/a)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "second call, upstream gone")
gb_rom_source(suite URL "${url}" COMMIT ${pinned} PATHS roms/a roms/b)
gb_rom_source_status(suite dir status)
expect("${status}" MISSING "new PATHS, upstream gone")
file(RENAME "${upstream}.moved" "${upstream}")
gb_rom_source(suite URL "${url}" COMMIT ${pinned} PATHS roms/a roms/b)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "new PATHS")
if(NOT EXISTS "${dir}/roms/a/one.gbc" OR NOT EXISTS "${dir}/roms/b/two.gbc")
  message(FATAL_ERROR "new PATHS did not check both directories out")
endif()

# An unreachable repository, and downloads off.
gb_rom_source(gone URL "${url}.missing" COMMIT ${pinned} PATHS roms/a)
gb_rom_source_status(gone dir status)
expect("${status}" MISSING "unreachable repository")
set(GB_DOWNLOAD_ASSETS OFF)
gb_rom_source(suite URL "${url}" COMMIT ${pinned} PATHS roms/a roms/b)
gb_rom_source_status(suite dir status)
expect("${status}" VERIFIED "downloads off, already fetched")
gb_rom_source(offline URL "${url}" COMMIT ${pinned} PATHS roms/a)
gb_rom_source_status(offline dir status)
expect("${status}" MISSING "downloads off, not fetched")
unset(GB_DOWNLOAD_ASSETS)

function(expect_fatal case pattern)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" "-DGB_SOURCE_DIR=${GB_SOURCE_DIR}"
            "-DWORK_DIR=${WORK_DIR}" "-DCASE=${case}" "-DURL=${url}"
            "-DCOMMIT=${pinned}" "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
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

expect_fatal(absent_directory "has no directory 'roms/absent'")
expect_fatal(commit_and_sha256 "COMMIT takes one URL")
expect_fatal(commit_without_paths "COMMIT takes one URL")

file(REMOVE_RECURSE "${WORK_DIR}")
message(STATUS "gb_rom_source COMMIT: all checks passed")

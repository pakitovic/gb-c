# Tests gb_fetch_sameboy (cmake/GbSameBoy.cmake) against a local git
# repository, so no network is needed: the pinned commit is fetched and
# checked out, a second call does not fetch again, an unknown commit or an
# unreachable repository is MISSING and leaves nothing behind, downloads off
# gives MISSING, and a short hash stops the configure
# (docs/research/phase-1.md, "D5 refined for gate criteria 4 and 5").
#
#   cmake -DGB_SOURCE_DIR=<repo> -DWORK_DIR=<scratch dir>
#         [-DGIT_EXECUTABLE=<git>] -P test_gb_fetch_sameboy.cmake

include("${GB_SOURCE_DIR}/cmake/GbSameBoy.cmake")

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
set(dest "${WORK_DIR}/sameboy")
file(MAKE_DIRECTORY "${upstream}")

# An upstream with two commits; the pin is the first, so the fetch must
# not simply take the tip.
git("${upstream}" init --quiet)
git("${upstream}" config user.name test)
git("${upstream}" config user.email test@example.invalid)
# A plain local repository refuses to serve a commit by hash unless told.
git("${upstream}" config uploadpack.allowAnySHA1InWant true)
file(WRITE "${upstream}/Core.c" "first\n")
git("${upstream}" add Core.c)
git("${upstream}" commit --quiet -m first)
execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
                WORKING_DIRECTORY "${upstream}"
                OUTPUT_VARIABLE pinned OUTPUT_STRIP_TRAILING_WHITESPACE)
file(WRITE "${upstream}/Core.c" "second\n")
git("${upstream}" commit --quiet -am second)

file(TO_CMAKE_PATH "${upstream}" upstream_path)
if(upstream_path MATCHES "^/")
  set(url "file://${upstream_path}")
else()
  set(url "file:///${upstream_path}")
endif()

gb_fetch_sameboy("${url}" ${pinned} "${dest}" result)
expect("${result}" OK "pinned commit")
file(READ "${dest}/Core.c" content)
expect("${content}" "first\n" "checked-out tree")

# Fetched once: with the upstream gone, the marker is enough.
file(RENAME "${upstream}" "${upstream}.moved")
gb_fetch_sameboy("${url}" ${pinned} "${dest}" result)
expect("${result}" OK "second call, upstream gone")
file(RENAME "${upstream}.moved" "${upstream}")

# A commit the repository does not hold, and an unreachable repository.
set(unknown 0123456789abcdef0123456789abcdef01234567)
gb_fetch_sameboy("${url}" ${unknown} "${WORK_DIR}/unknown" result)
expect("${result}" MISSING "unknown commit")
if(EXISTS "${WORK_DIR}/unknown")
  message(FATAL_ERROR "a failed fetch left a tree behind")
endif()
gb_fetch_sameboy("${url}.missing" ${pinned} "${WORK_DIR}/unreachable" result)
expect("${result}" MISSING "unreachable repository")

# Downloads off: only what is already there.
set(GB_DOWNLOAD_ASSETS OFF)
gb_fetch_sameboy("${url}" ${pinned} "${dest}" result)
expect("${result}" OK "downloads off, already fetched")
gb_fetch_sameboy("${url}" ${pinned} "${WORK_DIR}/offline" result)
expect("${result}" MISSING "downloads off, not fetched")
unset(GB_DOWNLOAD_ASSETS)

# An interrupted fetch (no marker) is redone.
file(REMOVE "${dest}/.gb-sameboy")
file(WRITE "${dest}/Core.c" "damaged\n")
gb_fetch_sameboy("${url}" ${pinned} "${dest}" result)
expect("${result}" OK "interrupted fetch")
file(READ "${dest}/Core.c" content)
expect("${content}" "first\n" "refetched tree")

# A short hash is refused: only the full hash pins the content.
string(SUBSTRING "${pinned}" 0 12 short)
execute_process(COMMAND "${CMAKE_COMMAND}"
  "-DGB_SOURCE_DIR=${GB_SOURCE_DIR}" "-DURL=${url}" "-DCOMMIT=${short}"
  "-DDEST=${WORK_DIR}/short"
  -P "${CMAKE_CURRENT_LIST_DIR}/gb_fetch_sameboy_once.cmake"
  RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
if(rc EQUAL 0)
  message(FATAL_ERROR "a short commit hash was accepted")
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
message(STATUS "gb_fetch_sameboy: all checks passed")

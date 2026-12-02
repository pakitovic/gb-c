# Tests gb_fetch (cmake/GbFetch.cmake) with file:// URLs, so no network is
# needed: a file with the right SHA-256 is accepted, one with a wrong
# SHA-256 is rejected and never left on disk, a missing source is reported
# as unreachable, and a corrupted cache is replaced. With a list of URLs,
# the next one is tried only when the previous one is unreachable, never
# when it gives a wrong file (docs/research/phase-1.md, "D3 refined for gate
# criterion 2").
#
#   cmake -DGB_SOURCE_DIR=<repo> -DWORK_DIR=<scratch dir> -P test_gb_fetch.cmake

include("${GB_SOURCE_DIR}/cmake/GbFetch.cmake")

function(expect actual expected what)
  if(NOT "${actual}" STREQUAL "${expected}")
    message(FATAL_ERROR "${what}: expected '${expected}', got '${actual}'")
  endif()
endfunction()

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")
set(source "${WORK_DIR}/source.bin")
set(dest "${WORK_DIR}/dest.bin")
file(WRITE "${source}" "gb-c test asset\n")
file(SHA256 "${source}" good)
set(bad 0000000000000000000000000000000000000000000000000000000000000000)

# CMake wants file:// URLs with forward slashes, including on Windows.
file(TO_CMAKE_PATH "${source}" source_path)
if(source_path MATCHES "^/")
  set(url "file://${source_path}")
else()
  set(url "file:///${source_path}")
endif()

gb_fetch("${url}" "${dest}" "${bad}" result)
expect("${result}" BAD_HASH "wrong SHA-256")
if(EXISTS "${dest}" OR EXISTS "${dest}.part")
  message(FATAL_ERROR "a file with a wrong SHA-256 was left on disk")
endif()

gb_fetch("${url}" "${dest}" "${good}" result)
expect("${result}" OK "right SHA-256")
file(SHA256 "${dest}" got)
expect("${got}" "${good}" "downloaded file")

file(WRITE "${dest}" "corrupted cache\n")
gb_fetch("${url}" "${dest}" "${good}" result)
expect("${result}" OK "corrupted cache")
file(SHA256 "${dest}" got)
expect("${got}" "${good}" "replaced cache")

file(REMOVE "${dest}")
gb_fetch("${url}.missing" "${dest}" "${good}" result)
expect("${result}" UNREACHABLE "missing source")
if(EXISTS "${dest}")
  message(FATAL_ERROR "an unreachable source left a file on disk")
endif()

# A list of URLs: an unreachable first URL falls through to the second.
file(REMOVE "${dest}")
gb_fetch("${url}.missing;${url}" "${dest}" "${good}" result)
expect("${result}" OK "unreachable first URL, good second URL")
file(SHA256 "${dest}" got)
expect("${got}" "${good}" "file from the second URL")

# A wrong file from the first URL is fatal: the second one is never tried,
# even if it holds the right file.
set(other "${WORK_DIR}/other.bin")
file(WRITE "${other}" "not the gb-c test asset\n")
string(REPLACE "source.bin" "other.bin" other_url "${url}")
file(REMOVE "${dest}")
gb_fetch("${other_url};${url}" "${dest}" "${good}" result)
expect("${result}" BAD_HASH "wrong file at the first URL")
if(EXISTS "${dest}" OR EXISTS "${dest}.part")
  message(FATAL_ERROR "a wrong file from the first URL was left on disk")
endif()

# Every URL unreachable.
gb_fetch("${url}.missing;${url}.missing2" "${dest}" "${good}" result)
expect("${result}" UNREACHABLE "every URL unreachable")

file(REMOVE_RECURSE "${WORK_DIR}")
message(STATUS "gb_fetch: all checks passed")

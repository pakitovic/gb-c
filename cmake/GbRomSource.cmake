# gb_rom_source(): downloads and verifies one test ROM source
# (docs/research/phase-1.md, "D3 refined for gate criterion 2").
#
#   gb_rom_source(<name> URL <url>... SHA256 <hex>
#                 PATHS <path>... | FILE <file name>)
#
# With PATHS the source is an archive. It is downloaded into
# GB_ASSET_CACHE_DIR/archives, where it stays (the CI caches that
# directory), and its single SHA-256 is checked: a pinned release archive is
# immutable, so one hash fixes every file inside it. Only the listed top-level
# paths are unpacked, into GB_ROM_DIR/<name>, as gb-cycle copies only the
# files it lists: c-sp v7.0 is 3.7 MB packed and 172 MB unpacked, most of it
# suites no phase uses yet. A listed path the archive does not hold is a
# typo and stops the configure.
#
# A marker holding the SHA-256 and PATHS is written last: an interrupted
# extraction has no marker and is redone, a verified one is never repeated,
# and new PATHS unpack again from the cached archive.
#
# With FILE the source is that one file, kept as
# GB_ASSET_CACHE_DIR/files/<name>/<file name> and hashed again on every
# configure (boot ROMs).
#
# Several URLs are mirrors of the same bytes, tried in order; only an
# unreachable URL falls through to the next one (gb_fetch).
#
# Outcome, read back with gb_rom_source_status():
#
#   VERIFIED  the source is on disk and matches its SHA-256.
#   MISSING   it could not be downloaded, or GB_DOWNLOAD_ASSETS is OFF and
#             it was not already there. Its tests report skipped
#             (AGENTS.md, rule 10).
#
# A downloaded file with another SHA-256 stops the configure: a wrong file is
# never used.
#
# Plain CMake, usable from CMakeLists.txt and from cmake -P scripts. Reads
# GB_ASSET_CACHE_DIR, GB_ROM_DIR and GB_DOWNLOAD_ASSETS (ON when unset).

include("${CMAKE_CURRENT_LIST_DIR}/GbFetch.cmake")

function(gb_rom_source name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "SHA256;FILE" "URL;PATHS")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR
      "gb_rom_source(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  if(NOT arg_URL OR NOT arg_SHA256)
    message(FATAL_ERROR "gb_rom_source(${name}): URL and SHA256 are required")
  endif()
  if(arg_FILE AND arg_PATHS)
    message(FATAL_ERROR "gb_rom_source(${name}): FILE and PATHS exclude "
                        "each other")
  endif()
  if(NOT arg_FILE AND NOT arg_PATHS)
    message(FATAL_ERROR "gb_rom_source(${name}): PATHS is required for an "
                        "archive: list what the tests use")
  endif()
  foreach(var GB_ASSET_CACHE_DIR GB_ROM_DIR)
    if(NOT ${var})
      message(FATAL_ERROR "gb_rom_source(${name}): ${var} is not set")
    endif()
  endforeach()
  set(download ON)
  if(DEFINED GB_DOWNLOAD_ASSETS AND NOT GB_DOWNLOAD_ASSETS)
    set(download OFF)
  endif()
  string(TOLOWER "${arg_SHA256}" sha256)
  set(status MISSING)

  if(arg_FILE)
    set(dir "${GB_ASSET_CACHE_DIR}/files/${name}")
    set(dest "${dir}/${arg_FILE}")
    if(download OR EXISTS "${dest}")
      file(MAKE_DIRECTORY "${dir}")
      gb_fetch("${arg_URL}" "${dest}" "${sha256}" result)
      _gb_rom_source_check_hash(${name} ${result})
      if(result STREQUAL "OK")
        set(status VERIFIED)
      endif()
    endif()
  else()
    set(dir "${GB_ROM_DIR}/${name}")
    set(marker "${dir}/.gb-rom-source")
    set(wanted "${sha256} ${arg_PATHS}")
    set(marked "")
    if(EXISTS "${marker}")
      file(READ "${marker}" marked)
      string(STRIP "${marked}" marked)
    endif()
    set(archive "${GB_ASSET_CACHE_DIR}/archives/${name}")
    if(marked STREQUAL wanted)
      set(status VERIFIED)
    elseif(download OR EXISTS "${archive}")
      file(MAKE_DIRECTORY "${GB_ASSET_CACHE_DIR}/archives")
      gb_fetch("${arg_URL}" "${archive}" "${sha256}" result)
      _gb_rom_source_check_hash(${name} ${result})
      if(result STREQUAL "OK")
        # A pattern the archive does not hold fails the extraction
        # ("Not found in archive"), so a typo in PATHS is fatal.
        file(REMOVE_RECURSE "${dir}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dir}"
             PATTERNS ${arg_PATHS})
        file(WRITE "${marker}" "${wanted}\n")
        set(status VERIFIED)
      endif()
    endif()
  endif()

  if(status STREQUAL "MISSING")
    message(STATUS "gb_rom_source: ${name} is missing; its tests will report "
                   "skipped")
  endif()
  set_property(GLOBAL PROPERTY GB_ROM_SOURCE_DIR_${name} "${dir}")
  set_property(GLOBAL PROPERTY GB_ROM_SOURCE_STATUS_${name} "${status}")
endfunction()

function(_gb_rom_source_check_hash name result)
  if(result STREQUAL "BAD_HASH")
    message(FATAL_ERROR
      "gb_rom_source(${name}): the download does not match its pinned "
      "SHA-256: refusing to use it.")
  endif()
endfunction()

# gb_rom_source_status(<name> <dir_var> <status_var>): where a declared
# source lives and whether it was verified. <status_var> is empty for a
# source that was never declared.
function(gb_rom_source_status name dir_var status_var)
  get_property(dir GLOBAL PROPERTY GB_ROM_SOURCE_DIR_${name})
  get_property(status GLOBAL PROPERTY GB_ROM_SOURCE_STATUS_${name})
  set(${dir_var} "${dir}" PARENT_SCOPE)
  set(${status_var} "${status}" PARENT_SCOPE)
endfunction()

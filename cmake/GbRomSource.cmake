# gb_rom_source(): downloads and verifies one test ROM source
# (docs/research/phase-1.md, "D3 refined for gate criterion 2").
#
#   gb_rom_source(<name> URL <url>... SHA256 <hex> [FILE <file name>])
#
# Without FILE the source is an archive: it is downloaded, its single
# SHA-256 is checked, and it is unpacked into GB_ROM_DIR/<name>. A pinned
# release archive is immutable, so one hash fixes every file inside it.
# A marker holding that SHA-256 is written last: an interrupted extraction
# has no marker and is redone, a verified one is never repeated.
#
# With FILE the source is that one file, kept as GB_ROM_DIR/<name>/<file
# name> and hashed again on every configure (boot ROMs).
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
# GB_ROM_DIR and GB_DOWNLOAD_ASSETS (ON when unset).

include("${CMAKE_CURRENT_LIST_DIR}/GbFetch.cmake")

function(gb_rom_source name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "SHA256;FILE" "URL")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR
      "gb_rom_source(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  if(NOT arg_URL OR NOT arg_SHA256)
    message(FATAL_ERROR "gb_rom_source(${name}): URL and SHA256 are required")
  endif()
  if(NOT GB_ROM_DIR)
    message(FATAL_ERROR "gb_rom_source(${name}): GB_ROM_DIR is not set")
  endif()
  set(download ON)
  if(DEFINED GB_DOWNLOAD_ASSETS AND NOT GB_DOWNLOAD_ASSETS)
    set(download OFF)
  endif()
  string(TOLOWER "${arg_SHA256}" sha256)
  set(dir "${GB_ROM_DIR}/${name}")
  set(status MISSING)

  if(arg_FILE)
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
    set(marker "${dir}/.gb-rom-source-sha256")
    set(marked "")
    if(EXISTS "${marker}")
      file(READ "${marker}" marked)
      string(STRIP "${marked}" marked)
    endif()
    if(marked STREQUAL sha256)
      set(status VERIFIED)
    elseif(download)
      # Next to the unpacked tree, never inside it, and removed once
      # unpacked: the marker is what remembers the verification.
      set(archive "${GB_ROM_DIR}/${name}.download")
      file(MAKE_DIRECTORY "${GB_ROM_DIR}")
      gb_fetch("${arg_URL}" "${archive}" "${sha256}" result)
      _gb_rom_source_check_hash(${name} ${result})
      if(result STREQUAL "OK")
        file(REMOVE_RECURSE "${dir}")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${dir}")
        file(WRITE "${marker}" "${sha256}\n")
        file(REMOVE "${archive}")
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

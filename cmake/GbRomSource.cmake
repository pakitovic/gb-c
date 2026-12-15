# gb_rom_source(): downloads and verifies one test ROM source
# (docs/research/phase-1.md, "D3 refined for gate criterion 2").
#
#   gb_rom_source(<name> URL <url>... SHA256 <hex>
#                 PATHS <path>... | FILE <file name>)
#   gb_rom_source(<name> URL <base url>... FILES <path> <hex>...)
#   gb_rom_source(<name> URL <repository> COMMIT <hash> PATHS <dir>...)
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
# With FILES the source is a set of single files under one base URL, each
# pinned by its own SHA-256 (<path> <hex> pairs): a repository fetched file
# by file at a pinned commit, with no GitHub-generated tarball, whose bytes
# GitHub does not promise to keep (GBEmulatorShootout;
# docs/research/phase-4.md, D5). Each file is fetched from <base url>/<path>
# into GB_ASSET_CACHE_DIR/files/<name>/<path> and hashed again on every
# configure. The source is verified only when every file is; one
# unreachable file makes it missing.
#
# With COMMIT the source is a git repository's tree at a pinned commit,
# fetched by its full 40-character hash with `git fetch`, as SameBoy's
# sources are (gb_fetch_git_commit(), cmake/GbSameBoy.cmake): git checks
# every object it receives against that hash, so the commit pins every
# file with no SHA-256 each. It is for a suite of thousands of ROMs
# (docboy's CGB tests; docs/research/phase-15.md, D20). Only the listed
# directories are checked out, and only their files downloaded, into
# GB_ASSET_CACHE_DIR/git/<name>; a directory the commit does not hold is a
# typo and stops the configure, and new PATHS fetch the tree again. It
# takes one URL and no SHA256.
#
# Several URLs are mirrors of the same bytes, tried in order; only an
# unreachable URL falls through to the next one (gb_fetch). With FILES they
# are mirrors of the base URL.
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
include("${CMAKE_CURRENT_LIST_DIR}/GbSameBoy.cmake") # gb_fetch_git_commit()

function(gb_rom_source name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "SHA256;FILE;COMMIT"
                        "URL;PATHS;FILES")
  if(arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR
      "gb_rom_source(${name}): unknown arguments ${arg_UNPARSED_ARGUMENTS}")
  endif()
  if(arg_COMMIT)
    _gb_rom_source_commit(${name})
    return()
  endif()
  set(kinds 0)
  foreach(kind FILE PATHS FILES)
    if(arg_${kind})
      math(EXPR kinds "${kinds} + 1")
    endif()
  endforeach()
  if(kinds GREATER 1)
    message(FATAL_ERROR "gb_rom_source(${name}): FILE, PATHS and FILES "
                        "exclude each other")
  endif()
  if(arg_FILES)
    if(arg_SHA256)
      message(FATAL_ERROR "gb_rom_source(${name}): FILES gives one SHA-256 "
                          "per file; SHA256 does not apply")
    endif()
    list(LENGTH arg_FILES n)
    math(EXPR odd "${n} % 2")
    if(odd)
      message(FATAL_ERROR "gb_rom_source(${name}): FILES takes pairs of a "
                          "path and its SHA-256")
    endif()
    if(NOT arg_URL)
      message(FATAL_ERROR "gb_rom_source(${name}): URL is required")
    endif()
  elseif(NOT arg_URL OR NOT arg_SHA256)
    message(FATAL_ERROR "gb_rom_source(${name}): URL and SHA256 are required")
  endif()
  if(kinds EQUAL 0)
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

  if(arg_FILES)
    set(dir "${GB_ASSET_CACHE_DIR}/files/${name}")
    set(status VERIFIED)
    set(pairs ${arg_FILES})
    while(pairs)
      list(POP_FRONT pairs path file_sha256)
      set(dest "${dir}/${path}")
      set(urls "")
      foreach(base IN LISTS arg_URL)
        list(APPEND urls "${base}/${path}")
      endforeach()
      if(download OR EXISTS "${dest}")
        get_filename_component(parent "${dest}" DIRECTORY)
        file(MAKE_DIRECTORY "${parent}")
        gb_fetch("${urls}" "${dest}" "${file_sha256}" result)
        _gb_rom_source_check_hash(${name} ${result})
        if(NOT result STREQUAL "OK")
          set(status MISSING)
        endif()
      else()
        set(status MISSING)
      endif()
    endwhile()
  elseif(arg_FILE)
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
  set_property(GLOBAL PROPERTY GB_ROM_SOURCE_FILE_${name} "${arg_FILE}")
  set_property(GLOBAL PROPERTY GB_ROM_SOURCE_STATUS_${name} "${status}")
endfunction()

# The COMMIT kind of gb_rom_source(), whose arg_* variables it reads from
# its caller.
function(_gb_rom_source_commit name)
  list(LENGTH arg_URL urls)
  if(NOT urls EQUAL 1 OR NOT arg_PATHS OR arg_SHA256 OR arg_FILE OR arg_FILES)
    message(FATAL_ERROR "gb_rom_source(${name}): COMMIT takes one URL, the "
                        "repository's, and PATHS, the directories the tests "
                        "use; the commit is the pin, so no SHA256")
  endif()
  if(NOT GB_ASSET_CACHE_DIR)
    message(FATAL_ERROR "gb_rom_source(${name}): GB_ASSET_CACHE_DIR is not set")
  endif()
  set(dir "${GB_ASSET_CACHE_DIR}/git/${name}")
  gb_fetch_git_commit(${name} "${arg_URL}" ${arg_COMMIT} "${dir}" result
                      SPARSE ${arg_PATHS})
  set(status MISSING)
  if(result STREQUAL "OK")
    set(status VERIFIED)
  else()
    message(STATUS "gb_rom_source: ${name} is missing; its tests will report "
                   "skipped")
  endif()
  set_property(GLOBAL PROPERTY GB_ROM_SOURCE_DIR_${name} "${dir}")
  set_property(GLOBAL PROPERTY GB_ROM_SOURCE_FILE_${name} "")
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

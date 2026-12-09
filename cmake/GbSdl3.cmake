# gb_provide_sdl3(<result_var>)
#
# Makes the imported target SDL3::SDL3 available for the SDL3 player
# (docs/research/phase-9.md, D12, D14). Two ways:
#
#   GB_SDL3_SYSTEM OFF (the default, and what CI uses)
#       SDL 3.4.22 is fetched by its full commit hash with gb_fetch_git_commit()
#       (cmake/GbSameBoy.cmake), so git checks every object it receives
#       against the pinned hash, then configured, built and installed as a
#       static library into the asset cache, once per compiler and build
#       type. Nothing is committed (AGENTS.md, rule 10). SDL is built with
#       its own flags, not gb-c's: it is a dependency, not gb-c code.
#
#   GB_SDL3_SYSTEM ON
#       find_package(SDL3) finds an installed SDL3, such as Homebrew's on
#       the maintainer's Mac; a version other than the pinned one is
#       accepted with a warning (D14).
#
# Sets <result_var> to OK, or to MISSING when the fetch or the build failed
# or GB_DOWNLOAD_ASSETS is OFF with no tree in the cache: the player is then
# not built, with a message, and nothing else changes.
include(GbSameBoy) # gb_fetch_git_commit()

set(GB_SDL3_VERSION 3.4.22)
set(GB_SDL3_COMMIT 4efb4a0d95e8187a77f2574d197e6843e483c5bf) # release-3.4.22
set(GB_SDL3_URL https://github.com/libsdl-org/SDL.git)

# SDL's package marks its headers as not system ones (SDL3Config.cmake);
# they are a dependency's, so gb-c's warnings and clang-tidy leave them
# alone, as any system header.
macro(gb_sdl3_headers_are_system)
  if(TARGET SDL3::Headers)
    set_property(TARGET SDL3::Headers PROPERTY SYSTEM 1)
  endif()
endmacro()

function(gb_provide_sdl3 result_var)
  if(GB_SDL3_SYSTEM)
    find_package(SDL3 CONFIG QUIET)
    if(NOT SDL3_FOUND)
      message(WARNING "GB_SDL3_SYSTEM is ON but no SDL3 was found: "
                      "the SDL3 player is not built")
      set(${result_var} MISSING PARENT_SCOPE)
      return()
    endif()
    gb_sdl3_headers_are_system()
    if(NOT SDL3_VERSION VERSION_EQUAL GB_SDL3_VERSION)
      message(WARNING "System SDL3 is ${SDL3_VERSION}; gb-c pins "
                      "${GB_SDL3_VERSION} (docs/research/phase-9.md, D14)")
    endif()
    set(${result_var} OK PARENT_SCOPE)
    return()
  endif()

  string(SUBSTRING "${GB_SDL3_COMMIT}" 0 12 short)
  set(src "${GB_ASSET_CACHE_DIR}/sdl3-${short}/src")

  # One build per compiler and build type: the cache is shared between
  # build trees (GB_ASSET_CACHE_DIR).
  set(type "${CMAKE_BUILD_TYPE}")
  if(type STREQUAL "")
    set(type Release)
  endif()
  string(MAKE_C_IDENTIFIER
         "${CMAKE_C_COMPILER_ID}-${CMAKE_C_COMPILER_VERSION}-${type}" flavour)
  set(root "${GB_ASSET_CACHE_DIR}/sdl3-${short}/${flavour}")
  set(prefix "${root}/install")
  set(marker "${root}/.gb-sdl3-built")

  # SDL's configure arguments, and with them the commit, are recorded in
  # the marker: a build made with other ones, after an edit of this file,
  # is made again.
  set(args
      -S "${src}" -B "${root}/build"
      -G "${CMAKE_GENERATOR}"
      "-DCMAKE_BUILD_TYPE=${type}"
      "-DCMAKE_INSTALL_PREFIX=${prefix}"
      "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
      -DSDL_SHARED=OFF -DSDL_STATIC=ON
      -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
      -DSDL_INSTALL_DOCS=OFF)
  if(CMAKE_GENERATOR_PLATFORM)
    list(APPEND args -A "${CMAKE_GENERATOR_PLATFORM}")
  endif()
  if(CMAKE_OSX_ARCHITECTURES)
    list(APPEND args "-DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}")
  endif()
  if(MSVC)
    # The same C runtime as gb-c's targets (CMake's default, by
    # configuration).
    list(APPEND args -DSDL_FORCE_STATIC_VCRT=OFF)
  endif()
  string(SHA256 signature "${GB_SDL3_COMMIT};${args}")
  set(built "")
  if(EXISTS "${marker}")
    file(READ "${marker}" built)
    string(STRIP "${built}" built)
  endif()

  # The source is fetched only to build: a build already installed for this
  # flavour, such as one CI restored from its cache, needs no source.
  if(NOT built STREQUAL signature)
    gb_fetch_git_commit(sdl3 "${GB_SDL3_URL}" "${GB_SDL3_COMMIT}" "${src}"
                        fetched)
    if(NOT fetched STREQUAL "OK")
      message(STATUS "SDL3 ${GB_SDL3_VERSION} could not be fetched: the "
                     "SDL3 player is not built")
      set(${result_var} MISSING PARENT_SCOPE)
      return()
    endif()
    message(STATUS "Building SDL3 ${GB_SDL3_VERSION} into ${prefix} "
                   "(once; a few minutes)")
    file(REMOVE_RECURSE "${root}")
    foreach(step configure build)
      if(step STREQUAL "configure")
        set(cmd "${CMAKE_COMMAND}" ${args})
      else()
        set(cmd "${CMAKE_COMMAND}" --build "${root}/build" --config "${type}"
                --target install --parallel)
      endif()
      execute_process(COMMAND ${cmd}
                      RESULT_VARIABLE rc
                      OUTPUT_VARIABLE out
                      ERROR_VARIABLE out)
      if(NOT rc EQUAL 0)
        file(WRITE "${root}/${step}.log" "${out}")
        message(WARNING "SDL3 ${step} failed (log: ${root}/${step}.log): "
                        "the SDL3 player is not built")
        set(${result_var} MISSING PARENT_SCOPE)
        return()
      endif()
    endforeach()
    # The build tree is three times the size of the installed library and
    # is not used again; removing it keeps the asset cache, and CI's cache
    # of it, small.
    file(REMOVE_RECURSE "${root}/build")
    file(WRITE "${marker}" "${signature}\n")
  endif()

  find_package(SDL3 CONFIG REQUIRED PATHS "${prefix}" NO_DEFAULT_PATH)
  gb_sdl3_headers_are_system()
  set(${result_var} OK PARENT_SCOPE)
endfunction()

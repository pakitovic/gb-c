# gb_fetch(<urls> <dest> <sha256> <result_var>)
#
# Downloads a test asset and verifies its SHA-256 (docs/research/phase-1.md,
# D3). <urls> is one URL or a list of mirrors of the same file, tried in
# order. Sets <result_var> to:
#
#   OK           <dest> holds the expected file (downloaded or cached).
#   UNREACHABLE  every URL failed to download; <dest> does not exist. Tests
#                that need the file report "skipped" (AGENTS.md, rule 10).
#   BAD_HASH     a downloaded file has another SHA-256; it was deleted and
#                <dest> does not exist. Callers treat this as fatal: a wrong
#                file is never used.
#
# Only an unreachable URL falls through to the next one. A wrong file stops
# at once: a mirror serving something else is a problem to look at, not one
# to route around ("D3 refined for gate criterion 2").
#
# A cached <dest> is hashed again on every call, so a corrupted cache is
# detected and replaced instead of trusted. The file is downloaded next to
# <dest> and only renamed into place once its hash matches, so an
# interrupted download never leaves a partial file under the final name.
#
# The hash is checked here rather than with file(DOWNLOAD ... EXPECTED_HASH)
# so that a network failure and a wrong file can be told apart.
#
# Plain CMake, usable from CMakeLists.txt and from cmake -P scripts.
function(gb_fetch urls dest sha256 result_var)
  string(TOLOWER "${sha256}" expected)

  if(EXISTS "${dest}")
    file(SHA256 "${dest}" actual)
    if(actual STREQUAL expected)
      set(${result_var} OK PARENT_SCOPE)
      return()
    endif()
    message(STATUS "gb_fetch: cached ${dest} has a wrong SHA-256, "
                   "downloading it again")
    file(REMOVE "${dest}")
  endif()

  set(partial "${dest}.part")
  foreach(url IN LISTS urls)
    file(REMOVE "${partial}")
    file(DOWNLOAD "${url}" "${partial}"
         STATUS status
         TLS_VERIFY ON
         TIMEOUT 300
         INACTIVITY_TIMEOUT 60)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
      list(GET status 1 reason)
      message(STATUS "gb_fetch: cannot download ${url}: ${reason}")
      continue()
    endif()

    file(SHA256 "${partial}" actual)
    if(NOT actual STREQUAL expected)
      message(STATUS "gb_fetch: ${url} has SHA-256 ${actual}, "
                     "expected ${expected}; file rejected")
      file(REMOVE "${partial}")
      set(${result_var} BAD_HASH PARENT_SCOPE)
      return()
    endif()

    file(RENAME "${partial}" "${dest}")
    set(${result_var} OK PARENT_SCOPE)
    return()
  endforeach()

  file(REMOVE "${partial}")
  set(${result_var} UNREACHABLE PARENT_SCOPE)
endfunction()

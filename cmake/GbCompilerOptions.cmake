# Strict, portable compiler configuration shared by every gb-c target.
#
# AGENTS.md rules enforced here:
#   - Strict ISO C17 (or C11 as a fallback), no GNU extensions.
#   - -Wall -Wextra -pedantic -Werror.
#   - Development builds with UBSan and ASan.

set(GB_C_STANDARD "17" CACHE STRING "ISO C standard to build with (17 or 11)")
set_property(CACHE GB_C_STANDARD PROPERTY STRINGS 17 11)
if(NOT GB_C_STANDARD MATCHES "^(11|17)$")
  message(FATAL_ERROR "GB_C_STANDARD must be 11 or 17, got '${GB_C_STANDARD}'")
endif()

option(GB_WERROR "Treat compiler warnings as errors" ON)

set(GB_SANITIZE "" CACHE STRING
    "Semicolon-separated sanitizers to enable (address, undefined)")

set(GB_EXPECTED_BYTE_ORDER "" CACHE STRING
    "Byte order the test machine must have (BIG_ENDIAN, LITTLE_ENDIAN or empty to skip the check)")
set_property(CACHE GB_EXPECTED_BYTE_ORDER PROPERTY STRINGS "" BIG_ENDIAN LITTLE_ENDIAN)

set(GB_EXPECTED_DATA_MODEL "" CACHE STRING
    "C data model the test machine must have (LP64, ILP32, LLP64 or empty to skip the check)")
set_property(CACHE GB_EXPECTED_DATA_MODEL PROPERTY STRINGS "" LP64 ILP32 LLP64)

set(GB_EXPECTED_CHAR_SIGN "" CACHE STRING
    "Signedness of plain char on the test machine (SIGNED, UNSIGNED or empty to skip the check)")
set_property(CACHE GB_EXPECTED_CHAR_SIGN PROPERTY STRINGS "" SIGNED UNSIGNED)

if(NOT CMAKE_C_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
  message(FATAL_ERROR
          "Unsupported compiler '${CMAKE_C_COMPILER_ID}'. "
          "gb-c currently supports GCC and Clang.")
endif()

# -std=c17 / -std=c11 and never -std=gnu*. These variables initialise the
# C_STANDARD / C_STANDARD_REQUIRED / C_EXTENSIONS properties of every target
# created afterwards. A compile feature (c_std_17) alone is NOT enough: CMake
# considers it satisfied by the compiler's default dialect (gnu17 on current
# GCC/Clang) and then emits no -std flag at all. tests/unit/test_build_mode.c
# guards against that regression.
set(CMAKE_C_STANDARD ${GB_C_STANDARD})
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Interface target carrying warnings and sanitizers; every gb-c target
# links to it.
add_library(gb_compile_options INTERFACE)

target_compile_options(gb_compile_options INTERFACE
  -Wall -Wextra -pedantic
  $<$<BOOL:${GB_WERROR}>:-Werror>)

if(GB_SANITIZE)
  foreach(san IN LISTS GB_SANITIZE)
    if(NOT san MATCHES "^(address|undefined)$")
      message(FATAL_ERROR "Unknown sanitizer '${san}' in GB_SANITIZE")
    endif()
  endforeach()
  list(JOIN GB_SANITIZE "," gb_san_list)
  # -fno-sanitize-recover=all: the first report aborts the process, so a
  # sanitizer finding always turns the test red instead of only printing.
  set(gb_san_flags
      -fsanitize=${gb_san_list}
      -fno-sanitize-recover=all
      -fno-omit-frame-pointer)
  target_compile_options(gb_compile_options INTERFACE ${gb_san_flags})
  # A cross toolchain file may add link options its sanitizer runtime
  # needs (see cmake/toolchains/powerpc-linux-gnu.cmake).
  target_link_options(gb_compile_options INTERFACE
    ${gb_san_flags} ${GB_SANITIZE_EXTRA_LINK_OPTIONS})
endif()

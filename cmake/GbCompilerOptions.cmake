# Strict, portable compiler configuration shared by every gb-c target.
#
# AGENTS.md rules enforced here:
#   - Strict ISO C17 (or C11 as a fallback), no GNU extensions.
#   - -Wall -Wextra -pedantic -Werror.

set(GB_C_STANDARD "17" CACHE STRING "ISO C standard to build with (17 or 11)")
set_property(CACHE GB_C_STANDARD PROPERTY STRINGS 17 11)
if(NOT GB_C_STANDARD MATCHES "^(11|17)$")
  message(FATAL_ERROR "GB_C_STANDARD must be 11 or 17, got '${GB_C_STANDARD}'")
endif()

option(GB_WERROR "Treat compiler warnings as errors" ON)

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

# Interface target carrying warnings; every gb-c target
# links to it.
add_library(gb_compile_options INTERFACE)

target_compile_options(gb_compile_options INTERFACE
  -Wall -Wextra -pedantic
  $<$<BOOL:${GB_WERROR}>:-Werror>)

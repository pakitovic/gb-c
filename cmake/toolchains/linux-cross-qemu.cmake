# Shared part of the Linux cross toolchains used by CI to run gb-c on
# machine models the hosted runners do not have (big-endian, 32-bit,
# unsigned plain char). Each toolchain file sets GB_CROSS_PROCESSOR,
# GB_CROSS_TRIPLE (Debian's GNU triple) and GB_CROSS_QEMU (the qemu-user
# binary), then includes this file.
#
# Tests are run through QEMU user-mode emulation: CTest prefixes every test
# command with CMAKE_CROSSCOMPILING_EMULATOR. Requires the Debian/Ubuntu
# packages gcc-<triple> and qemu-user.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR ${GB_CROSS_PROCESSOR})

set(CMAKE_C_COMPILER ${GB_CROSS_TRIPLE}-gcc)

# Debian installs the target sysroot (libc, libubsan...) here.
set(GB_CROSS_SYSROOT /usr/${GB_CROSS_TRIPLE})
set(CMAKE_FIND_ROOT_PATH ${GB_CROSS_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# -L tells qemu where the target's dynamic loader and shared libraries are.
set(CMAKE_CROSSCOMPILING_EMULATOR ${GB_CROSS_QEMU} -L ${GB_CROSS_SYSROOT})

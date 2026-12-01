# Cross toolchain for s390x (IBM Z, big-endian) Linux, used by CI to prove
# that gb-c builds and runs on a big-endian target (AGENTS.md rule 4).
#
# Tests are run through QEMU user-mode emulation: CTest prefixes every test
# command with CMAKE_CROSSCOMPILING_EMULATOR. Requires the Debian/Ubuntu
# packages gcc-s390x-linux-gnu and qemu-user.

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR s390x)

set(GB_S390X_TRIPLE s390x-linux-gnu)
set(CMAKE_C_COMPILER ${GB_S390X_TRIPLE}-gcc)

# Debian installs the target sysroot (libc, libubsan...) here.
set(GB_S390X_SYSROOT /usr/${GB_S390X_TRIPLE})
set(CMAKE_FIND_ROOT_PATH ${GB_S390X_SYSROOT})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# -L tells qemu where the target's dynamic loader and shared libraries are.
set(CMAKE_CROSSCOMPILING_EMULATOR qemu-s390x -L ${GB_S390X_SYSROOT})

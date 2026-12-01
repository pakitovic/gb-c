# Cross toolchain for s390x (IBM Z) Linux: big-endian, LP64, unsigned plain
# char. Used by CI to prove that gb-c builds and runs on a big-endian target
# (AGENTS.md rule 4). Packages: gcc-s390x-linux-gnu, qemu-user.

set(GB_CROSS_PROCESSOR s390x)
set(GB_CROSS_TRIPLE s390x-linux-gnu)
set(GB_CROSS_QEMU qemu-s390x)
include(${CMAKE_CURRENT_LIST_DIR}/linux-cross-qemu.cmake)

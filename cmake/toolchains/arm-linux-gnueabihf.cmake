# Cross toolchain for 32-bit ARM Linux (ARMv7, hard float): little-endian,
# ILP32, unsigned plain char. The closest Linux model to the 3DS's ARM11.
# Packages: gcc-arm-linux-gnueabihf, qemu-user.

set(GB_CROSS_PROCESSOR arm)
set(GB_CROSS_TRIPLE arm-linux-gnueabihf)
set(GB_CROSS_QEMU qemu-arm)
include(${CMAKE_CURRENT_LIST_DIR}/linux-cross-qemu.cmake)

# ASan works under qemu-arm, but LeakSanitizer does not (it needs ptrace-like
# thread suspension that QEMU user mode does not provide), so the
# arm32-asan-ubsan test preset sets ASAN_OPTIONS=detect_leaks=0. Leak checks
# still run on the native Linux jobs.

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
# still run on the native Linux jobs. It also sets
# detect_stack_use_after_return=0: the fake stack that check gives every
# function with an addressable local costs tens of microseconds a call
# under qemu-arm, and gb_apu_run(), which runs at the end of every
# gb_step(), has two such arrays: Blargg cpu_instrs took 800 s instead of
# 104 s and the job went past its 45 minutes. The native ASan jobs keep the
# check.

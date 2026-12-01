# Cross toolchain for 32-bit PowerPC Linux: big-endian, ILP32, unsigned
# plain char. The closest Linux model to the Wii U's PowerPC 750 (Espresso).
# Packages: gcc-powerpc-linux-gnu, qemu-user.

set(GB_CROSS_PROCESSOR powerpc)
set(GB_CROSS_TRIPLE powerpc-linux-gnu)
set(GB_CROSS_QEMU qemu-ppc)
include(${CMAKE_CURRENT_LIST_DIR}/linux-cross-qemu.cmake)

# Ubuntu 24.04's libubsan for 32-bit PowerPC calls __atomic_load_8 and
# __atomic_compare_exchange_8 (64-bit atomics have no native instruction
# here) but is not linked against libatomic. Link it explicitly when a
# sanitizer is on; --no-as-needed keeps it although gb-c's own objects do
# not reference it. Packaging gap of the runtime, not of gb-c code.
set(GB_SANITIZE_EXTRA_LINK_OPTIONS
    "-Wl,--push-state,--no-as-needed" "-latomic" "-Wl,--pop-state")

# sameboy-compare: runs SameBoy and gb-c side by side, instruction by
# instruction, and stops at the first divergence; also dumps SameBoy's
# post-boot state (docs/research/phase-1.md, D5 and "D5 refined for gate
# criteria 4 and 5").

# Trace entries and the comparator: strict C17 like the rest of the
# repository, no SameBoy, unit-tested on synthetic traces
# (tests/sameboy-compare/) on every CI job.
add_library(gbsc STATIC compare.c rom.c)
target_include_directories(gbsc PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(gbsc PUBLIC gb_compile_options)

# Self-tests of tools/sameboy-compare (docs/ROADMAP.md, phase 1 gate,
# criteria 4 and 5; docs/research/phase-1.md, "D5 refined for gate criteria
# 4 and 5").

# --- Unit tests: comparator on synthetic traces, no SameBoy -------------------
gb_add_test(test_sameboy_compare test_compare.c)
target_link_libraries(test_sameboy_compare PRIVATE gbsc)
set_tests_properties(test_sameboy_compare PROPERTIES LABELS "phase1;sameboy-compare")

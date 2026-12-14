# Development tools: outside the core, never linked into it (AGENTS.md,
# rule 9).
add_subdirectory(common)
add_subdirectory(gb-romtest)
add_subdirectory(sameboy-compare)
add_subdirectory(link-bench)
# Off by default: an on-demand consultation tool, never a gate (README).
add_subdirectory(docboy-compare)

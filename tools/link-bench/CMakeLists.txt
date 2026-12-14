# gb-link-bench: how fast one core runs and what running several in step
# costs (docs/research/phase-14.md, "Measurements", D10). Built on every
# target so it keeps compiling, and never run as a test: CI machines
# vary, so its figures are read on the maintainer's machine.
add_executable(gb-link-bench main.c)
target_link_libraries(gb-link-bench PRIVATE gb::link gb::core
  gb_compile_options)
if(MSVC)
  target_compile_definitions(gb-link-bench PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

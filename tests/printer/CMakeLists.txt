# The Game Boy Printer library (include/gb/gb_printer.h;
# docs/research/phase-18.md, D7, "Step 1 as built").

# It needs no core, so not gb_add_test(), which links it.
add_executable(test_printer test_printer.c)
target_link_libraries(test_printer PRIVATE gbt gb::printer gb_compile_options)
add_test(NAME test_printer COMMAND test_printer)
set_tests_properties(test_printer PROPERTIES LABELS "phase18;printer")

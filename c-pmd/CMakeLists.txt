set(SRCS pmd.c file_scanner.c java_lexer.c rule_engine.c reporter.c alloc_track.c)

add_executable(pmd ${SRCS})

# Tests
add_executable(test_scanner_main test_scanner_main.c file_scanner.c java_lexer.c alloc_track.c)
add_test(NAME pmd_scanner COMMAND test_scanner_main)

add_executable(test_rules_main test_rules_main.c file_scanner.c java_lexer.c rule_engine.c
               reporter.c alloc_track.c)
add_test(NAME pmd_rules COMMAND test_rules_main)

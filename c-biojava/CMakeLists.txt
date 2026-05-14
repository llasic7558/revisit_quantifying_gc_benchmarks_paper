set(SRCS biojava.c fasta.c properties.c constraints.c formatter.c alloc_track.c)

add_executable(biojava ${SRCS})
target_link_libraries(biojava PRIVATE m)

# Unit tests
add_executable(test_fasta_main      test_fasta_main.c      fasta.c constraints.c alloc_track.c)
target_link_libraries(test_fasta_main PRIVATE m)
add_test(NAME biojava_fasta      COMMAND test_fasta_main      WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(biojava_fasta      PROPERTIES LABELS "unit")

add_executable(test_formatter_main  test_formatter_main.c  formatter.c alloc_track.c)
target_link_libraries(test_formatter_main PRIVATE m)
add_test(NAME biojava_formatter  COMMAND test_formatter_main  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(biojava_formatter  PROPERTIES LABELS "unit")

add_executable(test_properties_main test_properties_main.c properties.c constraints.c alloc_track.c)
target_link_libraries(test_properties_main PRIVATE m)
add_test(NAME biojava_properties COMMAND test_properties_main WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(biojava_properties PROPERTIES LABELS "unit")

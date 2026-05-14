set(A1_SRCS
    main.cpp
    fasta.cpp
    properties.cpp
    formatter.cpp
    protein_sequence.cpp
    constraints.cpp)

set(A1_TEST_SRCS
    fasta.cpp
    properties.cpp
    formatter.cpp
    protein_sequence.cpp
    constraints.cpp)

function(a1_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
  target_compile_options(${TARGET} PRIVATE ${CPP_BIOJAVA_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

# Primary -O2 + glibc
add_executable(biojava_a1 ${A1_SRCS})
a1_configure(biojava_a1 -O2)

# Opt sensitivity
add_executable(biojava_a1_O0 ${A1_SRCS})
a1_configure(biojava_a1_O0 -O0)

add_executable(biojava_a1_O3 ${A1_SRCS})
a1_configure(biojava_a1_O3 -O3)

# Allocator variants at -O2.  add_allocator_variants creates targets whose
# SRCS compile fresh — we re-apply O2 and the output dir after the fact.
add_allocator_variants(biojava_a1 SRCS ${A1_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check m)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET biojava_a1_${var})
    set_target_properties(biojava_a1_${var} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(biojava_a1_${var} PRIVATE ${CPP_BIOJAVA_WARNINGS} -O2)
  endif()
endforeach()

# Tests
add_executable(cpp_biojava_a1_test_fasta      test_fasta_main.cpp      ${A1_TEST_SRCS})
a1_configure(cpp_biojava_a1_test_fasta -O0)
add_test(NAME cpp_biojava_a1_fasta COMMAND cpp_biojava_a1_test_fasta WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_biojava_a1_test_properties test_properties_main.cpp ${A1_TEST_SRCS})
a1_configure(cpp_biojava_a1_test_properties -O0)
add_test(NAME cpp_biojava_a1_properties COMMAND cpp_biojava_a1_test_properties WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_biojava_a1_test_formatter  test_formatter_main.cpp  ${A1_TEST_SRCS})
a1_configure(cpp_biojava_a1_test_formatter -O0)
add_test(NAME cpp_biojava_a1_formatter COMMAND cpp_biojava_a1_test_formatter WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

foreach(t cpp_biojava_a1_fasta cpp_biojava_a1_properties cpp_biojava_a1_formatter)
  set_tests_properties(${t} PROPERTIES LABELS "unit")
endforeach()

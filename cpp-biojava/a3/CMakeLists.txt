set(A3_SRCS
    Main.cpp
    FastaReader.cpp
    PeptidePropertiesImpl.cpp
    Formatter.cpp
    ProteinSequence.cpp
    AminoAcidCompound.cpp
    AminoAcidCompoundSet.cpp
    Constraints.cpp)

set(A3_LIB_SRCS
    FastaReader.cpp
    PeptidePropertiesImpl.cpp
    Formatter.cpp
    ProteinSequence.cpp
    AminoAcidCompound.cpp
    AminoAcidCompoundSet.cpp
    Constraints.cpp)

function(a3_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
  target_compile_options(${TARGET} PRIVATE ${CPP_BIOJAVA_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

# Primary -O2 + glibc
add_executable(biojava_a3 ${A3_SRCS})
a3_configure(biojava_a3 -O2)

# Opt sensitivity
add_executable(biojava_a3_O0 ${A3_SRCS})
a3_configure(biojava_a3_O0 -O0)

add_executable(biojava_a3_O3 ${A3_SRCS})
a3_configure(biojava_a3_O3 -O3)

# Allocator variants at -O2
add_allocator_variants(biojava_a3 SRCS ${A3_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check m)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET biojava_a3_${var})
    set_target_properties(biojava_a3_${var} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(biojava_a3_${var} PRIVATE ${CPP_BIOJAVA_WARNINGS} -O2)
  endif()
endforeach()

# Compound interning test
add_executable(cpp_biojava_a3_test_compound_interning
    test_compound_interning_main.cpp
    AminoAcidCompound.cpp
    AminoAcidCompoundSet.cpp
    Constraints.cpp)
a3_configure(cpp_biojava_a3_test_compound_interning -O0)
add_test(NAME cpp_biojava_a3_compound_interning
         COMMAND cpp_biojava_a3_test_compound_interning)
set_tests_properties(cpp_biojava_a3_compound_interning PROPERTIES LABELS "unit")

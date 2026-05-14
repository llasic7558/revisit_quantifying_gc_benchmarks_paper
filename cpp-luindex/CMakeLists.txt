# cpp-luindex — C++ Lucene indexing driver (Phase 8)
#
# Mirrors DaCapo's Luindex.java. Walks line-doc input files, indexes each
# document via cpp-common IndexWriter (Phase 7), and produces a Lucene-format
# directory readable by stock Java DirectoryReader and cpp-lusearch.

set(CPP_LUINDEX_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# LinedocParser library — parses "title\tdate\tbody" lines
add_library(cpp_luindex_linedoc_parser STATIC LinedocParser.cpp)
target_include_directories(cpp_luindex_linedoc_parser PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_luindex_linedoc_parser PRIVATE ${CPP_LUINDEX_WARNINGS})

# Luindex core library — drive IndexWriter end-to-end
add_library(cpp_luindex_core STATIC Luindex.cpp)
target_include_directories(cpp_luindex_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    # Need cpp-common/lucene headers for Lucene includes
    ${CMAKE_SOURCE_DIR}/cpp-common/lucene)
target_compile_options(cpp_luindex_core PRIVATE ${CPP_LUINDEX_WARNINGS})
target_link_libraries(cpp_luindex_core PUBLIC
    cpp_luindex_linedoc_parser
    cpp_common_lucene_index_writer
    cpp_common_lucene_documents_writer
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_document
    cpp_common_lucene_standard_analyzer
    cpp_common_lucene_fs_directory)

# Main executable
# RUNTIME_OUTPUT_DIRECTORY intentionally NOT set — default places the binary at
# ${CMAKE_BINARY_DIR}/cpp-luindex/cpp_luindex, so Debug (build/) and Release
# (build-release/) builds don't clobber each other's binaries.
add_executable(cpp_luindex main.cpp)
target_link_libraries(cpp_luindex PRIVATE cpp_luindex_core)
target_compile_options(cpp_luindex PRIVATE ${CPP_LUINDEX_WARNINGS})
# Disable LTO on the executables — under LTO + static archives, gcc/ld
# misses some constructor symbols from cpp_common_lucene_{freq_prox_fields,
# blocktree_terms_enum} even when the libraries are explicitly linked.
# The static-archive object discovery should be deterministic at -O3 alone.
set_target_properties(cpp_luindex PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)

# Allocator variants — mirrors cpp-lusearch. Produces cpp_luindex_mimalloc,
# cpp_luindex_jemalloc, cpp_luindex_tcmalloc when the corresponding library is
# detected by pkg-config. Used by perf_harness to compare malloc implementations
# against Java GC variants for the Hertz-Berger-style wallclock-vs-heap chart.
add_allocator_variants(cpp_luindex SRCS main.cpp
  LIBS cpp_luindex_core)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET cpp_luindex_${var})
    target_compile_options(cpp_luindex_${var} PRIVATE ${CPP_LUINDEX_WARNINGS} -O2)
    set_target_properties(cpp_luindex_${var} PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)
  endif()
endforeach()

# Unit test: LinedocParser
add_executable(cpp_luindex_test_linedoc_parser test_linedoc_parser_main.cpp)
target_link_libraries(cpp_luindex_test_linedoc_parser PRIVATE cpp_luindex_linedoc_parser)
target_compile_options(cpp_luindex_test_linedoc_parser PRIVATE ${CPP_LUINDEX_WARNINGS})
add_test(NAME cpp_luindex_linedoc_parser COMMAND cpp_luindex_test_linedoc_parser)
set_tests_properties(cpp_luindex_linedoc_parser PROPERTIES LABELS "unit")

# Phase 8 EXIT GATE: smoke test — index tiny_corpus.txt then verify via DirectoryReader
add_executable(cpp_luindex_test_smoke test_cpp_luindex_smoke_main.cpp)
target_include_directories(cpp_luindex_test_smoke PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/cpp-common/lucene
    # cpplusearch headers (DirectoryReader, LuceneTerms, etc.)
    ${CMAKE_SOURCE_DIR}/cpp-lusearch)
target_compile_options(cpp_luindex_test_smoke PRIVATE ${CPP_LUINDEX_WARNINGS})
target_link_libraries(cpp_luindex_test_smoke PRIVATE
    # Write side
    cpp_luindex_core
    # Read side — mirror cpp_common_lucene_test_index_writer_round_trip
    cpp_lusearch_directory_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec)
add_test(NAME cpp_luindex_smoke
         COMMAND cpp_luindex_test_smoke
                 ${CMAKE_CURRENT_SOURCE_DIR}/test_fixtures/tiny_corpus.txt)
set_tests_properties(cpp_luindex_smoke PROPERTIES LABELS "unit")

# Phase 9 Task 3: regression probe for TextField stored=false field lookup
add_executable(cpp_luindex_test_phase9_stored_false_probe
               test_phase9_stored_false_probe_main.cpp)
target_include_directories(cpp_luindex_test_phase9_stored_false_probe PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/cpp-common/lucene
    ${CMAKE_SOURCE_DIR}/cpp-lusearch)
target_compile_options(cpp_luindex_test_phase9_stored_false_probe PRIVATE ${CPP_LUINDEX_WARNINGS})
target_link_libraries(cpp_luindex_test_phase9_stored_false_probe PRIVATE
    cpp_luindex_core
    cpp_lusearch_directory_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec)
add_test(NAME cpp_luindex_phase9_stored_false_probe
         COMMAND cpp_luindex_test_phase9_stored_false_probe)
set_tests_properties(cpp_luindex_phase9_stored_false_probe PROPERTIES LABELS "unit")

# Phase 9 Task 4: regression probe for StandardAnalyzer end-to-end indexing
add_executable(cpp_luindex_test_phase9_standard_analyzer_probe
               test_phase9_standard_analyzer_probe_main.cpp)
target_include_directories(cpp_luindex_test_phase9_standard_analyzer_probe PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/cpp-common/lucene
    ${CMAKE_SOURCE_DIR}/cpp-lusearch)
target_compile_options(cpp_luindex_test_phase9_standard_analyzer_probe PRIVATE ${CPP_LUINDEX_WARNINGS})
target_link_libraries(cpp_luindex_test_phase9_standard_analyzer_probe PRIVATE
    cpp_luindex_core
    cpp_lusearch_directory_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec)
add_test(NAME cpp_luindex_phase9_standard_analyzer_probe
         COMMAND cpp_luindex_test_phase9_standard_analyzer_probe)
set_tests_properties(cpp_luindex_phase9_standard_analyzer_probe PROPERTIES LABELS "unit")

# Phase 9 Task 4: token-stream dump tool — isolates analyzer behaviour
# from IndexingChain. Cross-checked against java_reference/DumpTokens.java.
add_executable(cpp_luindex_test_phase9_standard_analyzer_dump
               test_phase9_standard_analyzer_dump_main.cpp)
target_include_directories(cpp_luindex_test_phase9_standard_analyzer_dump PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/cpp-common/lucene)
target_compile_options(cpp_luindex_test_phase9_standard_analyzer_dump PRIVATE ${CPP_LUINDEX_WARNINGS})
target_link_libraries(cpp_luindex_test_phase9_standard_analyzer_dump PRIVATE
    cpp_common_lucene_standard_analyzer)
add_test(NAME cpp_luindex_phase9_standard_analyzer_dump
         COMMAND cpp_luindex_test_phase9_standard_analyzer_dump)
set_tests_properties(cpp_luindex_phase9_standard_analyzer_dump PROPERTIES LABELS "unit")

# Phase 9 four-way equivalence gate. Slow (launches Java + builds two
# indexes) so it runs only via the test-cpp-luindex-phase9 umbrella.
add_test(
    NAME    cpp_luindex_phase9_equivalence
    COMMAND pytest -x -q test_cpp_luindex_equivalence.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)
set_tests_properties(cpp_luindex_phase9_equivalence PROPERTIES
    LABELS "phase9;slow;equivalence")

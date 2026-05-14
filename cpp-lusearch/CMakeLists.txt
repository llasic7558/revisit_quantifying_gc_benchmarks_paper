# cpp-lusearch — C++ shared_ptr port of Lucene 9.x search path.
#
# Phase 0: stub only. main.cpp prints a "not yet implemented" message.
# Phases 1–7 fill in the Lucene class graph per the design brief:
#   docs/superpowers/specs/2026-04-23-cpp-lusearch-design.md

# Phase 3 Task 13: gate the simplified-format (legacy) reader path.
# OFF by default — Phase 3's Lucene-native path is production code.
# Turn ON to restore the Phase 1/2 SimplifiedInvIndex reader and its tests.
# Phase 9 will delete this code entirely per the design spec.
option(CPP_LUSEARCH_LEGACY_FORMAT "Build the simplified-format reader path (Phase gamma/delta legacy)" OFF)
if(CPP_LUSEARCH_LEGACY_FORMAT)
    add_compile_definitions(CPP_LUSEARCH_LEGACY_FORMAT)
endif()

set(CPP_LUSEARCH_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

set(CPP_LUSEARCH_SRCS main.cpp)

function(cpp_lusearch_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
  target_compile_options(${TARGET} PRIVATE ${CPP_LUSEARCH_WARNINGS} ${OPT})
  # RUNTIME_OUTPUT_DIRECTORY intentionally NOT set — default places the binary
  # at ${CMAKE_BINARY_DIR}/cpp-lusearch/<name>, so Debug (build/) and Release
  # (build-release/) builds don't clobber each other's binaries.
endfunction()

add_executable(cpp_lusearch ${CPP_LUSEARCH_SRCS})
cpp_lusearch_configure(cpp_lusearch -O2)

# Phase α: link the foundation layer into the main cpp_lusearch binary.
# Phase β: add IndexReader hierarchy + BM25 scoring libs.
# Phase γ: add search path (TermScorer, TermQuery, IndexSearcher, QueryParser,
#           QueryLoader) + pthread.
# Library list reused for cpp_lusearch + allocator variants. Phase δ will
# extend this with the collector stack (HitQueue, TopDocs, TopDocsCollector,
# TopScoreDocCollector, Collector).
# Phase δ collector libs (top_docs, top_docs_collector, top_score_doc_collector,
# hit_queue) are intentionally omitted — they come in transitively via
# cpp_lusearch_index_searcher's PUBLIC deps. Listing them here too produces
# macOS ld warnings about duplicate libraries.
if(CPP_LUSEARCH_LEGACY_FORMAT)
    set(CPP_LUSEARCH_INVINDEX_LIB cpp_lusearch_invindex)
else()
    set(CPP_LUSEARCH_INVINDEX_LIB "")
endif()

set(CPP_LUSEARCH_LIBS
    cpp_lusearch_terms cpp_lusearch_postings_enum ${CPP_LUSEARCH_INVINDEX_LIB}
    cpp_common_lucene_term cpp_common_lucene_bytesref
    cpp_lusearch_segment_reader cpp_lusearch_leaf_reader cpp_lusearch_index_reader
    cpp_common_lucene_bm25 cpp_common_lucene_similarity
    cpp_common_lucene_sim_scorer cpp_common_lucene_small_float
    cpp_lusearch_term_scorer cpp_lusearch_term_states cpp_lusearch_term_query
    cpp_lusearch_boolean_query cpp_lusearch_reader_util
    cpp_lusearch_index_searcher cpp_lusearch_query_parser
    cpp_lusearch_query_loader
    cpp_common_lucene_weight cpp_common_lucene_scorer
    cpp_common_lucene_disi cpp_common_lucene_bulk_scorer
    cpp_common_lucene_leaf_sim_scorer cpp_common_lucene_query
    cpp_common_lucene_fast_char_stream
    pthread)

target_link_libraries(cpp_lusearch PRIVATE ${CPP_LUSEARCH_LIBS})

# Allocator variants at -O2 (same pattern as cpp-biojava).
add_allocator_variants(cpp_lusearch SRCS ${CPP_LUSEARCH_SRCS}
  LIBS cpp_common_alloc_track cpp_common_mallinfo_check m)
foreach(var mimalloc jemalloc tcmalloc)
  if(TARGET cpp_lusearch_${var})
    # RUNTIME_OUTPUT_DIRECTORY intentionally NOT set (see note in
    # cpp_lusearch_configure above).
    target_compile_options(cpp_lusearch_${var} PRIVATE ${CPP_LUSEARCH_WARNINGS} -O2)
    target_link_libraries(cpp_lusearch_${var} PRIVATE ${CPP_LUSEARCH_LIBS})
  endif()
endforeach()

# SimplifiedInvIndex — L3 below-codec reader. Reads c-luindex's binary format.
# Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
if(CPP_LUSEARCH_LEGACY_FORMAT)
add_library(cpp_lusearch_invindex STATIC SimplifiedInvIndex.cpp)
target_include_directories(cpp_lusearch_invindex PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_invindex PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_invindex PUBLIC cpp_common_lucene_bytesref)

add_executable(cpp_lusearch_test_simplified_invindex test_simplified_invindex_main.cpp)
target_link_libraries(cpp_lusearch_test_simplified_invindex PRIVATE cpp_lusearch_invindex)
target_compile_options(cpp_lusearch_test_simplified_invindex PRIVATE ${CPP_LUSEARCH_WARNINGS})
# Note: test relies on c-luindex's small index at c-luindex/index/. It skips
# gracefully if absent, so no data dependency in CMake.
add_test(NAME cpp_lusearch_simplified_invindex
         COMMAND cpp_lusearch_test_simplified_invindex
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_simplified_invindex PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (invindex)

# Terms abstract + SimplifiedInvIndexTerms concrete.
# The library target itself is unconditional (used by LuceneTerms etc.);
# only the invindex link-dep and legacy test exe are gated.
add_library(cpp_lusearch_terms STATIC Terms.cpp)
target_include_directories(cpp_lusearch_terms PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_terms PRIVATE ${CPP_LUSEARCH_WARNINGS})
if(CPP_LUSEARCH_LEGACY_FORMAT)
    target_link_libraries(cpp_lusearch_terms PUBLIC cpp_lusearch_invindex)
else()
    target_link_libraries(cpp_lusearch_terms PUBLIC cpp_common_lucene_bytesref)
endif()

if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_terms test_terms_main.cpp)
target_link_libraries(cpp_lusearch_test_terms PRIVATE cpp_lusearch_terms)
target_compile_options(cpp_lusearch_test_terms PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_terms
         COMMAND cpp_lusearch_test_terms
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_terms PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_terms)

# PostingsEnum abstract + SimplifiedInvIndexPostingsEnum concrete.
# Same pattern: library unconditional, invindex dep + legacy test gated.
add_library(cpp_lusearch_postings_enum STATIC PostingsEnum.cpp)
target_include_directories(cpp_lusearch_postings_enum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_postings_enum PRIVATE ${CPP_LUSEARCH_WARNINGS})
if(CPP_LUSEARCH_LEGACY_FORMAT)
    target_link_libraries(cpp_lusearch_postings_enum PUBLIC cpp_lusearch_invindex)
else()
    target_link_libraries(cpp_lusearch_postings_enum PUBLIC cpp_common_lucene_bytesref)
endif()

# Wire Terms to PostingsEnum now that the stub is replaced.
target_link_libraries(cpp_lusearch_terms PUBLIC cpp_lusearch_postings_enum)

if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_postings_enum test_postings_enum_main.cpp)
target_link_libraries(cpp_lusearch_test_postings_enum PRIVATE cpp_lusearch_postings_enum)
target_compile_options(cpp_lusearch_test_postings_enum PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_postings_enum
         COMMAND cpp_lusearch_test_postings_enum
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_postings_enum PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_postings_enum)

# IndexReader abstract — narrowed to Phase β/γ search-path surface.
add_library(cpp_lusearch_index_reader STATIC IndexReader.cpp)
target_include_directories(cpp_lusearch_index_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_index_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_index_reader PUBLIC cpp_common_lucene_term)

# LeafReader abstract + SegmentReader concrete (wraps SimplifiedInvIndex).
add_library(cpp_lusearch_leaf_reader STATIC LeafReader.cpp)
target_include_directories(cpp_lusearch_leaf_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_leaf_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_leaf_reader PUBLIC
    cpp_lusearch_index_reader cpp_lusearch_terms)

# cpp_lusearch_segment_reader is unconditional (needed by IndexSearcher etc.);
# only the invindex link-dep and legacy test exe are gated.
add_library(cpp_lusearch_segment_reader STATIC SegmentReader.cpp)
target_include_directories(cpp_lusearch_segment_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_segment_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
if(CPP_LUSEARCH_LEGACY_FORMAT)
    target_link_libraries(cpp_lusearch_segment_reader PUBLIC
        cpp_lusearch_leaf_reader cpp_lusearch_invindex
        # Phase 3: cpp-common Phase 2 codec libs — BlockTree terms, postings,
        # norms, stored-fields, Lucene95 codec, segment infos, field infos,
        # compound format, and filesystem directory.
        cpp_common_lucene_blocktree_terms_reader
        cpp_common_lucene_blocktree_terms_enum
        cpp_common_lucene_lucene90_postings_reader
        cpp_common_lucene_lucene90_norms
        cpp_common_lucene_compressing_stored_fields
        cpp_common_lucene_lucene95_codec
        cpp_common_lucene_segment_infos
        cpp_common_lucene_lucene90_segment_info_format
        cpp_common_lucene_lucene90_field_infos_format
        cpp_common_lucene_lucene90_compound_format
        cpp_common_lucene_fs_directory)
else()
    target_link_libraries(cpp_lusearch_segment_reader PUBLIC
        cpp_lusearch_leaf_reader
        # Phase 3: cpp-common Phase 2 codec libs — BlockTree terms, postings,
        # norms, stored-fields, Lucene95 codec, segment infos, field infos,
        # compound format, and filesystem directory.
        cpp_common_lucene_blocktree_terms_reader
        cpp_common_lucene_blocktree_terms_enum
        cpp_common_lucene_lucene90_postings_reader
        cpp_common_lucene_lucene90_norms
        cpp_common_lucene_compressing_stored_fields
        cpp_common_lucene_lucene95_codec
        cpp_common_lucene_segment_infos
        cpp_common_lucene_lucene90_segment_info_format
        cpp_common_lucene_lucene90_field_infos_format
        cpp_common_lucene_lucene90_compound_format
        cpp_common_lucene_fs_directory)
endif()

if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_segment_reader test_segment_reader_main.cpp)
target_link_libraries(cpp_lusearch_test_segment_reader PRIVATE
    cpp_lusearch_segment_reader cpp_lusearch_postings_enum)
target_compile_options(cpp_lusearch_test_segment_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_segment_reader
         COMMAND cpp_lusearch_test_segment_reader
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_segment_reader PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_segment_reader)

# TermScorer — concrete Scorer backed by PostingsEnum + LeafSimScorer.
# HOT per REACHABLE_SET.md (23 samples at .score in the JFR profile).
add_library(cpp_lusearch_term_scorer STATIC TermScorer.cpp)
target_include_directories(cpp_lusearch_term_scorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_term_scorer PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_term_scorer PUBLIC
    cpp_lusearch_postings_enum
    cpp_common_lucene_scorer
    cpp_common_lucene_leaf_sim_scorer)

if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_term_scorer test_term_scorer_main.cpp)
target_link_libraries(cpp_lusearch_test_term_scorer PRIVATE
    cpp_lusearch_term_scorer cpp_lusearch_segment_reader
    cpp_common_lucene_bm25)
target_compile_options(cpp_lusearch_test_term_scorer PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_term_scorer
         COMMAND cpp_lusearch_test_term_scorer
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_term_scorer PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_term_scorer)

# TermStates — per-term aggregate stats over the (single) leaf. HOT (4 samples).
add_library(cpp_lusearch_term_states STATIC TermStates.cpp)
target_include_directories(cpp_lusearch_term_states PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_term_states PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_term_states PUBLIC
    cpp_lusearch_index_reader cpp_common_lucene_term)

if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_term_states test_term_states_main.cpp)
target_link_libraries(cpp_lusearch_test_term_states PRIVATE
    cpp_lusearch_term_states cpp_lusearch_segment_reader)
target_compile_options(cpp_lusearch_test_term_states PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_term_states
         COMMAND cpp_lusearch_test_term_states
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_term_states PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_term_states)

# TermQuery + TermWeight: source files committed here, library + test target
# deferred to Task 6 (requires IndexSearcher.hpp which Task 6 creates).

# BooleanQuery — Rule 3 stub. Not reached on DaCapo lusearch default.
add_library(cpp_lusearch_boolean_query STATIC BooleanQuery.cpp)
target_include_directories(cpp_lusearch_boolean_query PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_boolean_query PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_boolean_query PUBLIC cpp_common_lucene_query)

# ReaderUtil — one-leaf-trivial helper.
add_library(cpp_lusearch_reader_util STATIC ReaderUtil.cpp)
target_include_directories(cpp_lusearch_reader_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_reader_util PRIVATE ${CPP_LUSEARCH_WARNINGS})

# IndexSearcher — top-level search coordinator.
add_library(cpp_lusearch_index_searcher STATIC IndexSearcher.cpp)
target_include_directories(cpp_lusearch_index_searcher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_index_searcher PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_index_searcher PUBLIC
    cpp_lusearch_segment_reader cpp_common_lucene_bm25
    cpp_common_lucene_weight cpp_common_lucene_query
    cpp_lusearch_reader_util
    cpp_common_lucene_top_score_doc_collector cpp_common_lucene_top_docs
    # Phase 3 Task 9: multi-segment support via DirectoryReader.
    cpp_lusearch_directory_reader cpp_lusearch_lucene_segment_reader)

# TermQuery library — deferred from Task 5 because TermQuery.cpp requires
# IndexSearcher.hpp. Added here now that IndexSearcher exists.
add_library(cpp_lusearch_term_query STATIC TermQuery.cpp)
target_include_directories(cpp_lusearch_term_query PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_term_query PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_term_query PUBLIC
    cpp_lusearch_term_states cpp_lusearch_term_scorer
    cpp_lusearch_segment_reader cpp_lusearch_terms
    cpp_lusearch_index_searcher
    cpp_common_lucene_query cpp_common_lucene_weight
    cpp_common_lucene_bm25)

if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_index_searcher test_index_searcher_main.cpp)
target_link_libraries(cpp_lusearch_test_index_searcher PRIVATE
    cpp_lusearch_index_searcher cpp_lusearch_term_query)
target_compile_options(cpp_lusearch_test_index_searcher PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_index_searcher
         COMMAND cpp_lusearch_test_index_searcher
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_index_searcher PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_index_searcher)

# TermQuery test target — needs IndexSearcher to link. Added here after both
# libraries exist.
if(CPP_LUSEARCH_LEGACY_FORMAT)
add_executable(cpp_lusearch_test_term_query test_term_query_main.cpp)
target_link_libraries(cpp_lusearch_test_term_query PRIVATE
    cpp_lusearch_term_query cpp_lusearch_index_searcher)
target_compile_options(cpp_lusearch_test_term_query PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_term_query
         COMMAND cpp_lusearch_test_term_query
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_term_query PROPERTIES LABELS "unit")
endif() # CPP_LUSEARCH_LEGACY_FORMAT (test_term_query)

# QueryParser — minimal line-tokenizing parser. Built atop FastCharStream.
add_library(cpp_lusearch_query_parser STATIC QueryParser.cpp)
target_include_directories(cpp_lusearch_query_parser PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_query_parser PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_query_parser PUBLIC
    cpp_lusearch_term_query cpp_common_lucene_fast_char_stream)

add_executable(cpp_lusearch_test_query_parser test_query_parser_main.cpp)
target_link_libraries(cpp_lusearch_test_query_parser PRIVATE cpp_lusearch_query_parser)
target_compile_options(cpp_lusearch_test_query_parser PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_query_parser
         COMMAND cpp_lusearch_test_query_parser
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_lusearch_query_parser PROPERTIES LABELS "unit")

# QueryLoader — dirent walk + per-line query file parsing.
add_library(cpp_lusearch_query_loader STATIC QueryLoader.cpp)
target_include_directories(cpp_lusearch_query_loader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_query_loader PRIVATE ${CPP_LUSEARCH_WARNINGS})

# CaptureFieldVisitor — StoredFieldVisitor that captures one named field.
# Phase 3 Task 7.
add_library(cpp_lusearch_lucene_stored_fields STATIC LuceneStoredFields.cpp)
target_include_directories(cpp_lusearch_lucene_stored_fields PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_stored_fields PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_stored_fields PUBLIC
    cpp_common_lucene_compressing_stored_fields)

# LuceneSegmentReader — concrete LeafReader backed by Phase 2 codec readers.
# Phase 3 Task 5.
add_library(cpp_lusearch_lucene_segment_reader STATIC LuceneSegmentReader.cpp)
target_include_directories(cpp_lusearch_lucene_segment_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_segment_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_segment_reader PUBLIC
    cpp_lusearch_leaf_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_postings_enum
    cpp_lusearch_lucene_stored_fields
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_lucene90_field_infos_format
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory)

add_executable(cpp_lusearch_test_lucene_segment_reader test_lucene_segment_reader_main.cpp)
target_link_libraries(cpp_lusearch_test_lucene_segment_reader PRIVATE
    cpp_lusearch_lucene_segment_reader)
add_test(NAME cpp_lusearch_lucene_segment_reader
         COMMAND cpp_lusearch_test_lucene_segment_reader
                 ${CMAKE_SOURCE_DIR}/cpp-common/lucene/test_fixtures/tiny_index)
set_tests_properties(cpp_lusearch_lucene_segment_reader PROPERTIES LABELS "unit")

# LucenePostingsEnum — adapter wrapping lucene::index::PostingsEnum as
# cpplusearch::PostingsEnum. Phase 3 Task 3.
add_library(cpp_lusearch_lucene_postings_enum STATIC LucenePostingsEnum.cpp)
target_include_directories(cpp_lusearch_lucene_postings_enum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_postings_enum PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_postings_enum PUBLIC
    cpp_lusearch_postings_enum
    cpp_common_lucene_lucene90_postings_reader)

add_executable(cpp_lusearch_test_lucene_postings_enum test_lucene_postings_enum_main.cpp)
target_link_libraries(cpp_lusearch_test_lucene_postings_enum PRIVATE
    cpp_lusearch_lucene_postings_enum)
add_test(NAME cpp_lusearch_lucene_postings_enum
         COMMAND cpp_lusearch_test_lucene_postings_enum)
set_tests_properties(cpp_lusearch_lucene_postings_enum PROPERTIES LABELS "unit")

# LuceneTerms — adapter wrapping lucene::codecs::blocktree::FieldReader as
# cpplusearch::Terms. Phase 3 Task 4.
add_library(cpp_lusearch_lucene_terms STATIC LuceneTerms.cpp)
target_include_directories(cpp_lusearch_lucene_terms PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_lucene_terms PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_lucene_terms PUBLIC
    cpp_lusearch_terms
    cpp_lusearch_lucene_postings_enum
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader)

# DirectoryReader — multi-segment entry point. Phase 3 Task 8.
add_library(cpp_lusearch_directory_reader STATIC DirectoryReader.cpp)
target_include_directories(cpp_lusearch_directory_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_lusearch_directory_reader PRIVATE ${CPP_LUSEARCH_WARNINGS})
target_link_libraries(cpp_lusearch_directory_reader PUBLIC
    cpp_lusearch_index_reader
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_segment_infos
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_fs_directory
    cpp_common_lucene_index_writer)

add_executable(cpp_lusearch_test_directory_reader test_directory_reader_main.cpp)
target_link_libraries(cpp_lusearch_test_directory_reader PRIVATE cpp_lusearch_directory_reader)
add_test(NAME cpp_lusearch_directory_reader
         COMMAND cpp_lusearch_test_directory_reader
                 ${CMAKE_SOURCE_DIR}/cpp-common/lucene/test_fixtures/multi_segment)
set_tests_properties(cpp_lusearch_directory_reader PROPERTIES LABELS "unit")

# IndexSearcher multi-segment test — exercises DirectoryReader + search(Query, int).
# Phase 3 Task 9.
add_executable(cpp_lusearch_test_index_searcher_multi_segment
    test_index_searcher_multi_segment_main.cpp)
target_link_libraries(cpp_lusearch_test_index_searcher_multi_segment PRIVATE
    cpp_lusearch_index_searcher cpp_lusearch_term_query)
target_compile_options(cpp_lusearch_test_index_searcher_multi_segment
    PRIVATE ${CPP_LUSEARCH_WARNINGS})
add_test(NAME cpp_lusearch_index_searcher_multi_segment
         COMMAND cpp_lusearch_test_index_searcher_multi_segment
                 ${CMAKE_SOURCE_DIR}/cpp-common/lucene/test_fixtures/multi_segment)
set_tests_properties(cpp_lusearch_index_searcher_multi_segment PROPERTIES LABELS "unit")


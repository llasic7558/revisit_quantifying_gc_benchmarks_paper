# cpp-common/lucene — shared Lucene class graph used by cpp-lusearch
# (and later, cpp-luindex if pursued). Library targets here are linked by
# cpp-lusearch and cpp-common tests.

set(CPP_COMMON_LUCENE_WARNINGS ${CPP_COMMON_WARNINGS})

find_package(ZLIB REQUIRED)

# Phase α adds: BytesRef, IntsRef, Term, PriorityQueue (header-only).
# Phase β adds: IndexReader, Similarity, BM25 etc.
# Phase γ adds: Query, QueryParser, IndexSearcher etc.
#
# Each class gets its own add_library + test target below. Keeping them
# separate for now; we can consolidate into a single cpp_common_lucene
# archive once Phase α is complete and the graph stabilizes.

# BytesRef — byte-slice reference for term bytes and stored-field bytes.
add_library(cpp_common_lucene_bytesref STATIC BytesRef.cpp)
target_include_directories(cpp_common_lucene_bytesref PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bytesref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_bytesref test_bytesref_main.cpp)
target_link_libraries(cpp_common_lucene_test_bytesref PRIVATE cpp_common_lucene_bytesref)
target_compile_options(cpp_common_lucene_test_bytesref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_bytesref COMMAND cpp_common_lucene_test_bytesref)
set_tests_properties(cpp_common_lucene_bytesref PROPERTIES LABELS "unit")

# Phase fair-perf T4 — BytesArena (per-segment bump allocator over byte blocks).
add_library(cpp_common_lucene_bytes_arena STATIC util/BytesArena.cpp)
target_include_directories(cpp_common_lucene_bytes_arena PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bytes_arena PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_bytes_arena PUBLIC cpp_common_lucene_bytesref)

add_executable(cpp_common_lucene_test_bytes_arena test_bytes_arena_main.cpp)
target_include_directories(cpp_common_lucene_test_bytes_arena PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_bytes_arena PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_bytes_arena PRIVATE
    cpp_common_lucene_bytes_arena
    cpp_common_lucene_bytesref)
add_test(NAME cpp_common_lucene_bytes_arena
         COMMAND cpp_common_lucene_test_bytes_arena)
set_tests_properties(cpp_common_lucene_bytes_arena PROPERTIES LABELS "unit")

# IntsRef — int-slice reference (used by PostingsEnum in Phase α Task 8).
add_library(cpp_common_lucene_intsref STATIC IntsRef.cpp)
target_include_directories(cpp_common_lucene_intsref PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_intsref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_intsref test_intsref_main.cpp)
target_link_libraries(cpp_common_lucene_test_intsref PRIVATE cpp_common_lucene_intsref)
target_compile_options(cpp_common_lucene_test_intsref PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_intsref COMMAND cpp_common_lucene_test_intsref)
set_tests_properties(cpp_common_lucene_intsref PROPERTIES LABELS "unit")

# Term — (field, BytesRef) pair identifying a term.
add_library(cpp_common_lucene_term STATIC Term.cpp)
target_include_directories(cpp_common_lucene_term PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_term PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_term PUBLIC cpp_common_lucene_bytesref)

add_executable(cpp_common_lucene_test_term test_term_main.cpp)
target_link_libraries(cpp_common_lucene_test_term PRIVATE cpp_common_lucene_term)
target_compile_options(cpp_common_lucene_test_term PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_term COMMAND cpp_common_lucene_test_term)
set_tests_properties(cpp_common_lucene_term PROPERTIES LABELS "unit")

# PriorityQueue is header-only (template) — test target only.
add_executable(cpp_common_lucene_test_priority_queue test_priority_queue_main.cpp)
target_include_directories(cpp_common_lucene_test_priority_queue PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_priority_queue PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_priority_queue COMMAND cpp_common_lucene_test_priority_queue)
set_tests_properties(cpp_common_lucene_priority_queue PROPERTIES LABELS "unit")

# SmallFloat — byte-identical Java SmallFloat encoding for BM25 norms.
add_library(cpp_common_lucene_small_float STATIC SmallFloat.cpp)
target_include_directories(cpp_common_lucene_small_float PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_small_float PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_small_float test_small_float_main.cpp)
target_link_libraries(cpp_common_lucene_test_small_float PRIVATE cpp_common_lucene_small_float)
target_compile_options(cpp_common_lucene_test_small_float PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_small_float COMMAND cpp_common_lucene_test_small_float)
set_tests_properties(cpp_common_lucene_small_float PROPERTIES LABELS "unit")

# CollectionStatistics + TermStatistics are header-only data classes.
# Single test target exercises both.
add_executable(cpp_common_lucene_test_statistics test_statistics_main.cpp)
target_include_directories(cpp_common_lucene_test_statistics PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_common_lucene_test_statistics PRIVATE cpp_common_lucene_bytesref)
target_compile_options(cpp_common_lucene_test_statistics PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_statistics COMMAND cpp_common_lucene_test_statistics)
set_tests_properties(cpp_common_lucene_statistics PROPERTIES LABELS "unit")

# Similarity + SimScorer abstract scoring bases.
# BM25Similarity (Task 4) is the concrete implementation.
add_library(cpp_common_lucene_sim_scorer STATIC SimScorer.cpp)
target_include_directories(cpp_common_lucene_sim_scorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_sim_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_library(cpp_common_lucene_similarity STATIC Similarity.cpp)
target_include_directories(cpp_common_lucene_similarity PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_similarity PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_similarity PUBLIC
    cpp_common_lucene_sim_scorer cpp_common_lucene_bytesref)

# BM25Similarity — concrete Similarity implementing Lucene's BM25.
add_library(cpp_common_lucene_bm25 STATIC BM25Similarity.cpp)
target_include_directories(cpp_common_lucene_bm25 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bm25 PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_bm25 PUBLIC
    cpp_common_lucene_similarity cpp_common_lucene_small_float)

add_executable(cpp_common_lucene_test_bm25 test_bm25_similarity_main.cpp)
target_link_libraries(cpp_common_lucene_test_bm25 PRIVATE cpp_common_lucene_bm25)
target_compile_options(cpp_common_lucene_test_bm25 PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_bm25 COMMAND cpp_common_lucene_test_bm25)
set_tests_properties(cpp_common_lucene_bm25 PROPERTIES LABELS "unit")

# ScoreMode (header-only enum) + ScoreDoc (header-only POD).
# Exercised by test_score_doc_main.
add_executable(cpp_common_lucene_test_score_doc test_score_doc_main.cpp)
target_include_directories(cpp_common_lucene_test_score_doc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_score_doc PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_score_doc COMMAND cpp_common_lucene_test_score_doc)
set_tests_properties(cpp_common_lucene_score_doc PROPERTIES LABELS "unit")

# Query — abstract base for the search tree.
add_library(cpp_common_lucene_query STATIC Query.cpp)
target_include_directories(cpp_common_lucene_query PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_query PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# DocIdSetIterator abstract.
add_library(cpp_common_lucene_disi STATIC DocIdSetIterator.cpp)
target_include_directories(cpp_common_lucene_disi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_disi PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# Scorer abstract.
add_library(cpp_common_lucene_scorer STATIC Scorer.cpp)
target_include_directories(cpp_common_lucene_scorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_scorer PUBLIC cpp_common_lucene_disi)

# BulkScorer abstract (header-only effectively; .cpp is a translation-unit anchor).
add_library(cpp_common_lucene_bulk_scorer STATIC BulkScorer.cpp)
target_include_directories(cpp_common_lucene_bulk_scorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bulk_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_bulk_scorer PUBLIC cpp_common_lucene_disi)

# Weight abstract + DefaultBulkScorer concrete.
add_library(cpp_common_lucene_weight STATIC Weight.cpp)
target_include_directories(cpp_common_lucene_weight PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_weight PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_weight PUBLIC
    cpp_common_lucene_scorer cpp_common_lucene_bulk_scorer)

add_executable(cpp_common_lucene_test_default_bulk_scorer test_default_bulk_scorer_main.cpp)
target_link_libraries(cpp_common_lucene_test_default_bulk_scorer PRIVATE cpp_common_lucene_weight)
target_compile_options(cpp_common_lucene_test_default_bulk_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_default_bulk_scorer COMMAND cpp_common_lucene_test_default_bulk_scorer)
set_tests_properties(cpp_common_lucene_default_bulk_scorer PROPERTIES LABELS "unit")

# LeafSimScorer — concrete bridge between SimScorer and per-doc norms.
add_library(cpp_common_lucene_leaf_sim_scorer STATIC LeafSimScorer.cpp)
target_include_directories(cpp_common_lucene_leaf_sim_scorer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_leaf_sim_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_leaf_sim_scorer PUBLIC cpp_common_lucene_sim_scorer)

add_executable(cpp_common_lucene_test_leaf_sim_scorer test_leaf_sim_scorer_main.cpp)
target_link_libraries(cpp_common_lucene_test_leaf_sim_scorer PRIVATE cpp_common_lucene_leaf_sim_scorer)
target_compile_options(cpp_common_lucene_test_leaf_sim_scorer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_leaf_sim_scorer COMMAND cpp_common_lucene_test_leaf_sim_scorer)
set_tests_properties(cpp_common_lucene_leaf_sim_scorer PROPERTIES LABELS "unit")

# FastCharStream — HOT per REACHABLE_SET (readChar 29 samples, refill 17).
add_library(cpp_common_lucene_fast_char_stream STATIC FastCharStream.cpp)
target_include_directories(cpp_common_lucene_fast_char_stream PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fast_char_stream PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_fast_char_stream test_fast_char_stream_main.cpp)
target_link_libraries(cpp_common_lucene_test_fast_char_stream PRIVATE cpp_common_lucene_fast_char_stream)
target_compile_options(cpp_common_lucene_test_fast_char_stream PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_fast_char_stream COMMAND cpp_common_lucene_test_fast_char_stream)
set_tests_properties(cpp_common_lucene_fast_char_stream PROPERTIES LABELS "unit")

# TotalHits (header-only) exercised by its test.
add_executable(cpp_common_lucene_test_total_hits test_total_hits_main.cpp)
target_include_directories(cpp_common_lucene_test_total_hits PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_total_hits PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_total_hits COMMAND cpp_common_lucene_test_total_hits)
set_tests_properties(cpp_common_lucene_total_hits PROPERTIES LABELS "unit")

# TopDocs — result container (TotalHits + vector<ScoreDoc>).
add_library(cpp_common_lucene_top_docs STATIC TopDocs.cpp)
target_include_directories(cpp_common_lucene_top_docs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_top_docs PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_top_docs test_top_docs_main.cpp)
target_link_libraries(cpp_common_lucene_test_top_docs PRIVATE cpp_common_lucene_top_docs)
target_compile_options(cpp_common_lucene_test_top_docs PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_top_docs COMMAND cpp_common_lucene_test_top_docs)
set_tests_properties(cpp_common_lucene_top_docs PROPERTIES LABELS "unit")

# HitQueue — concrete PriorityQueue<shared_ptr<ScoreDoc>> used by
# TopScoreDocCollector. Pairs score-ascending / doc-descending ordering.
add_library(cpp_common_lucene_hit_queue STATIC HitQueue.cpp)
target_include_directories(cpp_common_lucene_hit_queue PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_hit_queue PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_hit_queue test_hit_queue_main.cpp)
target_link_libraries(cpp_common_lucene_test_hit_queue PRIVATE cpp_common_lucene_hit_queue)
target_compile_options(cpp_common_lucene_test_hit_queue PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_hit_queue COMMAND cpp_common_lucene_test_hit_queue)
set_tests_properties(cpp_common_lucene_hit_queue PROPERTIES LABELS "unit")

# Collector (abstract, header-only) — no dedicated library; concrete
# subclass TopDocsCollector below pulls in the header transitively.

# TopDocsCollector — abstract. PriorityQueue + totalHits + topDocs().
add_library(cpp_common_lucene_top_docs_collector STATIC TopDocsCollector.cpp)
target_include_directories(cpp_common_lucene_top_docs_collector PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_top_docs_collector PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_top_docs_collector PUBLIC
    cpp_common_lucene_top_docs)

# TopScoreDocCollector — concrete collector returning top-N by score.
add_library(cpp_common_lucene_top_score_doc_collector STATIC TopScoreDocCollector.cpp)
target_include_directories(cpp_common_lucene_top_score_doc_collector PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_top_score_doc_collector PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_top_score_doc_collector PUBLIC
    cpp_common_lucene_top_docs_collector
    cpp_common_lucene_hit_queue
    cpp_common_lucene_scorer)

add_executable(cpp_common_lucene_test_top_score_doc_collector test_top_score_doc_collector_main.cpp)
target_link_libraries(cpp_common_lucene_test_top_score_doc_collector PRIVATE
    cpp_common_lucene_top_score_doc_collector)
target_compile_options(cpp_common_lucene_test_top_score_doc_collector PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_top_score_doc_collector
         COMMAND cpp_common_lucene_test_top_score_doc_collector)
set_tests_properties(cpp_common_lucene_top_score_doc_collector PROPERTIES LABELS "unit")

# =============================================================================
# Phase 1 primitives — Directory/IO, util, packed ints
# -----------------------------------------------------------------------------
# Each primitive class gets its own per-class STATIC library target, following
# the existing per-class convention above. Tasks 2-17 of the phase-1 plan add
# targets here. Task 18 wires an umbrella test-cpp-lucene make target.
#
# Assertions are enabled in Debug builds via LUCENE_ASSERT.
# =============================================================================

# DataInput + DataOutput abstract (Phase 1 Task 2).
add_library(cpp_common_lucene_data_io STATIC
    store/DataInput.cpp store/DataOutput.cpp)
target_include_directories(cpp_common_lucene_data_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_data_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_data_io test_data_io_main.cpp)
target_link_libraries(cpp_common_lucene_test_data_io PRIVATE cpp_common_lucene_data_io)
target_compile_options(cpp_common_lucene_test_data_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_data_io COMMAND cpp_common_lucene_test_data_io)
set_tests_properties(cpp_common_lucene_data_io PROPERTIES LABELS "unit")

# IndexInput + IndexOutput abstract + IOContext (Phase 1 Task 3).
add_library(cpp_common_lucene_index_io STATIC
    store/IndexInput.cpp store/IndexOutput.cpp store/IOContext.cpp)
target_include_directories(cpp_common_lucene_index_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_index_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_index_io PUBLIC cpp_common_lucene_data_io)

# BufferedIndexInput + BufferedIndexOutput (Phase 1 Task 4).
# BufferedChecksum.cpp is included here because BufferedIndexOutput uses it
# (CRC32 wired in Task 5) and buffered_io is a lower layer than checksum_io.
add_library(cpp_common_lucene_buffered_io STATIC
    store/BufferedIndexInput.cpp store/BufferedIndexOutput.cpp
    store/BufferedChecksum.cpp)
target_include_directories(cpp_common_lucene_buffered_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_buffered_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_buffered_io PUBLIC cpp_common_lucene_index_io ZLIB::ZLIB)

add_executable(cpp_common_lucene_test_buffered_io test_buffered_io_main.cpp)
target_link_libraries(cpp_common_lucene_test_buffered_io PRIVATE cpp_common_lucene_buffered_io)
target_compile_options(cpp_common_lucene_test_buffered_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_buffered_io COMMAND cpp_common_lucene_test_buffered_io)
set_tests_properties(cpp_common_lucene_buffered_io PROPERTIES LABELS "unit")

# CRC32 + ChecksumIndexInput (Phase 1 Task 5).
# Note: BufferedChecksum.cpp lives in cpp_common_lucene_buffered_io (lower layer).
add_library(cpp_common_lucene_checksum_io STATIC
    store/ChecksumIndexInput.cpp
    store/BufferedChecksumIndexInput.cpp)
target_include_directories(cpp_common_lucene_checksum_io PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_checksum_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_checksum_io PUBLIC
    cpp_common_lucene_buffered_io)

add_executable(cpp_common_lucene_test_checksum_io test_checksum_io_main.cpp)
target_link_libraries(cpp_common_lucene_test_checksum_io PRIVATE cpp_common_lucene_checksum_io)
target_compile_options(cpp_common_lucene_test_checksum_io PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_checksum_io COMMAND cpp_common_lucene_test_checksum_io)
set_tests_properties(cpp_common_lucene_checksum_io PROPERTIES LABELS "unit")

# Lock + NoLockFactory (Phase 1 Task 6).
add_library(cpp_common_lucene_lock STATIC store/NoLockFactory.cpp)
target_include_directories(cpp_common_lucene_lock PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lock PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# Directory + BaseDirectory abstract (Phase 1 Task 7).
add_library(cpp_common_lucene_directory STATIC
    store/Directory.cpp store/BaseDirectory.cpp)
target_include_directories(cpp_common_lucene_directory PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_directory PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_directory PUBLIC cpp_common_lucene_lock)

# FSDirectory + NIOFSDirectory (Phase 1 Task 8).
add_library(cpp_common_lucene_fs_directory STATIC
    store/FSDirectory.cpp store/NIOFSDirectory.cpp)
target_include_directories(cpp_common_lucene_fs_directory PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fs_directory PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fs_directory PUBLIC
    cpp_common_lucene_directory cpp_common_lucene_buffered_io)

add_executable(cpp_common_lucene_test_fs_directory test_fs_directory_main.cpp)
target_link_libraries(cpp_common_lucene_test_fs_directory PRIVATE cpp_common_lucene_fs_directory)
target_compile_options(cpp_common_lucene_test_fs_directory PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_fs_directory COMMAND cpp_common_lucene_test_fs_directory)
set_tests_properties(cpp_common_lucene_fs_directory PROPERTIES LABELS "unit")

# ArrayUtil (Phase 1 Task 9).
add_library(cpp_common_lucene_array_util STATIC util/ArrayUtil.cpp)
target_include_directories(cpp_common_lucene_array_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_array_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_array_util test_array_util_main.cpp)
target_link_libraries(cpp_common_lucene_test_array_util PRIVATE cpp_common_lucene_array_util)
target_compile_options(cpp_common_lucene_test_array_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_array_util COMMAND cpp_common_lucene_test_array_util)
set_tests_properties(cpp_common_lucene_array_util PROPERTIES LABELS "unit")

# UnicodeUtil (Phase 1 Task 10).
add_library(cpp_common_lucene_unicode_util STATIC util/UnicodeUtil.cpp)
target_include_directories(cpp_common_lucene_unicode_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_unicode_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_unicode_util test_unicode_util_main.cpp)
target_link_libraries(cpp_common_lucene_test_unicode_util PRIVATE cpp_common_lucene_unicode_util)
target_compile_options(cpp_common_lucene_test_unicode_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_unicode_util COMMAND cpp_common_lucene_test_unicode_util)
set_tests_properties(cpp_common_lucene_unicode_util PROPERTIES LABELS "unit")

# ByteBlockPool (Phase 1 Task 12).
add_library(cpp_common_lucene_byte_block_pool STATIC util/ByteBlockPool.cpp)
target_include_directories(cpp_common_lucene_byte_block_pool PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_byte_block_pool PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_byte_block_pool test_byte_block_pool_main.cpp)
target_link_libraries(cpp_common_lucene_test_byte_block_pool PRIVATE cpp_common_lucene_byte_block_pool)
target_compile_options(cpp_common_lucene_test_byte_block_pool PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_byte_block_pool COMMAND cpp_common_lucene_test_byte_block_pool)
set_tests_properties(cpp_common_lucene_byte_block_pool PROPERTIES LABELS "unit")

# IntBlockPool (Phase 1 Task 13).
add_library(cpp_common_lucene_int_block_pool STATIC util/IntBlockPool.cpp)
target_include_directories(cpp_common_lucene_int_block_pool PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_int_block_pool PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_int_block_pool test_int_block_pool_main.cpp)
target_link_libraries(cpp_common_lucene_test_int_block_pool PRIVATE cpp_common_lucene_int_block_pool)
target_compile_options(cpp_common_lucene_test_int_block_pool PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_int_block_pool COMMAND cpp_common_lucene_test_int_block_pool)
set_tests_properties(cpp_common_lucene_int_block_pool PROPERTIES LABELS "unit")

# BytesRefHash (Phase 1 Task 14).
add_library(cpp_common_lucene_bytes_ref_hash STATIC util/BytesRefHash.cpp)
target_include_directories(cpp_common_lucene_bytes_ref_hash PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bytes_ref_hash PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_bytes_ref_hash PUBLIC
    cpp_common_lucene_byte_block_pool cpp_common_lucene_bytesref)

add_executable(cpp_common_lucene_test_bytes_ref_hash test_bytes_ref_hash_main.cpp)
target_link_libraries(cpp_common_lucene_test_bytes_ref_hash PRIVATE cpp_common_lucene_bytes_ref_hash)
target_compile_options(cpp_common_lucene_test_bytes_ref_hash PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_bytes_ref_hash COMMAND cpp_common_lucene_test_bytes_ref_hash)
set_tests_properties(cpp_common_lucene_bytes_ref_hash PROPERTIES LABELS "unit")

# PackedInts + Packed64 (Phase 1 Task 15).
add_library(cpp_common_lucene_packed_ints STATIC
    util/packed/PackedInts.cpp util/packed/Packed64.cpp)
target_include_directories(cpp_common_lucene_packed_ints PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_packed_ints PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_packed_ints test_packed_ints_main.cpp)
target_link_libraries(cpp_common_lucene_test_packed_ints PRIVATE cpp_common_lucene_packed_ints)
target_compile_options(cpp_common_lucene_test_packed_ints PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_packed_ints COMMAND cpp_common_lucene_test_packed_ints)
set_tests_properties(cpp_common_lucene_packed_ints PROPERTIES LABELS "unit")

# DirectReader + DirectWriter (Phase 1 Task 16).
add_library(cpp_common_lucene_direct_packed STATIC
    util/packed/DirectReader.cpp util/packed/DirectWriter.cpp)
target_include_directories(cpp_common_lucene_direct_packed PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_direct_packed PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_direct_packed PUBLIC
    cpp_common_lucene_packed_ints cpp_common_lucene_data_io)

add_executable(cpp_common_lucene_test_direct_packed test_direct_packed_main.cpp)
target_link_libraries(cpp_common_lucene_test_direct_packed PRIVATE cpp_common_lucene_direct_packed)
target_compile_options(cpp_common_lucene_test_direct_packed PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_direct_packed COMMAND cpp_common_lucene_test_direct_packed)
set_tests_properties(cpp_common_lucene_direct_packed PROPERTIES LABELS "unit")

# MonotonicBlockPackedReader + Writer (Phase 1 Task 17).
add_library(cpp_common_lucene_monotonic_packed STATIC
    util/packed/MonotonicBlockPackedReader.cpp
    util/packed/MonotonicBlockPackedWriter.cpp)
target_include_directories(cpp_common_lucene_monotonic_packed PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_monotonic_packed PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_monotonic_packed PUBLIC
    cpp_common_lucene_direct_packed)

add_executable(cpp_common_lucene_test_monotonic_packed test_monotonic_packed_main.cpp)
target_link_libraries(cpp_common_lucene_test_monotonic_packed PRIVATE cpp_common_lucene_monotonic_packed)
target_compile_options(cpp_common_lucene_test_monotonic_packed PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_monotonic_packed COMMAND cpp_common_lucene_test_monotonic_packed)
set_tests_properties(cpp_common_lucene_monotonic_packed PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 — Read-side codec
# -----------------------------------------------------------------------------

# CodecUtil (Phase 2 Task 1a).
add_library(cpp_common_lucene_codec_util STATIC codecs/CodecUtil.cpp)
target_include_directories(cpp_common_lucene_codec_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_codec_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_codec_util PUBLIC
    cpp_common_lucene_checksum_io cpp_common_lucene_fs_directory)

# IndexFileNames (Phase 2 Task 1b).
add_library(cpp_common_lucene_index_file_names STATIC index/IndexFileNames.cpp)
target_include_directories(cpp_common_lucene_index_file_names PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_index_file_names PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_codec_util test_codec_util_main.cpp)
target_link_libraries(cpp_common_lucene_test_codec_util PRIVATE
    cpp_common_lucene_codec_util cpp_common_lucene_index_file_names)
target_compile_options(cpp_common_lucene_test_codec_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_codec_util COMMAND cpp_common_lucene_test_codec_util)
set_tests_properties(cpp_common_lucene_codec_util PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 2 — Codec + format abstracts
# -----------------------------------------------------------------------------
# Each abstract class gets its own STATIC library (vtable anchor .cpp).
# Header-only stubs (TermVectorsFormat, LiveDocsFormat, PointsFormat,
# SegmentReadState, Fields, NumericDocValues, StoredFieldVisitor, FieldInfo,
# FieldInfos, SegmentInfo, Terms) carry no library target — included transitively.
# =============================================================================

# index stubs needed by format abstracts (header-only, no library target):
#   index/Fields.hpp, index/Terms.hpp, index/FieldInfo.hpp, index/FieldInfos.hpp,
#   index/SegmentInfo.hpp, index/StoredFieldVisitor.hpp,
#   index/DocValuesIterator.hpp, index/NumericDocValues.hpp

# FieldsProducer abstract (extends Fields).
add_library(cpp_common_lucene_fields_producer STATIC codecs/FieldsProducer.cpp)
target_include_directories(cpp_common_lucene_fields_producer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fields_producer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fields_producer PUBLIC cpp_common_lucene_disi)

# NormsProducer abstract.
add_library(cpp_common_lucene_norms_producer STATIC codecs/NormsProducer.cpp)
target_include_directories(cpp_common_lucene_norms_producer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_norms_producer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# FieldsConsumer abstract (write-side counterpart to FieldsProducer).
add_library(cpp_common_lucene_fields_consumer STATIC codecs/FieldsConsumer.cpp)
target_include_directories(cpp_common_lucene_fields_consumer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fields_consumer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fields_consumer PUBLIC cpp_common_lucene_fields_producer cpp_common_lucene_norms_producer)

# StoredFieldsReader abstract.
add_library(cpp_common_lucene_stored_fields_reader STATIC codecs/StoredFieldsReader.cpp)
target_include_directories(cpp_common_lucene_stored_fields_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_stored_fields_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# StoredFieldsWriter abstract (Phase 4 Task 9).
add_library(cpp_common_lucene_stored_fields_writer STATIC codecs/StoredFieldsWriter.cpp)
target_include_directories(cpp_common_lucene_stored_fields_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_stored_fields_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_stored_fields_writer PUBLIC cpp_common_lucene_stored_fields_reader)

# PostingsFormat abstract.
add_library(cpp_common_lucene_postings_format STATIC codecs/PostingsFormat.cpp)
target_include_directories(cpp_common_lucene_postings_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_postings_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_postings_format PUBLIC
    cpp_common_lucene_fields_producer cpp_common_lucene_fs_directory)

# StoredFieldsFormat abstract.
add_library(cpp_common_lucene_stored_fields_format STATIC codecs/StoredFieldsFormat.cpp)
target_include_directories(cpp_common_lucene_stored_fields_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_stored_fields_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_stored_fields_format PUBLIC
    cpp_common_lucene_stored_fields_reader cpp_common_lucene_fs_directory)

# NormsFormat abstract.
add_library(cpp_common_lucene_norms_format STATIC codecs/NormsFormat.cpp)
target_include_directories(cpp_common_lucene_norms_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_norms_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_norms_format PUBLIC cpp_common_lucene_norms_producer)

# FieldInfosFormat abstract.
add_library(cpp_common_lucene_field_infos_format STATIC codecs/FieldInfosFormat.cpp)
target_include_directories(cpp_common_lucene_field_infos_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_field_infos_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_field_infos_format PUBLIC cpp_common_lucene_fs_directory)

# SegmentInfoFormat abstract.
add_library(cpp_common_lucene_segment_info_format STATIC codecs/SegmentInfoFormat.cpp)
target_include_directories(cpp_common_lucene_segment_info_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_segment_info_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_segment_info_format PUBLIC cpp_common_lucene_fs_directory)

# CompoundFormat abstract.
add_library(cpp_common_lucene_compound_format STATIC codecs/CompoundFormat.cpp)
target_include_directories(cpp_common_lucene_compound_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_compound_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_compound_format PUBLIC cpp_common_lucene_fs_directory)

# Codec abstract — depends on all format abstracts.
add_library(cpp_common_lucene_codec STATIC codecs/Codec.cpp)
target_include_directories(cpp_common_lucene_codec PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_codec PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_codec PUBLIC
    cpp_common_lucene_postings_format
    cpp_common_lucene_stored_fields_format
    cpp_common_lucene_norms_format
    cpp_common_lucene_field_infos_format
    cpp_common_lucene_segment_info_format
    cpp_common_lucene_compound_format)

# =============================================================================
# Phase 2 Task 3 — Index value types
# -----------------------------------------------------------------------------

# IndexOptions / DocValuesType (Phase 2 Task 3a) — header-only, no library target needed.

# FieldInfo (Phase 2 Task 3b).
add_library(cpp_common_lucene_field_info STATIC index/FieldInfo.cpp)
target_include_directories(cpp_common_lucene_field_info PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_field_info PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# FieldInfos (Phase 2 Task 3c).
add_library(cpp_common_lucene_field_infos STATIC index/FieldInfos.cpp)
target_include_directories(cpp_common_lucene_field_infos PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_field_infos PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_field_infos PUBLIC cpp_common_lucene_field_info)

add_executable(cpp_common_lucene_test_field_infos test_field_infos_main.cpp)
target_link_libraries(cpp_common_lucene_test_field_infos PRIVATE cpp_common_lucene_field_infos)
target_compile_options(cpp_common_lucene_test_field_infos PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_field_infos COMMAND cpp_common_lucene_test_field_infos)
set_tests_properties(cpp_common_lucene_field_infos PROPERTIES LABELS "unit")

# IndexableField + FieldType (Phase 5 Task 1).
# FieldType is a concrete, mutable implementation of IndexableFieldType.
add_library(cpp_common_lucene_field_type STATIC document/FieldType.cpp)
target_include_directories(cpp_common_lucene_field_type PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_field_type PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_field_type PUBLIC cpp_common_lucene_field_infos)

add_executable(cpp_common_lucene_test_field_type test_field_type_main.cpp)
target_link_libraries(cpp_common_lucene_test_field_type PRIVATE cpp_common_lucene_field_type)
target_compile_options(cpp_common_lucene_test_field_type PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_field_type COMMAND cpp_common_lucene_test_field_type)
set_tests_properties(cpp_common_lucene_field_type PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 2 — Field, StoredField, TextField, StringField
# =============================================================================

add_library(cpp_common_lucene_document_field STATIC
    document/Field.cpp
    document/StoredField.cpp
    document/TextField.cpp
    document/StringField.cpp)
target_include_directories(cpp_common_lucene_document_field PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_document_field PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_document_field PUBLIC
    cpp_common_lucene_field_type
    cpp_common_lucene_bytesref
    cpp_common_lucene_analysis)

add_executable(cpp_common_lucene_test_document test_document_main.cpp)
target_link_libraries(cpp_common_lucene_test_document PRIVATE cpp_common_lucene_document_field)
target_compile_options(cpp_common_lucene_test_document PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_document COMMAND cpp_common_lucene_test_document)
set_tests_properties(cpp_common_lucene_document PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 3 — Document container
# =============================================================================

add_library(cpp_common_lucene_document STATIC document/Document.cpp)
target_include_directories(cpp_common_lucene_document PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_document PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_document PUBLIC cpp_common_lucene_document_field)

add_executable(cpp_common_lucene_test_document_container test_document_container_main.cpp)
target_link_libraries(cpp_common_lucene_test_document_container PRIVATE cpp_common_lucene_document)
target_compile_options(cpp_common_lucene_test_document_container PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_document_container COMMAND cpp_common_lucene_test_document_container)
set_tests_properties(cpp_common_lucene_document_container PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 4 — WhitespaceAnalyzer + TokenStream stub
# =============================================================================

# Analyzer + TokenStream abstracts (Phase 5 Task 4).
# Phase 6 Task 4: add Tokenizer + TokenFilter; upgrade TokenStream to AttributeSource-based.
# Phase 6 Task 12: add LowerCaseFilter.
add_library(cpp_common_lucene_analysis STATIC
    analysis/Analyzer.cpp
    analysis/TokenStream.cpp
    analysis/Tokenizer.cpp
    analysis/TokenFilter.cpp
    analysis/LowerCaseFilter.cpp
    analysis/WhitespaceAnalyzer.cpp
    analysis/CharacterUtils.cpp)
target_include_directories(cpp_common_lucene_analysis PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_analysis PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_analysis PUBLIC cpp_common_lucene_token_attributes)

add_executable(cpp_common_lucene_test_character_utils test_character_utils_main.cpp)
target_link_libraries(cpp_common_lucene_test_character_utils PRIVATE cpp_common_lucene_analysis)
target_compile_options(cpp_common_lucene_test_character_utils PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_character_utils COMMAND cpp_common_lucene_test_character_utils)
set_tests_properties(cpp_common_lucene_character_utils PROPERTIES LABELS "unit")

add_executable(cpp_common_lucene_test_whitespace_analyzer test_whitespace_analyzer_main.cpp)
target_link_libraries(cpp_common_lucene_test_whitespace_analyzer PRIVATE cpp_common_lucene_analysis)
target_compile_options(cpp_common_lucene_test_whitespace_analyzer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_whitespace_analyzer COMMAND cpp_common_lucene_test_whitespace_analyzer)
set_tests_properties(cpp_common_lucene_whitespace_analyzer PROPERTIES LABELS "unit")


# =============================================================================
# Phase 5 Tasks 5-6 — ParallelPostingsArray + FreqProxPostingsArray
# =============================================================================

# ParallelPostingsArray (base class for per-term postings arrays)
add_library(cpp_common_lucene_parallel_postings_array STATIC
    index/ParallelPostingsArray.cpp
    index/FreqProxPostingsArray.cpp)
target_include_directories(cpp_common_lucene_parallel_postings_array PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_parallel_postings_array PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# Test for FreqProxPostingsArray
add_executable(cpp_common_lucene_test_freq_prox_postings_array test_freq_prox_postings_array_main.cpp)
target_link_libraries(cpp_common_lucene_test_freq_prox_postings_array PRIVATE cpp_common_lucene_parallel_postings_array)
target_compile_options(cpp_common_lucene_test_freq_prox_postings_array PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_freq_prox_postings_array COMMAND cpp_common_lucene_test_freq_prox_postings_array)
set_tests_properties(cpp_common_lucene_freq_prox_postings_array PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 4 — SegmentInfo, SegmentCommitInfo, SegmentInfos
# -----------------------------------------------------------------------------

# SegmentInfo (Phase 2 Task 4a).
# Depends on Codec (for getCodec/setCodec) and Directory (for dir()).
add_library(cpp_common_lucene_segment_info STATIC index/SegmentInfo.cpp)
target_include_directories(cpp_common_lucene_segment_info PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_segment_info PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_segment_info PUBLIC
    cpp_common_lucene_codec cpp_common_lucene_fs_directory cpp_common_lucene_index_file_names)

# SegmentCommitInfo (Phase 2 Task 4b).
add_library(cpp_common_lucene_segment_commit_info STATIC index/SegmentCommitInfo.cpp)
target_include_directories(cpp_common_lucene_segment_commit_info PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_segment_commit_info PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_segment_commit_info PUBLIC
    cpp_common_lucene_segment_info)

# SegmentInfos (Phase 2 Task 4c).
# Also depends on CodecUtil (header read/write) and ChecksumIndexInput (footer).
add_library(cpp_common_lucene_segment_infos STATIC index/SegmentInfos.cpp)
target_include_directories(cpp_common_lucene_segment_infos PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_segment_infos PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_segment_infos PUBLIC
    cpp_common_lucene_segment_commit_info
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_checksum_io)

add_executable(cpp_common_lucene_test_segment_infos_read test_segment_infos_read_main.cpp)
target_link_libraries(cpp_common_lucene_test_segment_infos_read PRIVATE
    cpp_common_lucene_segment_infos)
target_compile_options(cpp_common_lucene_test_segment_infos_read PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_segment_infos_read
         COMMAND cpp_common_lucene_test_segment_infos_read)
set_tests_properties(cpp_common_lucene_segment_infos_read PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 5 — Lucene90SegmentInfoFormat (concrete .si reader + writer)
# -----------------------------------------------------------------------------

add_library(cpp_common_lucene_lucene90_segment_info_format STATIC
    codecs/lucene90/Lucene90SegmentInfoFormat.cpp)
target_include_directories(cpp_common_lucene_lucene90_segment_info_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_segment_info_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_segment_info_format PUBLIC
    cpp_common_lucene_segment_info_format
    cpp_common_lucene_segment_info
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names)

add_executable(cpp_common_lucene_test_lucene90_segment_info_format
    test_lucene90_segment_info_format_main.cpp)
target_link_libraries(cpp_common_lucene_test_lucene90_segment_info_format PRIVATE
    cpp_common_lucene_lucene90_segment_info_format)
target_compile_options(cpp_common_lucene_test_lucene90_segment_info_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_lucene90_segment_info_format
         COMMAND cpp_common_lucene_test_lucene90_segment_info_format)
set_tests_properties(cpp_common_lucene_lucene90_segment_info_format PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 6 — Lucene90FieldInfosFormat (concrete .fnm reader + writer)
# -----------------------------------------------------------------------------

add_library(cpp_common_lucene_lucene90_field_infos_format STATIC
    codecs/lucene90/Lucene90FieldInfosFormat.cpp)
target_include_directories(cpp_common_lucene_lucene90_field_infos_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_field_infos_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_field_infos_format PUBLIC
    cpp_common_lucene_field_infos_format
    cpp_common_lucene_field_infos
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_segment_info)

add_executable(cpp_common_lucene_test_lucene90_field_infos_format
    test_lucene90_field_infos_format_main.cpp)
target_link_libraries(cpp_common_lucene_test_lucene90_field_infos_format PRIVATE
    cpp_common_lucene_lucene90_field_infos_format
    cpp_common_lucene_lucene90_segment_info_format)
target_compile_options(cpp_common_lucene_test_lucene90_field_infos_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_lucene90_field_infos_format
         COMMAND cpp_common_lucene_test_lucene90_field_infos_format)
set_tests_properties(cpp_common_lucene_lucene90_field_infos_format PROPERTIES LABELS "unit")

# Lucene94FieldInfosFormat — dedicated reader/writer for "Lucene94FieldInfos"
# wire format (CODEC_NAME changed from Lucene90; vectorEncoding byte always present).
# Phase 3 follow-up (unblocks four-way gate against dacapo_small fixture).
add_library(cpp_common_lucene_lucene94_field_infos_format STATIC
    codecs/lucene94/Lucene94FieldInfosFormat.cpp)
target_include_directories(cpp_common_lucene_lucene94_field_infos_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene94_field_infos_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene94_field_infos_format PUBLIC
    cpp_common_lucene_field_infos_format
    cpp_common_lucene_field_infos
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_segment_info)

add_executable(cpp_common_lucene_test_lucene94_field_infos_format
    test_lucene94_field_infos_format_main.cpp)
target_link_libraries(cpp_common_lucene_test_lucene94_field_infos_format PRIVATE
    cpp_common_lucene_lucene94_field_infos_format
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory)
target_compile_options(cpp_common_lucene_test_lucene94_field_infos_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_lucene94_field_infos_format
         COMMAND cpp_common_lucene_test_lucene94_field_infos_format
                 ${CMAKE_SOURCE_DIR}/cpp-lusearch/test_fixtures/dacapo_small)
set_tests_properties(cpp_common_lucene_lucene94_field_infos_format PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 7 — Lucene90CompoundFormat + Lucene90CompoundReader
# -----------------------------------------------------------------------------

add_library(cpp_common_lucene_lucene90_compound_reader STATIC
    codecs/lucene90/Lucene90CompoundReader.cpp)
target_include_directories(cpp_common_lucene_lucene90_compound_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_compound_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_compound_reader PUBLIC
    cpp_common_lucene_directory cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names cpp_common_lucene_segment_info
    cpp_common_lucene_fs_directory)

add_library(cpp_common_lucene_lucene90_compound_format STATIC
    codecs/lucene90/Lucene90CompoundFormat.cpp)
target_include_directories(cpp_common_lucene_lucene90_compound_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_compound_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_compound_format PUBLIC
    cpp_common_lucene_compound_format cpp_common_lucene_lucene90_compound_reader)

add_executable(cpp_common_lucene_test_lucene90_compound test_lucene90_compound_main.cpp)
target_link_libraries(cpp_common_lucene_test_lucene90_compound PRIVATE
    cpp_common_lucene_lucene90_compound_format)
target_compile_options(cpp_common_lucene_test_lucene90_compound PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_lucene90_compound COMMAND cpp_common_lucene_test_lucene90_compound)
set_tests_properties(cpp_common_lucene_lucene90_compound PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 8 — fst/Outputs + ByteSequenceOutputs + BytesStore
# -----------------------------------------------------------------------------

# FST primitives (Phase 2 Task 8).
add_library(cpp_common_lucene_fst_outputs STATIC
    util/fst/Outputs.cpp util/fst/ByteSequenceOutputs.cpp)
target_include_directories(cpp_common_lucene_fst_outputs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst_outputs PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst_outputs PUBLIC
    cpp_common_lucene_bytesref cpp_common_lucene_data_io)

add_library(cpp_common_lucene_bytes_store STATIC util/fst/BytesStore.cpp)
target_include_directories(cpp_common_lucene_bytes_store PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bytes_store PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_bytes_store PUBLIC cpp_common_lucene_data_io)

add_executable(cpp_common_lucene_test_bytes_store_write test_bytes_store_write_main.cpp)
target_link_libraries(cpp_common_lucene_test_bytes_store_write PRIVATE
    cpp_common_lucene_bytes_store)
target_compile_options(cpp_common_lucene_test_bytes_store_write PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_bytes_store_write
         COMMAND cpp_common_lucene_test_bytes_store_write)
set_tests_properties(cpp_common_lucene_bytes_store_write PROPERTIES LABELS "unit")

add_executable(cpp_common_lucene_test_fst_outputs test_fst_outputs_main.cpp)
target_link_libraries(cpp_common_lucene_test_fst_outputs PRIVATE
    cpp_common_lucene_fst_outputs cpp_common_lucene_bytes_store)
target_compile_options(cpp_common_lucene_test_fst_outputs PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_fst_outputs COMMAND cpp_common_lucene_test_fst_outputs)
set_tests_properties(cpp_common_lucene_fst_outputs PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 9 — fst/FST (read-only) + FSTStore + OffHeapFSTStore + BitTableUtil
# -----------------------------------------------------------------------------

add_library(cpp_common_lucene_bit_table_util STATIC util/fst/BitTableUtil.cpp)
target_include_directories(cpp_common_lucene_bit_table_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_bit_table_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_library(cpp_common_lucene_fst_store STATIC util/fst/OffHeapFSTStore.cpp)
target_include_directories(cpp_common_lucene_fst_store PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst_store PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst_store PUBLIC cpp_common_lucene_data_io)

add_library(cpp_common_lucene_fst STATIC util/fst/FST.cpp)
target_include_directories(cpp_common_lucene_fst PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst PUBLIC
    cpp_common_lucene_fst_outputs cpp_common_lucene_bytes_store
    cpp_common_lucene_fst_store cpp_common_lucene_bit_table_util
    cpp_common_lucene_codec_util)

add_executable(cpp_common_lucene_test_fst_read test_fst_read_main.cpp)
target_link_libraries(cpp_common_lucene_test_fst_read PRIVATE cpp_common_lucene_fst)
target_compile_options(cpp_common_lucene_test_fst_read PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_fst_read COMMAND cpp_common_lucene_test_fst_read)
set_tests_properties(cpp_common_lucene_fst_read PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 10 — fst/FSTEnum + BytesRefFSTEnum
# -----------------------------------------------------------------------------

add_library(cpp_common_lucene_fst_enum STATIC
    util/fst/FSTEnum.cpp util/fst/BytesRefFSTEnum.cpp)
target_include_directories(cpp_common_lucene_fst_enum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst_enum PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst_enum PUBLIC cpp_common_lucene_fst)

add_executable(cpp_common_lucene_test_fst_enum test_fst_enum_main.cpp)
target_link_libraries(cpp_common_lucene_test_fst_enum PRIVATE cpp_common_lucene_fst_enum)
target_compile_options(cpp_common_lucene_test_fst_enum PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_fst_enum COMMAND cpp_common_lucene_test_fst_enum)
set_tests_properties(cpp_common_lucene_fst_enum PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Tasks 2 & 3 — NodeHash + FSTCompiler (FST builder)
# =============================================================================

add_library(cpp_common_lucene_fst_node_hash STATIC util/fst/NodeHash.cpp)
target_include_directories(cpp_common_lucene_fst_node_hash PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst_node_hash PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst_node_hash PUBLIC cpp_common_lucene_fst)

add_library(cpp_common_lucene_fst_compiler STATIC util/fst/FSTCompiler.cpp)
target_include_directories(cpp_common_lucene_fst_compiler PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fst_compiler PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fst_compiler PUBLIC
    cpp_common_lucene_fst
    cpp_common_lucene_fst_node_hash
    cpp_common_lucene_fst_outputs
    cpp_common_lucene_intsref)

add_executable(cpp_common_lucene_test_fst_compiler test_fst_compiler_main.cpp)
target_include_directories(cpp_common_lucene_test_fst_compiler PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_fst_compiler PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_fst_compiler PRIVATE
    cpp_common_lucene_fst_compiler
    cpp_common_lucene_fst_enum
    cpp_common_lucene_intsref)
add_test(NAME cpp_common_lucene_fst_compiler COMMAND cpp_common_lucene_test_fst_compiler)
set_tests_properties(cpp_common_lucene_fst_compiler PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 11 — ForUtil (128-int block packed decoder + encoder)
# gen_ForUtil.py is a lineage copy from Lucene 9.7.0 upstream (not run).
# TODO(Phase 4): port gen_ForUtil.py to emit C++ if regeneration is needed.
# =============================================================================

add_library(cpp_common_lucene_lucene90_for_util STATIC
    codecs/lucene90/ForUtil.cpp)
target_include_directories(cpp_common_lucene_lucene90_for_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_for_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_for_util PUBLIC cpp_common_lucene_data_io)

add_executable(cpp_common_lucene_test_for_util test_for_util_main.cpp)
target_link_libraries(cpp_common_lucene_test_for_util PRIVATE cpp_common_lucene_lucene90_for_util)
target_compile_options(cpp_common_lucene_test_for_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_for_util COMMAND cpp_common_lucene_test_for_util)
set_tests_properties(cpp_common_lucene_for_util PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 12 — PForUtil (Patched Frame Of Reference, wraps ForUtil)
# =============================================================================

add_library(cpp_common_lucene_lucene90_pfor_util STATIC
    codecs/lucene90/PForUtil.cpp)
target_include_directories(cpp_common_lucene_lucene90_pfor_util PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_pfor_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_pfor_util PUBLIC
    cpp_common_lucene_lucene90_for_util cpp_common_lucene_data_io
    cpp_common_lucene_packed_ints)

add_executable(cpp_common_lucene_test_pfor_util test_pfor_util_main.cpp)
target_link_libraries(cpp_common_lucene_test_pfor_util PRIVATE cpp_common_lucene_lucene90_pfor_util)
target_compile_options(cpp_common_lucene_test_pfor_util PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_pfor_util COMMAND cpp_common_lucene_test_pfor_util)
set_tests_properties(cpp_common_lucene_pfor_util PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 13 — MultiLevelSkipListReader + Lucene90SkipReader + Lucene90ScoreSkipReader
# =============================================================================

add_library(cpp_common_lucene_multi_level_skip_list_reader STATIC
    codecs/MultiLevelSkipListReader.cpp)
target_include_directories(cpp_common_lucene_multi_level_skip_list_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_multi_level_skip_list_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_multi_level_skip_list_reader PUBLIC cpp_common_lucene_index_io)

add_library(cpp_common_lucene_lucene90_skip_reader STATIC
    codecs/lucene90/Lucene90SkipReader.cpp
    codecs/lucene90/Lucene90ScoreSkipReader.cpp)
target_include_directories(cpp_common_lucene_lucene90_skip_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_skip_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_skip_reader PUBLIC
    cpp_common_lucene_multi_level_skip_list_reader)

add_executable(cpp_common_lucene_test_skip_reader test_skip_reader_main.cpp)
target_link_libraries(cpp_common_lucene_test_skip_reader PRIVATE cpp_common_lucene_lucene90_skip_reader)
target_compile_options(cpp_common_lucene_test_skip_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_skip_reader COMMAND cpp_common_lucene_test_skip_reader)
set_tests_properties(cpp_common_lucene_skip_reader PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Task 5 — MultiLevelSkipListWriter + Lucene90SkipWriter
# =============================================================================

add_library(cpp_common_lucene_multi_level_skip_list_writer STATIC
    codecs/MultiLevelSkipListWriter.cpp)
target_include_directories(cpp_common_lucene_multi_level_skip_list_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_multi_level_skip_list_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_multi_level_skip_list_writer PUBLIC
    cpp_common_lucene_data_io)

add_library(cpp_common_lucene_lucene90_skip_writer STATIC
    codecs/lucene90/Lucene90SkipWriter.cpp)
target_include_directories(cpp_common_lucene_lucene90_skip_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_skip_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_skip_writer PUBLIC
    cpp_common_lucene_multi_level_skip_list_writer
    cpp_common_lucene_lucene90_for_util)

add_executable(cpp_common_lucene_test_skip_writer test_skip_writer_main.cpp)
target_link_libraries(cpp_common_lucene_test_skip_writer PRIVATE
    cpp_common_lucene_lucene90_skip_writer
    cpp_common_lucene_lucene90_skip_reader)
target_compile_options(cpp_common_lucene_test_skip_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_skip_writer COMMAND cpp_common_lucene_test_skip_writer)
set_tests_properties(cpp_common_lucene_skip_writer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Task 4 — PostingsWriterBase + PushPostingsWriterBase (abstracts)
# =============================================================================

add_library(cpp_common_lucene_postings_writer_base STATIC codecs/PostingsWriterBase.cpp)
target_include_directories(cpp_common_lucene_postings_writer_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_postings_writer_base PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_postings_writer_base PUBLIC
    cpp_common_lucene_postings_reader_base   # for BlockTermState
    cpp_common_lucene_data_io)

add_library(cpp_common_lucene_push_postings_writer_base STATIC codecs/PushPostingsWriterBase.cpp)
target_include_directories(cpp_common_lucene_push_postings_writer_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_push_postings_writer_base PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_push_postings_writer_base PUBLIC
    cpp_common_lucene_postings_writer_base
    cpp_common_lucene_field_infos)

# =============================================================================
# Phase 2 Task 14 — PostingsReaderBase + Lucene90PostingsFormat/Reader
# =============================================================================

# PostingsReaderBase (abstract) + BlockTermState (value type).
add_library(cpp_common_lucene_postings_reader_base STATIC
    codecs/PostingsReaderBase.cpp codecs/BlockTermState.cpp)
target_include_directories(cpp_common_lucene_postings_reader_base PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_postings_reader_base PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_postings_reader_base PUBLIC cpp_common_lucene_data_io)

# Lucene90PostingsReader + BlockDocsEnum + EverythingEnum (Phase 2 Task 15).
add_library(cpp_common_lucene_lucene90_postings_reader STATIC
    codecs/lucene90/Lucene90PostingsReader.cpp
    codecs/lucene90/BlockDocsEnum.cpp
    codecs/lucene90/EverythingEnum.cpp)
target_include_directories(cpp_common_lucene_lucene90_postings_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_postings_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_postings_reader PUBLIC
    cpp_common_lucene_postings_reader_base cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names cpp_common_lucene_lucene90_for_util
    cpp_common_lucene_lucene90_pfor_util cpp_common_lucene_lucene90_skip_reader
    cpp_common_lucene_field_infos cpp_common_lucene_segment_info)

# Lucene90PostingsFormat — fieldsProducer wired to BlockTreeTermsReader (Task 24).
# NOTE: cpp_common_lucene_blocktree_terms_enum is defined later in this file but
# CMake resolves library deps at link time, not parse time.
add_library(cpp_common_lucene_lucene90_postings_format STATIC
    codecs/lucene90/Lucene90PostingsFormat.cpp)
target_include_directories(cpp_common_lucene_lucene90_postings_format PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_postings_format PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_postings_format PUBLIC
    cpp_common_lucene_postings_format cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_blocktree_terms_enum)

# Smoke test.
add_executable(cpp_common_lucene_test_postings_reader test_postings_reader_main.cpp)
target_link_libraries(cpp_common_lucene_test_postings_reader PRIVATE
    cpp_common_lucene_lucene90_postings_format)
target_compile_options(cpp_common_lucene_test_postings_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_postings_reader COMMAND cpp_common_lucene_test_postings_reader)
set_tests_properties(cpp_common_lucene_postings_reader PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 16 — blocktree/Stats (per-field terms-dictionary statistics)
# =============================================================================

add_library(cpp_common_lucene_blocktree_stats STATIC
    codecs/blocktree/Stats.cpp)
target_include_directories(cpp_common_lucene_blocktree_stats PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_blocktree_stats PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_blocktree_stats test_blocktree_stats_main.cpp)
target_link_libraries(cpp_common_lucene_test_blocktree_stats PRIVATE cpp_common_lucene_blocktree_stats)
target_compile_options(cpp_common_lucene_test_blocktree_stats PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_blocktree_stats COMMAND cpp_common_lucene_test_blocktree_stats)
set_tests_properties(cpp_common_lucene_blocktree_stats PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 17 — BlockTreeTermsReader + FieldReader
# =============================================================================

add_library(cpp_common_lucene_blocktree_terms_reader STATIC
    codecs/blocktree/BlockTreeTermsReader.cpp
    codecs/blocktree/FieldReader.cpp)
target_include_directories(cpp_common_lucene_blocktree_terms_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_blocktree_terms_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_blocktree_terms_reader PUBLIC
    cpp_common_lucene_fields_producer
    cpp_common_lucene_fst
    cpp_common_lucene_fst_outputs
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_blocktree_stats
    cpp_common_lucene_postings_reader_base
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    cpp_common_lucene_blocktree_terms_enum)  # FieldReader::iterator constructs SegmentTermsEnum

add_executable(cpp_common_lucene_test_blocktree_terms_reader
    test_blocktree_terms_reader_main.cpp)
target_link_libraries(cpp_common_lucene_test_blocktree_terms_reader PRIVATE
    cpp_common_lucene_blocktree_terms_reader)
target_compile_options(cpp_common_lucene_test_blocktree_terms_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_blocktree_terms_reader
         COMMAND cpp_common_lucene_test_blocktree_terms_reader)
set_tests_properties(cpp_common_lucene_blocktree_terms_reader PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 18 — SegmentTermsEnum + SegmentTermsEnumFrame
# =============================================================================

add_library(cpp_common_lucene_blocktree_terms_enum STATIC
    codecs/blocktree/SegmentTermsEnum.cpp
    codecs/blocktree/SegmentTermsEnumFrame.cpp)
target_include_directories(cpp_common_lucene_blocktree_terms_enum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_blocktree_terms_enum PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_blocktree_terms_enum PUBLIC
    cpp_common_lucene_blocktree_terms_reader
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_fst_enum)

add_executable(cpp_common_lucene_test_segment_terms_enum
    test_segment_terms_enum_main.cpp)
target_link_libraries(cpp_common_lucene_test_segment_terms_enum PRIVATE
    cpp_common_lucene_blocktree_terms_enum)
target_compile_options(cpp_common_lucene_test_segment_terms_enum PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_segment_terms_enum
         COMMAND cpp_common_lucene_test_segment_terms_enum)
set_tests_properties(cpp_common_lucene_segment_terms_enum PROPERTIES LABELS "unit")

# Phase 2 Task 19 — IntersectTermsEnum (stub)
# DaCapo lusearch doesn't use automaton queries; every method throws.

add_library(cpp_common_lucene_blocktree_intersect_terms_enum STATIC
    codecs/blocktree/IntersectTermsEnum.cpp)
target_include_directories(cpp_common_lucene_blocktree_intersect_terms_enum PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_blocktree_intersect_terms_enum PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_blocktree_intersect_terms_enum PUBLIC
    cpp_common_lucene_blocktree_terms_reader)

add_executable(cpp_common_lucene_test_intersect_terms_enum test_intersect_terms_enum_main.cpp)
target_link_libraries(cpp_common_lucene_test_intersect_terms_enum PRIVATE
    cpp_common_lucene_blocktree_intersect_terms_enum)
target_compile_options(cpp_common_lucene_test_intersect_terms_enum PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_intersect_terms_enum COMMAND cpp_common_lucene_test_intersect_terms_enum)
set_tests_properties(cpp_common_lucene_intersect_terms_enum PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 20 — Lucene90NormsFormat + NormsProducer + NumericDocValues
# =============================================================================

add_library(cpp_common_lucene_lucene90_norms STATIC
    codecs/lucene90/Lucene90NormsFormat.cpp
    codecs/lucene90/Lucene90NormsProducer.cpp)
target_include_directories(cpp_common_lucene_lucene90_norms PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_norms PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_norms PUBLIC
    cpp_common_lucene_norms_format
    cpp_common_lucene_norms_producer
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    cpp_common_lucene_direct_packed
    cpp_common_lucene_buffered_io)

add_executable(cpp_common_lucene_test_norms_producer test_norms_producer_main.cpp)
target_link_libraries(cpp_common_lucene_test_norms_producer PRIVATE
    cpp_common_lucene_lucene90_norms)
target_compile_options(cpp_common_lucene_test_norms_producer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_norms_producer COMMAND cpp_common_lucene_test_norms_producer)
set_tests_properties(cpp_common_lucene_norms_producer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Task 12 — NormsConsumer + Lucene90NormsConsumer
# =============================================================================

add_library(cpp_common_lucene_norms_consumer STATIC codecs/NormsConsumer.cpp)
target_include_directories(cpp_common_lucene_norms_consumer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_norms_consumer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_library(cpp_common_lucene_lucene90_norms_consumer STATIC
    codecs/lucene90/Lucene90NormsConsumer.cpp)
target_include_directories(cpp_common_lucene_lucene90_norms_consumer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_norms_consumer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_norms_consumer PUBLIC
    cpp_common_lucene_norms_consumer
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    cpp_common_lucene_disi)

add_executable(cpp_common_lucene_test_norms_consumer test_norms_consumer_main.cpp)
target_link_libraries(cpp_common_lucene_test_norms_consumer PRIVATE
    cpp_common_lucene_lucene90_norms_consumer
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_fs_directory)
target_compile_options(cpp_common_lucene_test_norms_consumer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_norms_consumer COMMAND cpp_common_lucene_test_norms_consumer)
set_tests_properties(cpp_common_lucene_norms_consumer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 21 — LZ4 decompressor
# =============================================================================

add_library(cpp_common_lucene_lz4 STATIC
    codecs/lucene90/compressing/LZ4.cpp)
target_include_directories(cpp_common_lucene_lz4 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lz4 PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lz4 PUBLIC cpp_common_lucene_data_io)

add_executable(cpp_common_lucene_test_lz4_decompress test_lz4_decompress_main.cpp)
target_link_libraries(cpp_common_lucene_test_lz4_decompress PRIVATE cpp_common_lucene_lz4)
target_compile_options(cpp_common_lucene_test_lz4_decompress PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_lz4_decompress COMMAND cpp_common_lucene_test_lz4_decompress)
set_tests_properties(cpp_common_lucene_lz4_decompress PROPERTIES LABELS "unit")

# Phase 4 Task 9 — LZ4::compress + round-trip test
add_executable(cpp_common_lucene_test_lz4_compress test_lz4_compress_main.cpp)
target_link_libraries(cpp_common_lucene_test_lz4_compress PRIVATE cpp_common_lucene_lz4 cpp_common_lucene_index_io)
target_compile_options(cpp_common_lucene_test_lz4_compress PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_lz4_compress COMMAND cpp_common_lucene_test_lz4_compress)
set_tests_properties(cpp_common_lucene_lz4_compress PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 22 — Deflate decompressor
# =============================================================================

add_library(cpp_common_lucene_deflate_decompressor STATIC
    codecs/lucene90/compressing/DeflateDecompressor.cpp)
target_include_directories(cpp_common_lucene_deflate_decompressor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_deflate_decompressor PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_deflate_decompressor PUBLIC
    cpp_common_lucene_data_io ZLIB::ZLIB)

add_executable(cpp_common_lucene_test_deflate_decompress test_deflate_decompress_main.cpp)
target_link_libraries(cpp_common_lucene_test_deflate_decompress PRIVATE
    cpp_common_lucene_deflate_decompressor ZLIB::ZLIB)
target_compile_options(cpp_common_lucene_test_deflate_decompress PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_deflate_decompress COMMAND cpp_common_lucene_test_deflate_decompress)
set_tests_properties(cpp_common_lucene_deflate_decompress PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 23 — CompressingStoredFieldsReader
# =============================================================================

# DirectMonotonicReader (new; uses RandomAccessInput)
add_library(cpp_common_lucene_direct_monotonic_reader STATIC
    util/packed/DirectMonotonicReader.cpp)
target_include_directories(cpp_common_lucene_direct_monotonic_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_direct_monotonic_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_direct_monotonic_reader PUBLIC cpp_common_lucene_data_io)

# =============================================================================
# Phase 4 Task 10 — DirectMonotonicWriter + FieldsIndexWriter
# =============================================================================

# DirectMonotonicWriter (write-side counterpart to DirectMonotonicReader)
add_library(cpp_common_lucene_direct_monotonic_writer STATIC
    util/packed/DirectMonotonicWriter.cpp)
target_include_directories(cpp_common_lucene_direct_monotonic_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_direct_monotonic_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_direct_monotonic_writer PUBLIC
    cpp_common_lucene_data_io
    cpp_common_lucene_direct_packed)

# FieldsIndexReader (read-side; separate library for easier testing)
add_library(cpp_common_lucene_fields_index_reader STATIC
    codecs/lucene90/compressing/FieldsIndexReader.cpp)
target_include_directories(cpp_common_lucene_fields_index_reader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fields_index_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fields_index_reader PUBLIC
    cpp_common_lucene_direct_monotonic_reader
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names)

# FieldsIndexWriter (write-side counterpart to FieldsIndexReader)
add_library(cpp_common_lucene_fields_index_writer STATIC
    codecs/lucene90/compressing/FieldsIndexWriter.cpp)
target_include_directories(cpp_common_lucene_fields_index_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_fields_index_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_fields_index_writer PUBLIC
    cpp_common_lucene_direct_monotonic_writer
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names)

add_executable(cpp_common_lucene_test_fields_index_writer
    test_fields_index_writer_main.cpp)
target_link_libraries(cpp_common_lucene_test_fields_index_writer PRIVATE
    cpp_common_lucene_fields_index_writer
    cpp_common_lucene_fields_index_reader
    cpp_common_lucene_fs_directory)
target_compile_options(cpp_common_lucene_test_fields_index_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_fields_index_writer
    COMMAND cpp_common_lucene_test_fields_index_writer)
set_tests_properties(cpp_common_lucene_fields_index_writer PROPERTIES LABELS "unit")

# StoredFieldsInts
add_library(cpp_common_lucene_stored_fields_ints STATIC
    codecs/lucene90/compressing/StoredFieldsInts.cpp)
target_include_directories(cpp_common_lucene_stored_fields_ints PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_stored_fields_ints PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_stored_fields_ints PUBLIC cpp_common_lucene_data_io)

# CompressingStoredFieldsFormat + Reader + Writer + FieldsIndexReader + FieldsIndexWriter
add_library(cpp_common_lucene_compressing_stored_fields STATIC
    codecs/lucene90/compressing/Lucene90CompressingStoredFieldsFormat.cpp
    codecs/lucene90/compressing/Lucene90CompressingStoredFieldsReader.cpp)
target_include_directories(cpp_common_lucene_compressing_stored_fields PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_compressing_stored_fields PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_compressing_stored_fields PUBLIC
    cpp_common_lucene_stored_fields_format
    cpp_common_lucene_stored_fields_reader
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_lz4
    cpp_common_lucene_deflate_decompressor
    cpp_common_lucene_stored_fields_ints
    cpp_common_lucene_fields_index_reader
    cpp_common_lucene_fields_index_writer
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    ZLIB::ZLIB)

add_executable(cpp_common_lucene_test_stored_fields_reader
    test_stored_fields_reader_main.cpp)
target_link_libraries(cpp_common_lucene_test_stored_fields_reader PRIVATE
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_stored_fields_ints
    cpp_common_lucene_direct_monotonic_reader)
target_compile_options(cpp_common_lucene_test_stored_fields_reader PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_stored_fields_reader
    COMMAND cpp_common_lucene_test_stored_fields_reader)
set_tests_properties(cpp_common_lucene_stored_fields_reader PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Task 11 — Lucene90CompressingStoredFieldsWriter
# =============================================================================

add_library(cpp_common_lucene_compressing_stored_fields_writer STATIC
    codecs/lucene90/compressing/Lucene90CompressingStoredFieldsWriter.cpp)
target_include_directories(cpp_common_lucene_compressing_stored_fields_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_compressing_stored_fields_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_compressing_stored_fields_writer PUBLIC
    cpp_common_lucene_stored_fields_writer
    cpp_common_lucene_fields_index_writer
    cpp_common_lucene_lz4
    cpp_common_lucene_stored_fields_ints
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
)

add_executable(cpp_common_lucene_test_stored_fields_writer
    test_stored_fields_writer_main.cpp)
target_link_libraries(cpp_common_lucene_test_stored_fields_writer PRIVATE
    cpp_common_lucene_compressing_stored_fields_writer
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_fs_directory
)
target_compile_options(cpp_common_lucene_test_stored_fields_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_stored_fields_writer
    COMMAND cpp_common_lucene_test_stored_fields_writer)
set_tests_properties(cpp_common_lucene_stored_fields_writer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 2 Task 24 — Fixture walk integration test
# =============================================================================

# Lucene95Codec — concrete codec for Lucene 9.5+ indexes (read-side only).
add_library(cpp_common_lucene_lucene95_codec STATIC
    codecs/lucene95/Lucene95Codec.cpp)
target_include_directories(cpp_common_lucene_lucene95_codec PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene95_codec PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene95_codec PUBLIC
    cpp_common_lucene_codec
    cpp_common_lucene_lucene90_postings_format
    cpp_common_lucene_lucene90_segment_info_format
    cpp_common_lucene_lucene90_field_infos_format
    cpp_common_lucene_lucene94_field_infos_format
    cpp_common_lucene_lucene90_compound_format
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_blocktree_terms_enum)

# Fixture walk binary — takes an index directory, dumps canonical text to stdout.
# No automatic test (it takes a fixture path arg). Tests run via Python harness.
add_executable(cpp_common_lucene_test_phase2_fixture_walk
    test_phase2_fixture_walk_main.cpp)
target_link_libraries(cpp_common_lucene_test_phase2_fixture_walk PRIVATE
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_segment_info_format
    cpp_common_lucene_lucene90_field_infos_format
    cpp_common_lucene_lucene90_compound_format
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory)
target_compile_options(cpp_common_lucene_test_phase2_fixture_walk PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# =============================================================================
# Phase 4 Task 6 — Lucene90PostingsWriter (concrete write-side postings)
# =============================================================================

add_library(cpp_common_lucene_lucene90_postings_writer STATIC
    codecs/lucene90/Lucene90PostingsWriter.cpp)
target_include_directories(cpp_common_lucene_lucene90_postings_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_lucene90_postings_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_lucene90_postings_writer PUBLIC
    cpp_common_lucene_push_postings_writer_base
    cpp_common_lucene_lucene90_for_util
    cpp_common_lucene_lucene90_pfor_util
    cpp_common_lucene_lucene90_skip_writer
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    cpp_common_lucene_postings_reader_base   # BlockTermState
    cpp_common_lucene_bytesref)

add_executable(cpp_common_lucene_test_postings_writer test_postings_writer_main.cpp)
target_include_directories(cpp_common_lucene_test_postings_writer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_postings_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_postings_writer PRIVATE
    cpp_common_lucene_lucene90_postings_writer
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_fs_directory)
add_test(NAME cpp_common_lucene_postings_writer COMMAND cpp_common_lucene_test_postings_writer)
set_tests_properties(cpp_common_lucene_postings_writer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Task 8 — Lucene90BlockTreeTermsWriter
# =============================================================================

add_library(cpp_common_lucene_blocktree_terms_writer STATIC
    codecs/blocktree/Lucene90BlockTreeTermsWriter.cpp)
target_include_directories(cpp_common_lucene_blocktree_terms_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_blocktree_terms_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_blocktree_terms_writer PUBLIC
    cpp_common_lucene_fields_consumer
    cpp_common_lucene_fst_compiler
    cpp_common_lucene_fst_enum
    cpp_common_lucene_fst_outputs
    cpp_common_lucene_codec_util
    cpp_common_lucene_index_file_names
    cpp_common_lucene_blocktree_terms_reader   # for format constants
    cpp_common_lucene_blocktree_terms_enum     # SegmentTermsEnum used in writer
    cpp_common_lucene_postings_writer_base
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    cpp_common_lucene_bytesref
    cpp_common_lucene_bytes_arena
    cpp_common_lucene_intsref)

add_executable(cpp_common_lucene_test_blocktree_terms_writer
    test_blocktree_terms_writer_main.cpp)
target_include_directories(cpp_common_lucene_test_blocktree_terms_writer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_blocktree_terms_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_blocktree_terms_writer PRIVATE
    cpp_common_lucene_blocktree_terms_writer
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_writer
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_postings_format
    cpp_common_lucene_fs_directory
    cpp_common_lucene_segment_infos)
add_test(NAME cpp_common_lucene_blocktree_terms_writer
         COMMAND cpp_common_lucene_test_blocktree_terms_writer)
set_tests_properties(cpp_common_lucene_blocktree_terms_writer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 4 Task 14 — Phase 4 round-trip integration test
#
# Builds a 5-doc / 2-field tiny index entirely via cpp Phase 4 writers, then
# opens it with cpplusearch::DirectoryReader (Phase 3) and verifies every
# term, posting list, stored field, and norm value round-trips correctly.
# =============================================================================

add_executable(cpp_common_lucene_test_phase4_round_trip
    test_phase4_round_trip_main.cpp)
target_include_directories(cpp_common_lucene_test_phase4_round_trip PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    # Need cpplusearch headers (DirectoryReader, LuceneTerms, etc.)
    ${CMAKE_SOURCE_DIR}/cpp-lusearch)
target_compile_options(cpp_common_lucene_test_phase4_round_trip
    PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_phase4_round_trip PRIVATE
    # Phase 4 write-side
    cpp_common_lucene_blocktree_terms_writer
    cpp_common_lucene_lucene90_postings_writer
    cpp_common_lucene_lucene90_norms_consumer
    cpp_common_lucene_compressing_stored_fields_writer
    cpp_common_lucene_lucene90_segment_info_format
    cpp_common_lucene_lucene94_field_infos_format
    cpp_common_lucene_segment_infos
    # Phase 3 read-side (via cpplusearch)
    cpp_lusearch_directory_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec
    cpp_common_lucene_fs_directory)
add_test(NAME cpp_common_lucene_phase4_round_trip
         COMMAND cpp_common_lucene_test_phase4_round_trip)
set_tests_properties(cpp_common_lucene_phase4_round_trip PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 7 — TermsHash + TermsHashPerField + ByteSliceReader
# =============================================================================

add_library(cpp_common_lucene_terms_hash_per_field STATIC
    index/TermsHash.cpp
    index/TermsHashPerField.cpp
    index/ByteSliceReader.cpp)
target_include_directories(cpp_common_lucene_terms_hash_per_field PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_terms_hash_per_field PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_terms_hash_per_field PUBLIC
    cpp_common_lucene_byte_block_pool
    cpp_common_lucene_int_block_pool
    cpp_common_lucene_bytes_ref_hash
    cpp_common_lucene_parallel_postings_array
    cpp_common_lucene_field_infos
    cpp_common_lucene_data_io)

add_executable(cpp_common_lucene_test_terms_hash_per_field
    test_terms_hash_per_field_main.cpp)
target_include_directories(cpp_common_lucene_test_terms_hash_per_field PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_terms_hash_per_field PRIVATE
    ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_terms_hash_per_field PRIVATE
    cpp_common_lucene_terms_hash_per_field)
add_test(NAME cpp_common_lucene_terms_hash_per_field
         COMMAND cpp_common_lucene_test_terms_hash_per_field)
set_tests_properties(cpp_common_lucene_terms_hash_per_field PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 8 — FreqProxTermsWriter + FreqProxTermsWriterPerField
# =============================================================================

add_library(cpp_common_lucene_freq_prox_terms_writer STATIC
    index/FreqProxTermsWriter.cpp
    index/FreqProxTermsWriterPerField.cpp)
target_include_directories(cpp_common_lucene_freq_prox_terms_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_freq_prox_terms_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_freq_prox_terms_writer PUBLIC
    cpp_common_lucene_terms_hash_per_field
    cpp_common_lucene_parallel_postings_array
    cpp_common_lucene_freq_prox_fields)  # FreqProxTermsWriter::flush constructs FreqProxFields

add_executable(cpp_common_lucene_test_freq_prox_terms_writer
    test_freq_prox_terms_writer_main.cpp)
target_include_directories(cpp_common_lucene_test_freq_prox_terms_writer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_freq_prox_terms_writer PRIVATE
    ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_freq_prox_terms_writer PRIVATE
    cpp_common_lucene_freq_prox_terms_writer
    cpp_common_lucene_freq_prox_fields)
add_test(NAME cpp_common_lucene_freq_prox_terms_writer
         COMMAND cpp_common_lucene_test_freq_prox_terms_writer)
set_tests_properties(cpp_common_lucene_freq_prox_terms_writer PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 9 — FreqProxFields adapter (in-RAM Fields over FreqProx state)
# =============================================================================

add_library(cpp_common_lucene_freq_prox_fields STATIC
    index/FreqProxFields.cpp)
target_include_directories(cpp_common_lucene_freq_prox_fields PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_freq_prox_fields PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_freq_prox_fields PUBLIC
    cpp_common_lucene_freq_prox_terms_writer
    cpp_common_lucene_fields_consumer)

add_executable(cpp_common_lucene_test_freq_prox_fields
    test_freq_prox_fields_main.cpp)
target_include_directories(cpp_common_lucene_test_freq_prox_fields PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_freq_prox_fields PRIVATE
    ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_freq_prox_fields PRIVATE
    cpp_common_lucene_freq_prox_fields)
add_test(NAME cpp_common_lucene_freq_prox_fields
         COMMAND cpp_common_lucene_test_freq_prox_fields)
set_tests_properties(cpp_common_lucene_freq_prox_fields PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Task 10 — NormValuesWriter (per-doc norm value accumulator)
# =============================================================================

add_library(cpp_common_lucene_norm_values_writer STATIC
    index/NormValuesWriter.cpp)
target_include_directories(cpp_common_lucene_norm_values_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_norm_values_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_norm_values_writer PUBLIC
    cpp_common_lucene_lucene90_norms_consumer
    cpp_common_lucene_field_infos)

# =============================================================================
# Phase 5 Task 10 — StoredFieldsConsumer (per-doc stored field writer)
# =============================================================================

add_library(cpp_common_lucene_stored_fields_consumer STATIC
    index/StoredFieldsConsumer.cpp)
target_include_directories(cpp_common_lucene_stored_fields_consumer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_stored_fields_consumer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_stored_fields_consumer PUBLIC
    cpp_common_lucene_compressing_stored_fields_writer
    cpp_common_lucene_document_field
    cpp_common_lucene_field_infos)

# =============================================================================
# Phase 5 Task 12 — LiveIndexWriterConfig + IndexWriterConfig
# =============================================================================

add_library(cpp_common_lucene_index_writer_config STATIC
    index/LiveIndexWriterConfig.cpp
    index/IndexWriterConfig.cpp)
target_include_directories(cpp_common_lucene_index_writer_config PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_index_writer_config PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_index_writer_config PUBLIC cpp_common_lucene_analysis cpp_common_lucene_merge_policy)

# =============================================================================
# Phase 5 Task 13 — IndexingChain
# =============================================================================

add_library(cpp_common_lucene_indexing_chain STATIC
    index/IndexingChain.cpp)
target_include_directories(cpp_common_lucene_indexing_chain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_indexing_chain PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_indexing_chain PUBLIC
    cpp_common_lucene_freq_prox_terms_writer
    cpp_common_lucene_freq_prox_fields
    cpp_common_lucene_stored_fields_consumer
    cpp_common_lucene_norm_values_writer
    cpp_common_lucene_index_writer_config
    cpp_common_lucene_field_infos
    cpp_common_lucene_segment_info
    cpp_common_lucene_lucene94_field_infos_format
    cpp_common_lucene_blocktree_terms_writer
    cpp_common_lucene_lucene90_postings_writer
    cpp_common_lucene_lucene90_norms_consumer
    cpp_common_lucene_document_field
    cpp_common_lucene_document
    cpp_common_lucene_small_float)

# =============================================================================
# Phase 5 Task 14 — test_indexing_chain_one_doc
# =============================================================================

add_executable(cpp_common_lucene_test_indexing_chain_one_doc
    test_indexing_chain_one_doc_main.cpp)
target_include_directories(cpp_common_lucene_test_indexing_chain_one_doc
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_indexing_chain_one_doc
    PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_indexing_chain_one_doc PRIVATE
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_document
    cpp_common_lucene_analysis
    cpp_common_lucene_fs_directory)
add_test(NAME cpp_common_lucene_indexing_chain_one_doc
         COMMAND cpp_common_lucene_test_indexing_chain_one_doc)
set_tests_properties(cpp_common_lucene_indexing_chain_one_doc PROPERTIES LABELS "unit")

# =============================================================================
# Phase 5 Tasks 15-16 — ThreadState, DWPTPool, FlushPolicy, FlushByRamOrCountsPolicy
# =============================================================================

# Task 15: ThreadState + DocumentsWriterPerThreadPool
add_library(cpp_common_lucene_thread_state STATIC
    index/ThreadState.cpp
    index/DocumentsWriterPerThreadPool.cpp)
target_include_directories(cpp_common_lucene_thread_state PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_thread_state PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

# Task 16: FlushPolicy + FlushByRamOrCountsPolicy
add_library(cpp_common_lucene_flush_policy STATIC
    index/FlushPolicy.cpp
    index/FlushByRamOrCountsPolicy.cpp)
target_include_directories(cpp_common_lucene_flush_policy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_flush_policy PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_flush_policy PUBLIC cpp_common_lucene_index_writer_config)

# Task 17: DocumentsWriterPerThread
add_library(cpp_common_lucene_documents_writer_per_thread STATIC
    index/DocumentsWriterPerThread.cpp)
target_include_directories(cpp_common_lucene_documents_writer_per_thread PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_documents_writer_per_thread PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_documents_writer_per_thread PUBLIC
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_index_writer_config
    cpp_common_lucene_segment_info
    cpp_common_lucene_field_infos
    cpp_common_lucene_fs_directory
    cpp_common_lucene_document
    cpp_common_lucene_lucene90_segment_info_format
    cpp_common_lucene_lucene95_codec)

# Task 18: DocumentsWriterFlushControl
add_library(cpp_common_lucene_documents_writer_flush_control STATIC
    index/DocumentsWriterFlushControl.cpp)
target_include_directories(cpp_common_lucene_documents_writer_flush_control PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_documents_writer_flush_control PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_documents_writer_flush_control PUBLIC
    cpp_common_lucene_thread_state
    cpp_common_lucene_flush_policy
    cpp_common_lucene_documents_writer_per_thread
    cpp_common_lucene_index_writer_config)

# Task 19: DocumentsWriter
add_library(cpp_common_lucene_documents_writer STATIC
    index/DocumentsWriter.cpp)
target_include_directories(cpp_common_lucene_documents_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_documents_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_documents_writer PUBLIC
    cpp_common_lucene_documents_writer_flush_control
    cpp_common_lucene_documents_writer_per_thread
    cpp_common_lucene_thread_state
    cpp_common_lucene_flush_policy
    cpp_common_lucene_index_writer_config
    cpp_common_lucene_document)

# =============================================================================
# Phase 5 Task 20 — test_documents_writer_flush (Phase 5 exit gate)
#
# Drives 5 documents through DocumentsWriter::updateDocument + flushAllThreads,
# writes segments_1 manually from the returned FlushedSegment, then opens the
# directory via cpplusearch::DirectoryReader and asserts stored fields,
# term/posting lists, and norms all match the input.
# =============================================================================

add_executable(cpp_common_lucene_test_documents_writer_flush
    test_documents_writer_flush_main.cpp)
target_include_directories(cpp_common_lucene_test_documents_writer_flush PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    # Need cpplusearch headers (DirectoryReader, LuceneTerms, etc.)
    ${CMAKE_SOURCE_DIR}/cpp-lusearch)
target_compile_options(cpp_common_lucene_test_documents_writer_flush
    PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_documents_writer_flush PRIVATE
    # Phase 5 indexing pipeline
    cpp_common_lucene_documents_writer
    cpp_common_lucene_documents_writer_per_thread
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_document
    cpp_common_lucene_analysis
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory
    # Phase 3 read-side (via cpplusearch) — mirror Phase 4 round-trip link list
    cpp_lusearch_directory_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec)
add_test(NAME cpp_common_lucene_documents_writer_flush
         COMMAND cpp_common_lucene_test_documents_writer_flush)
set_tests_properties(cpp_common_lucene_documents_writer_flush PROPERTIES LABELS "unit")
# Phase 6 Tasks 1-2: Attribute, AttributeImpl, AttributeReflector, AttributeFactory
add_library(cpp_common_lucene_attribute_impl STATIC util/AttributeImpl.cpp)
target_include_directories(cpp_common_lucene_attribute_impl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_attribute_impl PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_library(cpp_common_lucene_attribute_factory STATIC util/AttributeFactory.cpp)
target_include_directories(cpp_common_lucene_attribute_factory PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_attribute_factory PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_attribute_factory PUBLIC cpp_common_lucene_attribute_impl)

add_executable(cpp_common_lucene_test_attribute_factory test_attribute_factory_main.cpp)
target_link_libraries(cpp_common_lucene_test_attribute_factory PRIVATE cpp_common_lucene_attribute_factory)
target_compile_options(cpp_common_lucene_test_attribute_factory PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_attribute_factory COMMAND cpp_common_lucene_test_attribute_factory)
set_tests_properties(cpp_common_lucene_attribute_factory PROPERTIES LABELS "unit")

# Phase 6 Task 3: AttributeSource
add_library(cpp_common_lucene_attribute_source STATIC util/AttributeSource.cpp)
target_include_directories(cpp_common_lucene_attribute_source PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_attribute_source PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_attribute_source PUBLIC cpp_common_lucene_attribute_factory)

add_executable(cpp_common_lucene_test_attribute_source test_attribute_source_main.cpp)
target_link_libraries(cpp_common_lucene_test_attribute_source PRIVATE cpp_common_lucene_attribute_source)
target_compile_options(cpp_common_lucene_test_attribute_source PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_attribute_source COMMAND cpp_common_lucene_test_attribute_source)
set_tests_properties(cpp_common_lucene_attribute_source PROPERTIES LABELS "unit")

# Phase 6 Tasks 5-8: 4 token attribute interfaces + impls + PackedTokenAttributeImpl
add_library(cpp_common_lucene_token_attributes STATIC
    analysis/tokenattributes/CharTermAttributeImpl.cpp
    analysis/tokenattributes/OffsetAttributeImpl.cpp
    analysis/tokenattributes/PositionIncrementAttributeImpl.cpp
    analysis/tokenattributes/TypeAttributeImpl.cpp
    analysis/tokenattributes/PackedTokenAttributeImpl.cpp)
target_include_directories(cpp_common_lucene_token_attributes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_token_attributes PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_token_attributes PUBLIC cpp_common_lucene_attribute_source)

add_executable(cpp_common_lucene_test_packed_token_attribute_impl
    test_packed_token_attribute_impl_main.cpp)
target_link_libraries(cpp_common_lucene_test_packed_token_attribute_impl
    PRIVATE cpp_common_lucene_token_attributes)
target_compile_options(cpp_common_lucene_test_packed_token_attribute_impl
    PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_packed_token_attribute_impl
         COMMAND cpp_common_lucene_test_packed_token_attribute_impl)

# Phase 6 Task 10: StandardTokenizerImpl + tables (JFlex state machine, UTF-16)
add_library(cpp_common_lucene_standard_tokenizer_impl STATIC
    analysis/standard/StandardTokenizerImpl.cpp)
target_include_directories(cpp_common_lucene_standard_tokenizer_impl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_standard_tokenizer_impl PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_standard_tokenizer_impl PUBLIC cpp_common_lucene_analysis)

# Phase 6 Task 11: StandardTokenizer (token generation loop, UTF-16 → UTF-8)
add_library(cpp_common_lucene_standard_tokenizer STATIC
    analysis/standard/StandardTokenizer.cpp)
target_include_directories(cpp_common_lucene_standard_tokenizer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_standard_tokenizer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_standard_tokenizer PUBLIC
    cpp_common_lucene_standard_tokenizer_impl
    cpp_common_lucene_analysis)

add_executable(cpp_common_lucene_test_standard_tokenizer test_standard_tokenizer_main.cpp)
target_link_libraries(cpp_common_lucene_test_standard_tokenizer PRIVATE cpp_common_lucene_standard_tokenizer)
add_test(NAME cpp_common_lucene_standard_tokenizer COMMAND cpp_common_lucene_test_standard_tokenizer)
set_tests_properties(cpp_common_lucene_standard_tokenizer PROPERTIES LABELS "unit")

# Phase 6 Task 13: StandardAnalyzer (StandardTokenizer + LowerCaseFilter chain)
add_library(cpp_common_lucene_standard_analyzer STATIC
    analysis/standard/StandardAnalyzer.cpp)
target_include_directories(cpp_common_lucene_standard_analyzer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_standard_analyzer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_standard_analyzer PUBLIC
    cpp_common_lucene_standard_tokenizer
    cpp_common_lucene_analysis)

add_executable(cpp_common_lucene_test_standard_analyzer test_standard_analyzer_main.cpp)
target_link_libraries(cpp_common_lucene_test_standard_analyzer PRIVATE cpp_common_lucene_standard_analyzer)
target_compile_options(cpp_common_lucene_test_standard_analyzer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_standard_analyzer COMMAND cpp_common_lucene_test_standard_analyzer)
set_tests_properties(cpp_common_lucene_standard_analyzer PROPERTIES LABELS "unit")

set_tests_properties(cpp_common_lucene_packed_token_attribute_impl PROPERTIES LABELS "unit")

# Phase 6 Task 14: StandardAnalyzer dump — EXIT GATE
# Byte-identical comparison against Java reference (LuceneTokenStreamDumper --fields=tsmf)
add_executable(cpp_common_lucene_test_standard_analyzer_dump
    test_standard_analyzer_dump_main.cpp)
target_link_libraries(cpp_common_lucene_test_standard_analyzer_dump PRIVATE
    cpp_common_lucene_standard_analyzer)
target_compile_options(cpp_common_lucene_test_standard_analyzer_dump PRIVATE
    ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_standard_analyzer_dump
         COMMAND bash -c
         "$<TARGET_FILE:cpp_common_lucene_test_standard_analyzer_dump> ${CMAKE_CURRENT_SOURCE_DIR}/test_fixtures/shakespeare_snippet.txt | diff - ${CMAKE_CURRENT_SOURCE_DIR}/test_fixtures/shakespeare_snippet_tokens.txt")
set_tests_properties(cpp_common_lucene_standard_analyzer_dump PROPERTIES LABELS "unit")

# =============================================================================
# Phase 7 Task 1-2 — MergePolicy, NoMergePolicy, MergeScheduler, SerialMergeScheduler
# =============================================================================

add_library(cpp_common_lucene_merge_policy STATIC
    index/MergePolicy.cpp
    index/NoMergePolicy.cpp
    index/MergeScheduler.cpp
    index/SerialMergeScheduler.cpp)
target_include_directories(cpp_common_lucene_merge_policy PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_merge_policy PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})

add_executable(cpp_common_lucene_test_no_merge_policy test_no_merge_policy_main.cpp)
target_link_libraries(cpp_common_lucene_test_no_merge_policy PRIVATE cpp_common_lucene_merge_policy)
target_compile_options(cpp_common_lucene_test_no_merge_policy PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_no_merge_policy COMMAND cpp_common_lucene_test_no_merge_policy)
set_tests_properties(cpp_common_lucene_no_merge_policy PROPERTIES LABELS "unit")

# Phase 7 Task 3 — IndexFileDeleter
# =============================================================================

add_library(cpp_common_lucene_index_file_deleter STATIC index/IndexFileDeleter.cpp)
target_include_directories(cpp_common_lucene_index_file_deleter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_index_file_deleter PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_index_file_deleter PUBLIC
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory)

add_executable(cpp_common_lucene_test_index_file_deleter test_index_file_deleter_main.cpp)
target_link_libraries(cpp_common_lucene_test_index_file_deleter PRIVATE cpp_common_lucene_index_file_deleter)
target_compile_options(cpp_common_lucene_test_index_file_deleter PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
add_test(NAME cpp_common_lucene_index_file_deleter COMMAND cpp_common_lucene_test_index_file_deleter)
set_tests_properties(cpp_common_lucene_index_file_deleter PROPERTIES LABELS "unit")

# =============================================================================
# Phase 7 Task 5 — IndexWriter (addDocument + commit + close)
# =============================================================================

add_library(cpp_common_lucene_index_writer STATIC index/IndexWriter.cpp)
target_include_directories(cpp_common_lucene_index_writer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_index_writer PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_index_writer PUBLIC
    cpp_common_lucene_documents_writer
    cpp_common_lucene_index_file_deleter
    cpp_common_lucene_segment_infos
    cpp_common_lucene_index_writer_config
    cpp_common_lucene_merge_policy
    cpp_common_lucene_document)

add_executable(cpp_common_lucene_test_index_writer_smoke
    test_index_writer_smoke_main.cpp)
target_include_directories(cpp_common_lucene_test_index_writer_smoke PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_lucene_test_index_writer_smoke
    PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_index_writer_smoke PRIVATE
    cpp_common_lucene_index_writer
    cpp_common_lucene_analysis
    cpp_common_lucene_fs_directory
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_documents_writer_per_thread)
add_test(NAME cpp_common_lucene_index_writer_smoke
         COMMAND cpp_common_lucene_test_index_writer_smoke)
set_tests_properties(cpp_common_lucene_index_writer_smoke PROPERTIES LABELS "unit")

# =============================================================================
# Phase 7 Task 6 — IndexWriter round-trip EXIT GATE
#
# Multi-segment write via IndexWriter (2 commits → _0 + _1), readback via
# cpplusearch::DirectoryReader.  Verifies stored fields, term/posting lists,
# and norms across both segments.  Also exercises
# DirectoryReader::open(IndexWriter&) overload.
# =============================================================================

add_executable(cpp_common_lucene_test_index_writer_round_trip
    test_index_writer_round_trip_main.cpp)
target_include_directories(cpp_common_lucene_test_index_writer_round_trip PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    # Need cpplusearch headers (DirectoryReader, LuceneTerms, etc.)
    ${CMAKE_SOURCE_DIR}/cpp-lusearch)
target_compile_options(cpp_common_lucene_test_index_writer_round_trip
    PRIVATE ${CPP_COMMON_LUCENE_WARNINGS})
target_link_libraries(cpp_common_lucene_test_index_writer_round_trip PRIVATE
    # Phase 7 IndexWriter
    cpp_common_lucene_index_writer
    # Phase 5 indexing pipeline
    cpp_common_lucene_documents_writer
    cpp_common_lucene_documents_writer_per_thread
    cpp_common_lucene_indexing_chain
    cpp_common_lucene_document
    cpp_common_lucene_analysis
    cpp_common_lucene_segment_infos
    cpp_common_lucene_fs_directory
    # Phase 3 read-side (via cpplusearch) — mirror Phase 5 exit gate
    cpp_lusearch_directory_reader
    cpp_lusearch_lucene_terms
    cpp_lusearch_lucene_segment_reader
    cpp_common_lucene_blocktree_terms_enum
    cpp_common_lucene_lucene90_postings_reader
    cpp_common_lucene_lucene90_norms
    cpp_common_lucene_compressing_stored_fields
    cpp_common_lucene_lucene95_codec)
add_test(NAME cpp_common_lucene_index_writer_round_trip
         COMMAND cpp_common_lucene_test_index_writer_round_trip)
set_tests_properties(cpp_common_lucene_index_writer_round_trip PROPERTIES LABELS "unit")

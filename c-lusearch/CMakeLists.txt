if(NOT ICU_FOUND)
  message(WARNING "ICU not found -- skipping c-lusearch")
  return()
endif()

set(SRCS lusearch.c index_reader.c searcher.c query.c norms.c alloc_track.c)
set(LIBS Threads::Threads m ICU::uc ICU::i18n ICU::data)

add_executable(lusearch ${SRCS})
target_link_libraries(lusearch PRIVATE ${LIBS})

# Tests
add_executable(test_query_main test_query_main.c query.c alloc_track.c)
target_link_libraries(test_query_main PRIVATE Threads::Threads m ICU::uc ICU::i18n ICU::data)
add_test(NAME lusearch_query COMMAND test_query_main)

add_executable(test_index_reader_main test_index_reader_main.c index_reader.c norms.c alloc_track.c)
target_link_libraries(test_index_reader_main PRIVATE Threads::Threads m ICU::uc ICU::i18n ICU::data)
add_test(NAME lusearch_index_reader COMMAND test_index_reader_main)

add_executable(test_searcher_main test_searcher_main.c searcher.c index_reader.c norms.c alloc_track.c)
target_link_libraries(test_searcher_main PRIVATE Threads::Threads m ICU::uc ICU::i18n ICU::data)
add_test(NAME lusearch_searcher COMMAND test_searcher_main)

add_allocator_variants(lusearch SRCS ${SRCS} LIBS ${LIBS})

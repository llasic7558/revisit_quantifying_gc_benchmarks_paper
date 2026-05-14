if(NOT ICU_FOUND)
  message(WARNING "ICU not found -- skipping c-luindex")
  return()
endif()

# Lucene 9.7.0 StandardAnalyzer transliteration (scanner + attributes + filter).
set(TOKSTACK
    std_analyzer.c std_tokenizer.c std_tokenizer_impl.c lowercase_filter.c
    token_stream.c char_term_attr.c offset_attr.c type_attr.c posinc_attr.c
    lucene_chars.c)

set(SRCS luindex.c index.c writer.c input.c norms.c alloc_track.c ${TOKSTACK})
set(LIBS ICU::uc ICU::i18n ICU::data m)

add_executable(luindex ${SRCS})
target_link_libraries(luindex PRIVATE ${LIBS})

# Tests
add_executable(test_input_main test_input_main.c input.c alloc_track.c)
add_test(NAME luindex_input COMMAND test_input_main)

add_executable(test_index_main test_index_main.c index.c ${TOKSTACK} alloc_track.c)
target_link_libraries(test_index_main PRIVATE ICU::uc ICU::i18n ICU::data)
add_test(NAME luindex_index COMMAND test_index_main)

add_executable(test_writer_main test_writer_main.c writer.c index.c norms.c ${TOKSTACK} alloc_track.c)
target_link_libraries(test_writer_main PRIVATE ICU::uc ICU::i18n ICU::data)
add_test(NAME luindex_writer COMMAND test_writer_main)

add_executable(test_norms_main test_norms_main.c norms.c alloc_track.c)
target_link_libraries(test_norms_main PRIVATE m)
add_test(NAME luindex_norms COMMAND test_norms_main)

add_executable(test_lucene_chars_main test_lucene_chars_main.c lucene_chars.c)
add_test(NAME luindex_lucene_chars COMMAND test_lucene_chars_main)

add_executable(test_char_term_attr_main test_char_term_attr_main.c
               char_term_attr.c lucene_chars.c alloc_track.c)
add_test(NAME luindex_char_term_attr COMMAND test_char_term_attr_main)

add_executable(test_token_stream_main test_token_stream_main.c
               token_stream.c char_term_attr.c lucene_chars.c
               offset_attr.c type_attr.c posinc_attr.c alloc_track.c)
add_test(NAME luindex_token_stream COMMAND test_token_stream_main)

add_allocator_variants(luindex SRCS ${SRCS} LIBS ${LIBS})

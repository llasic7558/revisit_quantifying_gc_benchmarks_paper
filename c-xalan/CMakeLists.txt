set(SRCS xalan.c xml_parser.c xsl_parser.c xsl_transform.c xml_serialize.c xpath.c alloc_track.c)
set(LIBS Threads::Threads m)

add_executable(xalan ${SRCS})
target_link_libraries(xalan PRIVATE ${LIBS})

# Tests
add_executable(test_xml_parser_main test_xml_parser_main.c xml_parser.c alloc_track.c)
target_link_libraries(test_xml_parser_main PRIVATE Threads::Threads m)
add_test(NAME xalan_xml_parser COMMAND test_xml_parser_main)

add_executable(test_xsl_main test_xsl_main.c xml_parser.c xsl_parser.c xsl_transform.c
               xml_serialize.c xpath.c alloc_track.c)
target_link_libraries(test_xsl_main PRIVATE ${LIBS})
add_test(NAME xalan_xsl COMMAND test_xsl_main)

add_allocator_variants(xalan SRCS ${SRCS} LIBS ${LIBS})

set(SRCS xalan.c xml_parser.c xsl_parser.c xsl_transform.c xml_serialize.c xpath.c
         xalan_libxslt.c alloc_track.c)
set(LIBS Threads::Threads m)

if(PkgConfig_FOUND)
  pkg_check_modules(LIBXML2 IMPORTED_TARGET libxml-2.0)
  pkg_check_modules(LIBXSLT IMPORTED_TARGET libxslt)
endif()

if(LIBXML2_FOUND AND LIBXSLT_FOUND)
  add_compile_definitions(HAVE_LIBXSLT)
  list(APPEND LIBS PkgConfig::LIBXML2 PkgConfig::LIBXSLT)
endif()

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

set(SRCS fop.c alloc_track.c xml_parser.c fo_tree.c fo_properties.c
         layout_block.c layout_inline.c layout_page.c fonts_afm.c pdf_writer.c)
set(LIBS m Threads::Threads)
set(EXTRA_FLAGS -g -Wshadow -Wstrict-prototypes)

add_executable(fop ${SRCS})
target_link_libraries(fop PRIVATE ${LIBS})
target_compile_options(fop PRIVATE ${EXTRA_FLAGS})

# Tests (target name test_xml_parser_main_fop avoids collision with c-xalan)
add_executable(test_xml_parser_main_fop test_xml_parser_main.c xml_parser.c alloc_track.c)
target_link_libraries(test_xml_parser_main_fop PRIVATE m Threads::Threads)
target_compile_options(test_xml_parser_main_fop PRIVATE ${EXTRA_FLAGS})
add_test(NAME fop_xml_parser COMMAND test_xml_parser_main_fop
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_fo_tree_main test_fo_tree_main.c fo_tree.c fo_properties.c
               xml_parser.c alloc_track.c)
target_link_libraries(test_fo_tree_main PRIVATE m Threads::Threads)
target_compile_options(test_fo_tree_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME fop_fo_tree COMMAND test_fo_tree_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_fonts_afm_main test_fonts_afm_main.c fonts_afm.c alloc_track.c)
target_link_libraries(test_fonts_afm_main PRIVATE m Threads::Threads)
target_compile_options(test_fonts_afm_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME fop_fonts_afm COMMAND test_fonts_afm_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_pdf_writer_main test_pdf_writer_main.c pdf_writer.c layout_block.c
               layout_inline.c fonts_afm.c fo_tree.c fo_properties.c xml_parser.c alloc_track.c)
target_link_libraries(test_pdf_writer_main PRIVATE m Threads::Threads)
target_compile_options(test_pdf_writer_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME fop_pdf_writer COMMAND test_pdf_writer_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

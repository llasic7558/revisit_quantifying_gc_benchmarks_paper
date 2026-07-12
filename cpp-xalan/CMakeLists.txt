# cpp-xalan — idiomatic C++ port of c-xalan's XSLT-subset engine.
# Mirrors DaCapo xalan: transform the DocBook XML corpus with xmlspec.xsl.
cmake_minimum_required(VERSION 3.16)

set(CPP_XALAN_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Engine libraries and executable are added incrementally by the port tasks.

add_library(cpp_xalan_dom STATIC Dom.cpp)
target_include_directories(cpp_xalan_dom PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_xalan_dom PUBLIC cpp_common_alloc_track)
target_compile_options(cpp_xalan_dom PRIVATE ${CPP_XALAN_WARNINGS})

add_executable(cpp_xalan_test_dom_parser test_dom_parser_main.cpp)
target_link_libraries(cpp_xalan_test_dom_parser PRIVATE cpp_xalan_dom)
target_compile_options(cpp_xalan_test_dom_parser PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_dom_parser COMMAND cpp_xalan_test_dom_parser)

add_library(cpp_xalan_serialize STATIC Serialize.cpp)
target_include_directories(cpp_xalan_serialize PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_xalan_serialize PUBLIC cpp_xalan_dom)
target_compile_options(cpp_xalan_serialize PRIVATE ${CPP_XALAN_WARNINGS})

add_executable(cpp_xalan_test_serialize test_serialize_main.cpp)
target_link_libraries(cpp_xalan_test_serialize PRIVATE cpp_xalan_serialize)
target_compile_options(cpp_xalan_test_serialize PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_serialize COMMAND cpp_xalan_test_serialize)

add_library(cpp_xalan_xpath STATIC XPath.cpp)
target_include_directories(cpp_xalan_xpath PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_xalan_xpath PUBLIC cpp_xalan_dom)
target_compile_options(cpp_xalan_xpath PRIVATE ${CPP_XALAN_WARNINGS})

add_executable(cpp_xalan_test_xpath test_xpath_main.cpp)
target_link_libraries(cpp_xalan_test_xpath PRIVATE cpp_xalan_xpath)
target_compile_options(cpp_xalan_test_xpath PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_xpath COMMAND cpp_xalan_test_xpath)

add_library(cpp_xalan_stylesheet STATIC Stylesheet.cpp)
target_include_directories(cpp_xalan_stylesheet PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_xalan_stylesheet PUBLIC cpp_xalan_dom)
target_compile_options(cpp_xalan_stylesheet PRIVATE ${CPP_XALAN_WARNINGS})

add_executable(cpp_xalan_test_stylesheet test_stylesheet_main.cpp)
target_link_libraries(cpp_xalan_test_stylesheet PRIVATE cpp_xalan_stylesheet)
target_compile_options(cpp_xalan_test_stylesheet PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_stylesheet COMMAND cpp_xalan_test_stylesheet)

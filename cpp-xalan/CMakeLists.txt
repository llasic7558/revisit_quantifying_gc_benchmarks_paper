# cpp-xalan — idiomatic C++ port of c-xalan's XSLT-subset engine.
# Mirrors DaCapo xalan: transform the DocBook XML corpus with xmlspec.xsl.
# (cmake_minimum_required / CXX standard are set by the root CMakeLists.txt;
#  like the sibling cpp-* subdirs, this one does not repeat them.)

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

add_library(cpp_xalan_transform STATIC Transform.cpp)
target_include_directories(cpp_xalan_transform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_xalan_transform PUBLIC
    cpp_xalan_dom cpp_xalan_xpath cpp_xalan_stylesheet cpp_xalan_serialize)
target_compile_options(cpp_xalan_transform PRIVATE ${CPP_XALAN_WARNINGS})

# cpp_xalan_stylesheet only DECLARES XslInstruction::execute() (Instructions.hpp);
# the real bodies are DEFINED in cpp_xalan_transform (Transform.cpp, Task 6).
# Any consumer that instantiates a concrete XslInstruction subclass -- which
# xsl_parse() does -- needs those definitions at link time, so
# cpp_xalan_test_stylesheet (built from Task 5, before Transform.cpp existed)
# now links cpp_xalan_transform too.
add_executable(cpp_xalan_test_stylesheet test_stylesheet_main.cpp)
target_link_libraries(cpp_xalan_test_stylesheet PRIVATE cpp_xalan_transform)
target_compile_options(cpp_xalan_test_stylesheet PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_stylesheet COMMAND cpp_xalan_test_stylesheet)

add_executable(cpp_xalan_test_transform test_transform_main.cpp)
target_link_libraries(cpp_xalan_test_transform PRIVATE cpp_xalan_transform)
target_compile_options(cpp_xalan_test_transform PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_transform COMMAND cpp_xalan_test_transform)

add_library(cpp_xalan_core STATIC Xalan.cpp)
target_include_directories(cpp_xalan_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_xalan_core PUBLIC
    cpp_xalan_dom cpp_xalan_xpath cpp_xalan_stylesheet cpp_xalan_serialize cpp_xalan_transform)
target_compile_options(cpp_xalan_core PRIVATE ${CPP_XALAN_WARNINGS})

add_executable(cpp_xalan main.cpp)
target_link_libraries(cpp_xalan PRIVATE cpp_xalan_core cpp_common_alloc_track cpp_common_mallinfo_check)
target_compile_options(cpp_xalan PRIVATE ${CPP_XALAN_WARNINGS})

add_executable(cpp_xalan_test_smoke test_smoke_main.cpp)
target_link_libraries(cpp_xalan_test_smoke PRIVATE cpp_xalan_core)
target_compile_options(cpp_xalan_test_smoke PRIVATE ${CPP_XALAN_WARNINGS})
add_test(NAME cpp_xalan_smoke COMMAND cpp_xalan_test_smoke)

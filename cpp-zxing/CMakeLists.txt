# cpp-zxing — thin C++ harness over the vendored zxing-cpp library.
# Mirrors DaCapo zxing: decode the blackbox barcode corpus, one TSV row per barcode.
# (CXX standard / cmake_minimum are set by the root CMakeLists.txt.)

set(CPP_ZXING_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Vendored library — readers only, no writers/examples/tests/c-api.
set(ZXING_WRITERS     OFF CACHE BOOL "" FORCE)
set(ZXING_EXAMPLES    OFF CACHE BOOL "" FORCE)
set(ZXING_C_API       OFF CACHE BOOL "" FORCE)
set(ZXING_UNIT_TESTS  OFF CACHE BOOL "" FORCE)
add_subdirectory(vendor/zxing-cpp EXCLUDE_FROM_ALL)

# Link/API smoke test.
add_executable(cpp_zxing_test_link test_link_main.cpp)
target_link_libraries(cpp_zxing_test_link PRIVATE ZXing::ZXing)
target_compile_options(cpp_zxing_test_link PRIVATE ${CPP_ZXING_WARNINGS})
add_test(NAME cpp_zxing_link COMMAND cpp_zxing_test_link)
set_tests_properties(cpp_zxing_link PROPERTIES LABELS "unit")

add_library(cpp_zxing_corpus STATIC Corpus.cpp)
target_include_directories(cpp_zxing_corpus PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_zxing_corpus PRIVATE ${CPP_ZXING_WARNINGS})

add_executable(cpp_zxing_test_corpus test_corpus_main.cpp)
target_link_libraries(cpp_zxing_test_corpus PRIVATE cpp_zxing_corpus)
target_compile_options(cpp_zxing_test_corpus PRIVATE ${CPP_ZXING_WARNINGS})
add_test(NAME cpp_zxing_corpus COMMAND cpp_zxing_test_corpus)
set_tests_properties(cpp_zxing_corpus PROPERTIES LABELS "unit")

add_library(cpp_zxing_imageload STATIC ImageLoad.cpp)
target_include_directories(cpp_zxing_imageload
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_SOURCE_DIR}/c-zxing)      # reuse stb_image.h
target_link_libraries(cpp_zxing_imageload PUBLIC ZXing::ZXing)
target_compile_options(cpp_zxing_imageload PRIVATE ${CPP_ZXING_WARNINGS})

add_executable(cpp_zxing_test_imageload test_imageload_main.cpp)
target_link_libraries(cpp_zxing_test_imageload PRIVATE cpp_zxing_imageload)
target_compile_options(cpp_zxing_test_imageload PRIVATE ${CPP_ZXING_WARNINGS})
add_test(NAME cpp_zxing_imageload COMMAND cpp_zxing_test_imageload)
set_tests_properties(cpp_zxing_imageload PROPERTIES LABELS "unit")

add_library(cpp_zxing_decode STATIC Decode.cpp)
target_include_directories(cpp_zxing_decode PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_zxing_decode PUBLIC cpp_zxing_imageload ZXing::ZXing)
target_compile_options(cpp_zxing_decode PRIVATE ${CPP_ZXING_WARNINGS})

add_executable(cpp_zxing_test_decode test_decode_main.cpp)
target_link_libraries(cpp_zxing_test_decode PRIVATE cpp_zxing_decode)
target_compile_options(cpp_zxing_test_decode PRIVATE ${CPP_ZXING_WARNINGS})
add_test(NAME cpp_zxing_decode COMMAND cpp_zxing_test_decode)
set_tests_properties(cpp_zxing_decode PROPERTIES LABELS "unit")

add_executable(cpp_zxing main.cpp)
target_include_directories(cpp_zxing PRIVATE ${CMAKE_SOURCE_DIR}/cpp-common)
target_link_libraries(cpp_zxing PRIVATE
    cpp_zxing_corpus cpp_zxing_imageload cpp_zxing_decode
    cpp_common_alloc_track)
target_compile_options(cpp_zxing PRIVATE ${CPP_ZXING_WARNINGS})

add_test(
    NAME    cpp_zxing_equivalence_small
    COMMAND pytest -x -q test_cpp_zxing_equivalence.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_zxing_equivalence_small PROPERTIES LABELS "equivalence;slow")

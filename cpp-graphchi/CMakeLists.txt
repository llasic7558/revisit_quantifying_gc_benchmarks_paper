# cpp-graphchi — idiomatic C++ port of DaCapo's graphchi ALS benchmark.
# Mirrors edu.cmu.graphchi.* + Apache Commons Math in idiomatic C++.
# Guarded: if Eigen or zlib is unavailable the port is skipped, not an error.

find_path(EIGEN3_INCLUDE_DIR NAMES Eigen/Dense
    PATH_SUFFIXES eigen3
    HINTS ${CMAKE_CURRENT_SOURCE_DIR}/upstream/eigen
          /usr/local/opt/eigen/include
          /opt/homebrew/include
          /usr/include)
find_package(ZLIB QUIET)

if(NOT EIGEN3_INCLUDE_DIR OR NOT ZLIB_FOUND)
    message(STATUS
        "cpp-graphchi: skipping (Eigen=${EIGEN3_INCLUDE_DIR} ZLIB_FOUND=${ZLIB_FOUND})")
    return()
endif()
message(STATUS "cpp-graphchi: Eigen at ${EIGEN3_INCLUDE_DIR}")

set(CPP_GRAPHCHI_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# Include-dir carrier for header-only components + tests.
add_library(cpp_graphchi_headers INTERFACE)
target_include_directories(cpp_graphchi_headers INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(cpp_graphchi_headers SYSTEM INTERFACE ${EIGEN3_INCLUDE_DIR})

# Main executable (sources grow as later tasks add cpp_graphchi_core).
add_executable(cpp_graphchi main.cpp)
target_link_libraries(cpp_graphchi PRIVATE cpp_graphchi_headers ZLIB::ZLIB
    cpp_common_mallinfo_check)  # PUBLIC-links cpp_common_alloc_track transitively
target_include_directories(cpp_graphchi PRIVATE ${CMAKE_SOURCE_DIR}/cpp-common)
target_compile_options(cpp_graphchi PRIVATE ${CPP_GRAPHCHI_WARNINGS})
set_target_properties(cpp_graphchi PROPERTIES INTERPROCEDURAL_OPTIMIZATION OFF)

# Unit test: JavaRandom bit-identical to java.util.Random
add_executable(cpp_graphchi_test_java_random test_java_random_main.cpp)
target_link_libraries(cpp_graphchi_test_java_random PRIVATE cpp_graphchi_headers)
target_compile_options(cpp_graphchi_test_java_random PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_java_random
         COMMAND cpp_graphchi_test_java_random
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_graphchi_java_random PROPERTIES LABELS "unit")

# Unit test: linalg wrappers (RealMatrix/RealVector/CholeskyDecomposition)
add_executable(cpp_graphchi_test_linalg test_linalg_main.cpp)
target_link_libraries(cpp_graphchi_test_linalg PRIVATE cpp_graphchi_headers)
target_compile_options(cpp_graphchi_test_linalg PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_linalg COMMAND cpp_graphchi_test_linalg)
set_tests_properties(cpp_graphchi_linalg PROPERTIES LABELS "unit")

# Unit test: ChiVertex + HugeDoubleMatrix data types
add_executable(cpp_graphchi_test_data_types test_data_types_main.cpp)
target_link_libraries(cpp_graphchi_test_data_types PRIVATE cpp_graphchi_headers)
target_compile_options(cpp_graphchi_test_data_types PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_data_types COMMAND cpp_graphchi_test_data_types)
set_tests_properties(cpp_graphchi_data_types PROPERTIES LABELS "unit")

# Core library (grows as later tasks add sources).
add_library(cpp_graphchi_core STATIC memory_shard.cpp)
target_link_libraries(cpp_graphchi_core PUBLIC cpp_graphchi_headers ZLIB::ZLIB)
target_compile_options(cpp_graphchi_core PRIVATE ${CPP_GRAPHCHI_WARNINGS})
target_link_libraries(cpp_graphchi PRIVATE cpp_graphchi_core)

add_executable(cpp_graphchi_test_memory_shard test_memory_shard_main.cpp)
target_link_libraries(cpp_graphchi_test_memory_shard PRIVATE cpp_graphchi_core)
target_compile_options(cpp_graphchi_test_memory_shard PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_memory_shard COMMAND cpp_graphchi_test_memory_shard)
set_tests_properties(cpp_graphchi_memory_shard PROPERTIES LABELS "unit")

target_sources(cpp_graphchi_core PRIVATE shard_loader.cpp)
target_sources(cpp_graphchi_core PRIVATE als_matrix_factorization.cpp)

add_executable(cpp_graphchi_test_shard_loader test_shard_loader_main.cpp)
target_link_libraries(cpp_graphchi_test_shard_loader PRIVATE cpp_graphchi_core)
target_compile_options(cpp_graphchi_test_shard_loader PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_shard_loader
         COMMAND cpp_graphchi_test_shard_loader
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_graphchi_shard_loader PROPERTIES
    LABELS "integration" SKIP_RETURN_CODE 77)

target_sources(cpp_graphchi_core PRIVATE graph_chi_engine.cpp)

add_executable(cpp_graphchi_test_engine_als test_engine_als_main.cpp)
target_link_libraries(cpp_graphchi_test_engine_als PRIVATE cpp_graphchi_core)
target_compile_options(cpp_graphchi_test_engine_als PRIVATE ${CPP_GRAPHCHI_WARNINGS})
add_test(NAME cpp_graphchi_engine_als COMMAND cpp_graphchi_test_engine_als)
set_tests_properties(cpp_graphchi_engine_als PROPERTIES LABELS "unit")

add_test(
    NAME    cpp_graphchi_equivalence
    COMMAND pytest -x -q test_cpp_graphchi_equivalence.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_graphchi_equivalence PROPERTIES
    LABELS "slow;equivalence")

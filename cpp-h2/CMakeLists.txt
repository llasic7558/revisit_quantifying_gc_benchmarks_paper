# cpp-h2 — idiomatic C++ port of DaCapo h2's TPC-C workload (SQLite-backed).
# CXX standard / cmake_minimum_required / CXX flags come from the root CMakeLists.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SQLITE3 REQUIRED sqlite3)

set(CPP_H2_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

add_library(cpp_h2_tpcc STATIC Tpcc.cpp)
target_include_directories(cpp_h2_tpcc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_h2_tpcc PRIVATE ${CPP_H2_WARNINGS})

add_executable(cpp_h2_test_tpcc_rng test_tpcc_rng_main.cpp)
target_link_libraries(cpp_h2_test_tpcc_rng PRIVATE cpp_h2_tpcc)
target_compile_options(cpp_h2_test_tpcc_rng PRIVATE ${CPP_H2_WARNINGS})
add_test(NAME cpp_h2_tpcc_rng COMMAND cpp_h2_test_tpcc_rng)

add_library(cpp_h2_sqlite STATIC Sqlite.cpp)
target_include_directories(cpp_h2_sqlite PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${SQLITE3_INCLUDE_DIRS})
target_link_libraries(cpp_h2_sqlite PUBLIC ${SQLITE3_LIBRARIES})
target_compile_options(cpp_h2_sqlite PRIVATE ${CPP_H2_WARNINGS})

add_executable(cpp_h2_test_sqlite test_sqlite_main.cpp)
target_link_libraries(cpp_h2_test_sqlite PRIVATE cpp_h2_sqlite)
target_compile_options(cpp_h2_test_sqlite PRIVATE ${CPP_H2_WARNINGS})
add_test(NAME cpp_h2_sqlite COMMAND cpp_h2_test_sqlite)

add_library(cpp_h2_schema STATIC Schema.cpp)
target_include_directories(cpp_h2_schema PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_h2_schema PUBLIC cpp_h2_sqlite cpp_h2_tpcc)
target_compile_options(cpp_h2_schema PRIVATE ${CPP_H2_WARNINGS})

add_executable(cpp_h2_test_schema test_schema_main.cpp)
target_link_libraries(cpp_h2_test_schema PRIVATE cpp_h2_schema)
target_compile_options(cpp_h2_test_schema PRIVATE ${CPP_H2_WARNINGS})
add_test(NAME cpp_h2_schema COMMAND cpp_h2_test_schema)

add_library(cpp_h2_txn STATIC Transactions.cpp)
target_include_directories(cpp_h2_txn PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_h2_txn PUBLIC cpp_h2_sqlite cpp_h2_tpcc)
target_compile_options(cpp_h2_txn PRIVATE ${CPP_H2_WARNINGS})

add_library(cpp_h2_state_stats STATIC StateStats.cpp)
target_include_directories(cpp_h2_state_stats PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_h2_state_stats PUBLIC cpp_h2_sqlite)
target_compile_options(cpp_h2_state_stats PRIVATE ${CPP_H2_WARNINGS})

add_library(cpp_h2_core STATIC H2.cpp)
target_include_directories(cpp_h2_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cpp_h2_core PUBLIC
    cpp_h2_sqlite cpp_h2_tpcc cpp_h2_schema cpp_h2_txn cpp_h2_state_stats)
target_compile_options(cpp_h2_core PRIVATE ${CPP_H2_WARNINGS})

add_executable(cpp_h2 main.cpp)
target_link_libraries(cpp_h2 PRIVATE cpp_h2_core cpp_common_alloc_track cpp_common_mallinfo_check)
target_compile_options(cpp_h2 PRIVATE ${CPP_H2_WARNINGS})

add_executable(cpp_h2_test_smoke test_smoke_main.cpp)
target_link_libraries(cpp_h2_test_smoke PRIVATE cpp_h2_core)
target_compile_options(cpp_h2_test_smoke PRIVATE ${CPP_H2_WARNINGS})
add_test(NAME cpp_h2_smoke COMMAND cpp_h2_test_smoke)

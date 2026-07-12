find_package(PkgConfig REQUIRED)
pkg_check_modules(SQLITE3 REQUIRED sqlite3)

set(SRCS h2.c h2_sqlite.c btree.c schema.c transactions.c alloc_track.c)
set(LIBS Threads::Threads m ${SQLITE3_LIBRARIES})

add_executable(h2 ${SRCS})
target_include_directories(h2 PRIVATE ${SQLITE3_INCLUDE_DIRS})
target_link_libraries(h2 PRIVATE ${LIBS})

# Tests
add_executable(test_btree_main test_btree_main.c btree.c alloc_track.c)
target_link_libraries(test_btree_main PRIVATE Threads::Threads m)
add_test(NAME h2_btree COMMAND test_btree_main)

add_executable(test_schema_main test_schema_main.c schema.c btree.c alloc_track.c)
target_link_libraries(test_schema_main PRIVATE Threads::Threads m)
add_test(NAME h2_schema COMMAND test_schema_main)

add_executable(test_transactions_main test_transactions_main.c transactions.c schema.c btree.c alloc_track.c)
target_link_libraries(test_transactions_main PRIVATE Threads::Threads m)
add_test(NAME h2_transactions COMMAND test_transactions_main)

add_allocator_variants(h2 SRCS ${SRCS} LIBS ${LIBS})

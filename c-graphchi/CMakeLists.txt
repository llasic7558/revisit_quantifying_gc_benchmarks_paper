set(SRCS graphchi.c mm_loader.c shard.c sharder.c engine.c als.c cholesky.c
         thread_pool.c rng.c alloc_track.c)
set(LIBS Threads::Threads m)

add_executable(graphchi ${SRCS})
target_link_libraries(graphchi PRIVATE ${LIBS})

# Tests — added conditionally so Phase 0 configures cleanly before later
# Phase 1 tasks create the test source files.
function(_add_graphchi_test name)
    set(src "${CMAKE_CURRENT_SOURCE_DIR}/${name}.c")
    if(EXISTS "${src}")
        add_executable(${name} ${name}.c ${ARGN})
        target_link_libraries(${name} PRIVATE ${LIBS})
        add_test(NAME ${name} COMMAND ${name}
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
endfunction()

_add_graphchi_test(test_rng_main         rng.c alloc_track.c)
_add_graphchi_test(test_cholesky_main    cholesky.c alloc_track.c)
_add_graphchi_test(test_mm_loader_main   mm_loader.c alloc_track.c)
_add_graphchi_test(test_sharder_main     mm_loader.c sharder.c shard.c alloc_track.c)
_add_graphchi_test(test_shard_main       shard.c alloc_track.c)
_add_graphchi_test(test_thread_pool_main thread_pool.c alloc_track.c)
_add_graphchi_test(test_als_main         als.c cholesky.c rng.c alloc_track.c)
_add_graphchi_test(test_engine_main
    mm_loader.c shard.c sharder.c engine.c als.c cholesky.c
    thread_pool.c rng.c alloc_track.c)

add_allocator_variants(graphchi SRCS ${SRCS} LIBS ${LIBS})

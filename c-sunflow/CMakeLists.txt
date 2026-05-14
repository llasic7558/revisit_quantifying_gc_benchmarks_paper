set(SRCS sunflow.c math3d.c scene.c bvh.c render.c teapot_data.c alloc_track.c)
set(LIBS Threads::Threads m)

add_executable(sunflow ${SRCS})
target_link_libraries(sunflow PRIVATE ${LIBS})

# Tests
add_executable(test_math3d_main test_math3d_main.c math3d.c alloc_track.c)
target_link_libraries(test_math3d_main PRIVATE Threads::Threads m)
add_test(NAME sunflow_math3d COMMAND test_math3d_main)

add_executable(test_bvh_main test_bvh_main.c bvh.c math3d.c teapot_data.c scene.c alloc_track.c)
target_link_libraries(test_bvh_main PRIVATE Threads::Threads m)
add_test(NAME sunflow_bvh COMMAND test_bvh_main)

add_executable(test_render_main test_render_main.c render.c bvh.c math3d.c teapot_data.c scene.c alloc_track.c)
target_link_libraries(test_render_main PRIVATE ${LIBS})
add_test(NAME sunflow_render COMMAND test_render_main)

add_allocator_variants(sunflow SRCS ${SRCS} LIBS ${LIBS})

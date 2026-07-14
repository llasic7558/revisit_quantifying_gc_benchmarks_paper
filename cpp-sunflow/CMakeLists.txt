set(CPP_SUNFLOW_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

set(SUNFLOW_PHASE1_SRCS
    math/vector3.cpp
    math/point3.cpp
    math/ortho_normal_basis.cpp
    math/math_utils.cpp
    image/xyz_color.cpp
    image/rgb_space.cpp
    image/color.cpp)

set(SUNFLOW_PHASE2_SRCS
    math/point2.cpp
    math/qmc.cpp
    core/ray.cpp
    core/light_sample.cpp
    core/intersection_state.cpp
    core/shading_state.cpp)

set(SUNFLOW_PHASE3_SRCS
    math/matrix4.cpp
    math/bounding_box.cpp)

set(SUNFLOW_MATH_UTILITY_SRCS
    math/solvers.cpp)

set(SUNFLOW_CORE_SRCS
    core/parameter_list.cpp
    core/options.cpp
    core/gi/instant_gi.cpp
    core/shading_state_light_hooks.cpp
    core/light_server.cpp
    core/instance_list.cpp
    core/accel/null_accelerator.cpp
    core/accel/bounding_interval_hierarchy.cpp
    core/accel/kd_tree.cpp
    core/acceleration_structure_factory.cpp
    render_object_map.cpp)

set(SUNFLOW_PRIMITIVE_SRCS
    core/primitive/sphere.cpp
    core/primitive/triangle_mesh.cpp
    core/primitive/triangle_mesh_light.cpp)

set(SUNFLOW_TESSELLATABLE_SRCS
    core/tesselatable/bezier_mesh.cpp
    core/tesselatable/teapot.cpp)

set(SUNFLOW_SHADER_SRCS
    core/shader/diffuse_shader.cpp
    core/shader/glass_shader.cpp
    core/shader/mirror_shader.cpp)

set(SUNFLOW_RENDER_SETUP_SRCS
    core/camera.cpp
    core/camera/pinhole_lens.cpp
    image/bitmap.cpp
    core/display/file_display.cpp
    core/filter/box_filter.cpp
    core/filter/triangle_filter.cpp
    core/filter/filter_factory.cpp
    core/bucket/bucket_order_factory.cpp
    core/bucket/hilbert_bucket_order.cpp)

set(SUNFLOW_RENDERER_SRCS
    core/renderer/image_sample.cpp
    core/renderer/bucket_renderer.cpp)

set(SUNFLOW_BENCHMARK_SCENE_SRCS
    benchmark_scene.cpp
)

set(SUNFLOW_BENCHMARK_VALIDATION_SRCS
    benchmark_validation.cpp)

function(sunflow_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m z)
  target_include_directories(${TARGET} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_options(${TARGET} PRIVATE ${CPP_SUNFLOW_WARNINGS} ${OPT})
  set_target_properties(${TARGET} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endfunction()

# Phase 1 unit tests.
add_executable(cpp_sunflow_test_vector3            test_vector3_main.cpp            ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_vector3 -O0)
add_test(NAME cpp_sunflow_vector3 COMMAND cpp_sunflow_test_vector3
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_point3             test_point3_main.cpp             ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_point3 -O0)
add_test(NAME cpp_sunflow_point3 COMMAND cpp_sunflow_test_point3
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_color              test_color_main.cpp              ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_color -O0)
add_test(NAME cpp_sunflow_color COMMAND cpp_sunflow_test_color
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_rgb_space          test_rgb_space_main.cpp          ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_rgb_space -O0)
add_test(NAME cpp_sunflow_rgb_space COMMAND cpp_sunflow_test_rgb_space
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_ortho_normal_basis test_ortho_normal_basis_main.cpp ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_ortho_normal_basis -O0)
add_test(NAME cpp_sunflow_ortho_normal_basis COMMAND cpp_sunflow_test_ortho_normal_basis
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Phase 2 unit tests.
add_executable(cpp_sunflow_test_point2 test_point2_main.cpp
  ${SUNFLOW_PHASE1_SRCS}
  math/point2.cpp)
sunflow_configure(cpp_sunflow_test_point2 -O0)
add_test(NAME cpp_sunflow_point2 COMMAND cpp_sunflow_test_point2
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_ray test_ray_main.cpp
  ${SUNFLOW_PHASE1_SRCS}
  core/ray.cpp
  math/matrix4.cpp
  math/bounding_box.cpp)
sunflow_configure(cpp_sunflow_test_ray -O0)
add_test(NAME cpp_sunflow_ray COMMAND cpp_sunflow_test_ray
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_intersection_state test_intersection_state_main.cpp
  core/intersection_state.cpp)
sunflow_configure(cpp_sunflow_test_intersection_state -O0)
add_test(NAME cpp_sunflow_intersection_state COMMAND cpp_sunflow_test_intersection_state
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_shading_state test_shading_state_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  core/shading_state_light_hooks.cpp)
sunflow_configure(cpp_sunflow_test_shading_state -O0)
add_test(NAME cpp_sunflow_shading_state COMMAND cpp_sunflow_test_shading_state
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_camera test_camera_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_test_camera -O0)
add_test(NAME cpp_sunflow_camera COMMAND cpp_sunflow_test_camera
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_filter_bucket test_filter_bucket_main.cpp
  core/filter/box_filter.cpp
  core/filter/triangle_filter.cpp
  core/filter/filter_factory.cpp
  core/bucket/bucket_order_factory.cpp
  core/bucket/hilbert_bucket_order.cpp)
sunflow_configure(cpp_sunflow_test_filter_bucket -O0)
add_test(NAME cpp_sunflow_filter_bucket COMMAND cpp_sunflow_test_filter_bucket
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_bucket_renderer test_bucket_renderer_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_RENDERER_SRCS})
sunflow_configure(cpp_sunflow_test_bucket_renderer -O0)
add_test(NAME cpp_sunflow_bucket_renderer COMMAND cpp_sunflow_test_bucket_renderer
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_image_sample test_image_sample_main.cpp
  ${SUNFLOW_PHASE1_SRCS}
  math/point2.cpp
  math/qmc.cpp
  core/ray.cpp
  core/light_sample.cpp
  core/intersection_state.cpp
  core/shading_state.cpp
  math/matrix4.cpp
  math/bounding_box.cpp
  test_shading_state_trace_shadow_stub.cpp
  core/renderer/image_sample.cpp)
sunflow_configure(cpp_sunflow_test_image_sample -O0)
add_test(NAME cpp_sunflow_image_sample COMMAND cpp_sunflow_test_image_sample
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_display test_display_main.cpp
  ${SUNFLOW_PHASE1_SRCS} image/bitmap.cpp core/display/file_display.cpp)
sunflow_configure(cpp_sunflow_test_display -O0)
add_test(NAME cpp_sunflow_display COMMAND cpp_sunflow_test_display
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_scene_render test_scene_render_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_test_scene_render -O0)
add_test(NAME cpp_sunflow_scene_render COMMAND cpp_sunflow_test_scene_render
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_instance_list test_instance_list_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_test_instance_list -O0)
add_test(NAME cpp_sunflow_instance_list COMMAND cpp_sunflow_test_instance_list
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_acceleration test_acceleration_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_test_acceleration -O0)
add_test(NAME cpp_sunflow_acceleration COMMAND cpp_sunflow_test_acceleration
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_sphere test_sphere_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_PRIMITIVE_SRCS})
sunflow_configure(cpp_sunflow_test_sphere -O0)
add_test(NAME cpp_sunflow_sphere COMMAND cpp_sunflow_test_sphere
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_triangle_mesh test_triangle_mesh_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_PRIMITIVE_SRCS})
sunflow_configure(cpp_sunflow_test_triangle_mesh -O0)
add_test(NAME cpp_sunflow_triangle_mesh COMMAND cpp_sunflow_test_triangle_mesh
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_triangle_mesh_light test_triangle_mesh_light_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_PRIMITIVE_SRCS} ${SUNFLOW_SHADER_SRCS})
sunflow_configure(cpp_sunflow_test_triangle_mesh_light -O0)
add_test(NAME cpp_sunflow_triangle_mesh_light COMMAND cpp_sunflow_test_triangle_mesh_light
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_teapot test_teapot_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_PRIMITIVE_SRCS} ${SUNFLOW_TESSELLATABLE_SRCS})
sunflow_configure(cpp_sunflow_test_teapot -O0)
add_test(NAME cpp_sunflow_teapot COMMAND cpp_sunflow_test_teapot
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_light_server test_light_server_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_PRIMITIVE_SRCS} ${SUNFLOW_TESSELLATABLE_SRCS} ${SUNFLOW_SHADER_SRCS}
  ${SUNFLOW_BENCHMARK_SCENE_SRCS})
sunflow_configure(cpp_sunflow_test_light_server -O0)
add_test(NAME cpp_sunflow_light_server COMMAND cpp_sunflow_test_light_server
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_instant_gi test_instant_gi_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_test_instant_gi -O0)
add_test(NAME cpp_sunflow_instant_gi COMMAND cpp_sunflow_test_instant_gi
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_bounding_box test_bounding_box_main.cpp
  ${SUNFLOW_PHASE1_SRCS}
  math/matrix4.cpp
  math/bounding_box.cpp)
sunflow_configure(cpp_sunflow_test_bounding_box -O0)
add_test(NAME cpp_sunflow_bounding_box COMMAND cpp_sunflow_test_bounding_box
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_math_utils test_math_utils_main.cpp
  ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_math_utils -O0)
add_test(NAME cpp_sunflow_math_utils COMMAND cpp_sunflow_test_math_utils
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_solvers test_solvers_main.cpp
  ${SUNFLOW_MATH_UTILITY_SRCS})
sunflow_configure(cpp_sunflow_test_solvers -O0)
add_test(NAME cpp_sunflow_solvers COMMAND cpp_sunflow_test_solvers
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_qmc test_qmc_main.cpp
  math/qmc.cpp)
sunflow_configure(cpp_sunflow_test_qmc -O0)
add_test(NAME cpp_sunflow_qmc COMMAND cpp_sunflow_test_qmc
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_benchmark_validation test_benchmark_validation_main.cpp
  ${SUNFLOW_PHASE1_SRCS} image/bitmap.cpp ${SUNFLOW_BENCHMARK_VALIDATION_SRCS})
sunflow_configure(cpp_sunflow_test_benchmark_validation -O0)
add_test(NAME cpp_sunflow_benchmark_validation COMMAND cpp_sunflow_test_benchmark_validation
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_benchmark_scene test_benchmark_scene_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_PRIMITIVE_SRCS} ${SUNFLOW_TESSELLATABLE_SRCS}
  ${SUNFLOW_SHADER_SRCS} ${SUNFLOW_BENCHMARK_SCENE_SRCS})
sunflow_configure(cpp_sunflow_test_benchmark_scene -O0)
add_test(NAME cpp_sunflow_benchmark_scene COMMAND cpp_sunflow_test_benchmark_scene
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_parameter_list test_parameter_list_main.cpp
  ${SUNFLOW_PHASE1_SRCS}
  math/point2.cpp
  math/matrix4.cpp
  math/bounding_box.cpp
  core/parameter_list.cpp
  core/options.cpp)
sunflow_configure(cpp_sunflow_test_parameter_list -O0)
add_test(NAME cpp_sunflow_parameter_list COMMAND cpp_sunflow_test_parameter_list
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_render_object_map test_render_object_map_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_CORE_SRCS} ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_test_render_object_map -O0)
add_test(NAME cpp_sunflow_render_object_map COMMAND cpp_sunflow_test_render_object_map
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

foreach(t cpp_sunflow_vector3 cpp_sunflow_point3 cpp_sunflow_color cpp_sunflow_rgb_space
          cpp_sunflow_ortho_normal_basis
          cpp_sunflow_point2 cpp_sunflow_ray cpp_sunflow_intersection_state
          cpp_sunflow_shading_state cpp_sunflow_camera cpp_sunflow_filter_bucket
          cpp_sunflow_bucket_renderer cpp_sunflow_image_sample
          cpp_sunflow_display cpp_sunflow_scene_render cpp_sunflow_instance_list
          cpp_sunflow_acceleration cpp_sunflow_sphere cpp_sunflow_triangle_mesh
          cpp_sunflow_triangle_mesh_light cpp_sunflow_teapot cpp_sunflow_light_server
          cpp_sunflow_instant_gi
          cpp_sunflow_bounding_box
          cpp_sunflow_math_utils cpp_sunflow_solvers cpp_sunflow_qmc
          cpp_sunflow_benchmark_validation cpp_sunflow_benchmark_scene
          cpp_sunflow_parameter_list cpp_sunflow_render_object_map)
  set_tests_properties(${t} PROPERTIES LABELS "unit")
endforeach()

# Synthetic per-bounce-allocation harness. This is not the benchmark driver.
add_executable(cpp_sunflow_alloc_probe synthetic_alloc_probe_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS})
sunflow_configure(cpp_sunflow_alloc_probe -O2)

add_executable(cpp_sunflow_pixel_probe pixel_probe_main.cpp
  ${SUNFLOW_BENCHMARK_SCENE_SRCS}
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_PRIMITIVE_SRCS}
  ${SUNFLOW_TESSELLATABLE_SRCS} ${SUNFLOW_SHADER_SRCS}
  ${SUNFLOW_RENDER_SETUP_SRCS})
sunflow_configure(cpp_sunflow_pixel_probe -O2)

add_executable(cpp_sunflow_sample_probe sample_probe_main.cpp
  ${SUNFLOW_BENCHMARK_SCENE_SRCS}
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_PRIMITIVE_SRCS}
  ${SUNFLOW_TESSELLATABLE_SRCS} ${SUNFLOW_SHADER_SRCS}
  ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_RENDERER_SRCS})
sunflow_configure(cpp_sunflow_sample_probe -O2)

# Real DaCapo Sunflow benchmark driver. The renderer is ported behind this
# entrypoint; do not use the allocation probe as the perf-harness benchmark.
add_executable(cpp_sunflow cpp_sunflow_main.cpp
  ${SUNFLOW_BENCHMARK_VALIDATION_SRCS} ${SUNFLOW_BENCHMARK_SCENE_SRCS}
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS}
  ${SUNFLOW_MATH_UTILITY_SRCS} ${SUNFLOW_CORE_SRCS} ${SUNFLOW_PRIMITIVE_SRCS}
  ${SUNFLOW_TESSELLATABLE_SRCS} ${SUNFLOW_SHADER_SRCS}
  ${SUNFLOW_RENDER_SETUP_SRCS}
  ${SUNFLOW_RENDERER_SRCS})
sunflow_configure(cpp_sunflow -O2)
add_test(NAME cpp_sunflow_small_render_gate
  COMMAND cpp_sunflow -s small -t 1 --output scratch/ctest-small.png
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cpp_sunflow_small_render_gate PROPERTIES
  LABELS "integration")

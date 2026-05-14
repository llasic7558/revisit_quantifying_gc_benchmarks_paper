set(CPP_SUNFLOW_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

set(SUNFLOW_PHASE1_SRCS
    math/vector3.cpp
    math/point3.cpp
    math/ortho_normal_basis.cpp
    image/color.cpp)

set(SUNFLOW_PHASE2_SRCS
    math/point2.cpp
    core/ray.cpp
    core/intersection_state.cpp
    core/shading_state.cpp)

set(SUNFLOW_PHASE3_SRCS
    math/matrix4.cpp)

function(sunflow_configure TARGET OPT)
  target_link_libraries(${TARGET} PRIVATE
    cpp_common_alloc_track cpp_common_mallinfo_check m)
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

add_executable(cpp_sunflow_test_ortho_normal_basis test_ortho_normal_basis_main.cpp ${SUNFLOW_PHASE1_SRCS})
sunflow_configure(cpp_sunflow_test_ortho_normal_basis -O0)
add_test(NAME cpp_sunflow_ortho_normal_basis COMMAND cpp_sunflow_test_ortho_normal_basis
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

# Phase 2 unit tests.
add_executable(cpp_sunflow_test_point2 test_point2_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS})
sunflow_configure(cpp_sunflow_test_point2 -O0)
add_test(NAME cpp_sunflow_point2 COMMAND cpp_sunflow_test_point2
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_ray test_ray_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS})
sunflow_configure(cpp_sunflow_test_ray -O0)
add_test(NAME cpp_sunflow_ray COMMAND cpp_sunflow_test_ray
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_intersection_state test_intersection_state_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS})
sunflow_configure(cpp_sunflow_test_intersection_state -O0)
add_test(NAME cpp_sunflow_intersection_state COMMAND cpp_sunflow_test_intersection_state
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(cpp_sunflow_test_shading_state test_shading_state_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS})
sunflow_configure(cpp_sunflow_test_shading_state -O0)
add_test(NAME cpp_sunflow_shading_state COMMAND cpp_sunflow_test_shading_state
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

foreach(t cpp_sunflow_vector3 cpp_sunflow_point3 cpp_sunflow_color cpp_sunflow_ortho_normal_basis
          cpp_sunflow_point2 cpp_sunflow_ray cpp_sunflow_intersection_state
          cpp_sunflow_shading_state)
  set_tests_properties(${t} PROPERTIES LABELS "unit")
endforeach()

# Synthetic per-bounce-allocation harness — the actual benchmark driver.
add_executable(cpp_sunflow cpp_sunflow_main.cpp
  ${SUNFLOW_PHASE1_SRCS} ${SUNFLOW_PHASE2_SRCS} ${SUNFLOW_PHASE3_SRCS})
sunflow_configure(cpp_sunflow -O2)

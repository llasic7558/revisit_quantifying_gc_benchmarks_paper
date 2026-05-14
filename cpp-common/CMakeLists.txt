# Shared C++17 warning flags for targets defined inside cpp-common/.
# Each cpp-<bench> port defines its own warnings variable (e.g.
# CPP_BIOJAVA_WARNINGS) — this one is only used here.
set(CPP_COMMON_WARNINGS
    -Wall -Wextra -Wpedantic
    -Wnon-virtual-dtor -Wold-style-cast -Woverloaded-virtual)

# T1 — global operator new / delete interposer + bucket histogram.
add_library(cpp_common_alloc_track STATIC alloc_track.cpp)
target_include_directories(cpp_common_alloc_track PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_alloc_track PRIVATE ${CPP_COMMON_WARNINGS})

add_executable(cpp_common_test_alloc_track test_alloc_track_main.cpp)
target_link_libraries(cpp_common_test_alloc_track PRIVATE cpp_common_alloc_track)
target_compile_options(cpp_common_test_alloc_track PRIVATE ${CPP_COMMON_WARNINGS})
add_test(NAME cpp_common_alloc_track COMMAND cpp_common_test_alloc_track)
set_tests_properties(cpp_common_alloc_track PROPERTIES LABELS "unit")

# T3 — mallinfo2 reader + T1/T3 agreement printer (depends on T1's alloc_bytes).
add_library(cpp_common_mallinfo_check STATIC mallinfo_check.cpp)
target_include_directories(cpp_common_mallinfo_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_mallinfo_check PRIVATE ${CPP_COMMON_WARNINGS})
target_link_libraries(cpp_common_mallinfo_check PUBLIC cpp_common_alloc_track)

add_executable(cpp_common_test_mallinfo_check test_mallinfo_check_main.cpp)
target_link_libraries(cpp_common_test_mallinfo_check PRIVATE cpp_common_mallinfo_check)
target_compile_options(cpp_common_test_mallinfo_check PRIVATE ${CPP_COMMON_WARNINGS})
add_test(NAME cpp_common_mallinfo_check COMMAND cpp_common_test_mallinfo_check)
set_tests_properties(cpp_common_mallinfo_check PROPERTIES LABELS "unit")

# bench_driver is header-only, so there is no library target. The header
# is accessible via cpp_common_alloc_track's PUBLIC include dir (same
# directory), so any consumer that links either cpp_common_* library gets
# the header path for free.

add_executable(cpp_common_test_bench_driver test_bench_driver_main.cpp)
target_include_directories(cpp_common_test_bench_driver PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(cpp_common_test_bench_driver PRIVATE ${CPP_COMMON_WARNINGS})
add_test(NAME cpp_common_bench_driver COMMAND cpp_common_test_bench_driver)
set_tests_properties(cpp_common_bench_driver PROPERTIES LABELS "unit")

# cpp-common/lucene — filled in during cpp-lusearch Phase 1. Guarded so
# the tree builds even if the lucene/ subdir is absent.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/lucene/CMakeLists.txt")
  add_subdirectory(lucene)
endif()

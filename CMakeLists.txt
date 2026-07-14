cmake_minimum_required(VERSION 3.16)
project(dacapo-c-benchmarks LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_compile_options(-Wall -Wextra -Wpedantic)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

find_package(Threads REQUIRED)

# Optional: ICU4C (needed by c-luindex, c-lusearch)
# Homebrew keg-only ICU needs a hint
if(APPLE AND NOT ICU_ROOT)
  execute_process(COMMAND brew --prefix icu4c
                  OUTPUT_VARIABLE _brew_icu OUTPUT_STRIP_TRAILING_WHITESPACE
                  ERROR_QUIET RESULT_VARIABLE _brew_rc)
  if(_brew_rc EQUAL 0 AND _brew_icu)
    set(ICU_ROOT "${_brew_icu}" CACHE PATH "ICU root from Homebrew")
  endif()
endif()
find_package(ICU COMPONENTS uc i18n data QUIET)

# Optional allocators
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(TCMALLOC IMPORTED_TARGET libtcmalloc_minimal)
  pkg_check_modules(MIMALLOC IMPORTED_TARGET mimalloc)
  pkg_check_modules(JEMALLOC IMPORTED_TARGET jemalloc)
endif()

include(cmake/AllocatorVariants.cmake)

enable_testing()

# Subdirectories are guarded so the tree can be built even when a benchmark
# source tree is absent (e.g. user has removed an out-of-scope benchmark locally).
foreach(_bench c-luindex c-lusearch c-sunflow c-xalan c-h2 c-fop c-pmd
               c-zxing c-avrora c-biojava c-graphchi cpp-common cpp-biojava
               cpp-lusearch cpp-luindex cpp-sunflow cpp-graphchi cpp-xalan
               cpp-h2 cpp-zxing)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_bench}/CMakeLists.txt")
    add_subdirectory(${_bench})
  endif()
endforeach()

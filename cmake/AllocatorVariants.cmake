function(add_allocator_variants TARGET)
  cmake_parse_arguments(AV "" "" "SRCS;LIBS" ${ARGN})

  if(TCMALLOC_FOUND)
    add_executable(${TARGET}_tcmalloc ${AV_SRCS})
    target_link_libraries(${TARGET}_tcmalloc PRIVATE ${AV_LIBS} PkgConfig::TCMALLOC)
  endif()

  if(MIMALLOC_FOUND)
    add_executable(${TARGET}_mimalloc ${AV_SRCS})
    target_link_libraries(${TARGET}_mimalloc PRIVATE ${AV_LIBS} PkgConfig::MIMALLOC)
  endif()

  if(JEMALLOC_FOUND)
    add_executable(${TARGET}_jemalloc ${AV_SRCS})
    target_link_libraries(${TARGET}_jemalloc PRIVATE ${AV_LIBS} PkgConfig::JEMALLOC)
  endif()
endfunction()

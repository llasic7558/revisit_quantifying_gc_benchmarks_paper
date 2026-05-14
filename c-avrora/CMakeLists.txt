set(SRCS avrora.c alloc_track.c elf_loader.c avr_isa.c atmega128.c avr_interp.c tracer.c)
set(LIBS m Threads::Threads)
set(EXTRA_FLAGS -g -Wshadow -Wstrict-prototypes)

add_executable(avrora ${SRCS})
target_link_libraries(avrora PRIVATE ${LIBS})
target_compile_options(avrora PRIVATE ${EXTRA_FLAGS})

# Tests (WORKING_DIRECTORY needed for ELF/data file access)
add_executable(test_elf_loader_main test_elf_loader_main.c elf_loader.c alloc_track.c)
target_link_libraries(test_elf_loader_main PRIVATE m Threads::Threads)
target_compile_options(test_elf_loader_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME avrora_elf_loader COMMAND test_elf_loader_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_avr_isa_main test_avr_isa_main.c avr_isa.c alloc_track.c)
target_link_libraries(test_avr_isa_main PRIVATE m Threads::Threads)
target_compile_options(test_avr_isa_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME avrora_avr_isa COMMAND test_avr_isa_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_avr_interp_main test_avr_interp_main.c avr_interp.c avr_isa.c
               atmega128.c elf_loader.c alloc_track.c)
target_link_libraries(test_avr_interp_main PRIVATE m Threads::Threads)
target_compile_options(test_avr_interp_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME avrora_avr_interp COMMAND test_avr_interp_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_tracer_main test_tracer_main.c tracer.c avr_interp.c avr_isa.c
               atmega128.c elf_loader.c alloc_track.c)
target_link_libraries(test_tracer_main PRIVATE m Threads::Threads)
target_compile_options(test_tracer_main PRIVATE ${EXTRA_FLAGS})
add_test(NAME avrora_tracer COMMAND test_tracer_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

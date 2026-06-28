set(SRCS zxing.c image_loader.c binarizer.c bit_matrix.c reed_solomon.c
         detector_1d.c multi_format_reader.c
         multi/multi_barcode_reader.c multi/multi_qrcode_reader.c
         decode_upc_ean.c decode_code128.c decode_code39.c decode_code93.c
         decode_codabar.c decode_itf.c decode_rss.c
         decode_qr.c decode_datamatrix.c decode_aztec.c
         aztec/aztec_detector.c aztec/aztec_decoder.c
         decode_pdf417.c decode_maxicode.c
         maxicode/maxicode_reader.c maxicode/maxicode_decoder.c
         alloc_track.c)
set(LIBS Threads::Threads m)

add_executable(zxing ${SRCS})
target_link_libraries(zxing PRIVATE ${LIBS})

# Tests (WORKING_DIRECTORY needed for data file access)
add_executable(test_bit_matrix_main test_bit_matrix_main.c bit_matrix.c alloc_track.c)
target_link_libraries(test_bit_matrix_main PRIVATE Threads::Threads m)
add_test(NAME zxing_bit_matrix COMMAND test_bit_matrix_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_image_loader_main test_image_loader_main.c image_loader.c alloc_track.c)
target_link_libraries(test_image_loader_main PRIVATE Threads::Threads m)
add_test(NAME zxing_image_loader COMMAND test_image_loader_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_binarizer_main test_binarizer_main.c binarizer.c bit_matrix.c
               image_loader.c alloc_track.c)
target_link_libraries(test_binarizer_main PRIVATE Threads::Threads m)
add_test(NAME zxing_binarizer COMMAND test_binarizer_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_reed_solomon_main test_reed_solomon_main.c reed_solomon.c alloc_track.c)
target_link_libraries(test_reed_solomon_main PRIVATE Threads::Threads m)
add_test(NAME zxing_reed_solomon COMMAND test_reed_solomon_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

set(DECODE_1D_SRCS detector_1d.c decode_upc_ean.c decode_code128.c decode_code39.c
                   decode_code93.c decode_codabar.c decode_itf.c decode_rss.c
                   bit_matrix.c binarizer.c image_loader.c reed_solomon.c alloc_track.c)

add_executable(test_1d_decode_main test_1d_decode_main.c ${DECODE_1D_SRCS})
target_link_libraries(test_1d_decode_main PRIVATE Threads::Threads m)
add_test(NAME zxing_1d_decode COMMAND test_1d_decode_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_2d_decode_main test_2d_decode_main.c
               decode_qr.c decode_datamatrix.c decode_aztec.c
               aztec/aztec_detector.c aztec/aztec_decoder.c
               decode_pdf417.c decode_maxicode.c
               maxicode/maxicode_reader.c maxicode/maxicode_decoder.c
               ${DECODE_1D_SRCS})
target_link_libraries(test_2d_decode_main PRIVATE Threads::Threads m)
add_test(NAME zxing_2d_decode COMMAND test_2d_decode_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(test_multi_main test_multi_main.c
               multi_format_reader.c
               multi/multi_barcode_reader.c multi/multi_qrcode_reader.c
               decode_qr.c decode_datamatrix.c decode_aztec.c
               aztec/aztec_detector.c aztec/aztec_decoder.c
               decode_pdf417.c decode_maxicode.c
               maxicode/maxicode_reader.c maxicode/maxicode_decoder.c
               ${DECODE_1D_SRCS})
target_link_libraries(test_multi_main PRIVATE Threads::Threads m)
add_test(NAME zxing_multi COMMAND test_multi_main
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

add_allocator_variants(zxing SRCS ${SRCS} LIBS ${LIBS})

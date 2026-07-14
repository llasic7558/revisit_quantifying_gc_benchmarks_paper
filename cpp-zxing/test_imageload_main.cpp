#include "ImageLoad.hpp"
#include <cstdio>

int main() {
    // White stays white.
    if (cpp_zxing::rgba_to_luma(255, 255, 255, 255) != 255) { std::puts("FAIL white"); return 1; }
    // Black stays black.
    if (cpp_zxing::rgba_to_luma(0, 0, 0, 255) != 0) { std::puts("FAIL black"); return 1; }
    // Transparent -> white regardless of RGB.
    if (cpp_zxing::rgba_to_luma(0, 0, 0, 0) != 255) { std::puts("FAIL transparent"); return 1; }
    // Rounded ITU-601: (77*R + 150*G + 29*B + 128) >> 8 for (128,64,32):
    // 77*128 + 150*64 + 29*32 + 128 = 9856 + 9600 + 928 + 128 = 20512; >>8 = 80.
    if (cpp_zxing::rgba_to_luma(128, 64, 32, 255) != 80) {
        std::printf("FAIL itu: got %u\n", cpp_zxing::rgba_to_luma(128, 64, 32, 255));
        return 1;
    }
    std::puts("imageload OK");
    return 0;
}

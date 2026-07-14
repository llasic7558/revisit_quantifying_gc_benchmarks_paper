#include "ImageLoad.hpp"
#include <cstdio>

int main() {
    // White stays white.
    if (cpp_zxing::rgba_to_luma(255, 255, 255, 255) != 255) { std::puts("FAIL white"); return 1; }
    // Black stays black.
    if (cpp_zxing::rgba_to_luma(0, 0, 0, 255) != 0) { std::puts("FAIL black"); return 1; }
    // Transparent -> white regardless of RGB.
    if (cpp_zxing::rgba_to_luma(0, 0, 0, 0) != 255) { std::puts("FAIL transparent"); return 1; }
    // Rounded ITU-601: (128*19595 + 64*38470 + 32*7471 + 32768) >> 16 for (128,64,32):
    // 2508160 + 2462080 + 239072 + 32768 = 5242080; >>16 = 79.
    if (cpp_zxing::rgba_to_luma(128, 64, 32, 255) != 79) {
        std::printf("FAIL itu: got %u\n", cpp_zxing::rgba_to_luma(128, 64, 32, 255));
        return 1;
    }
    std::puts("imageload OK");
    return 0;
}

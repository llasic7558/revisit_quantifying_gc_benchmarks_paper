#include "ImageLoad.hpp"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

namespace cpp_zxing {

uint8_t rgba_to_luma(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) return 255;  // transparent -> white
    int y = (77 * r + 150 * g + 29 * b + 128) >> 8;  // rounded ITU-601
    return static_cast<uint8_t>(y);
}

LoadedImage load_image(const std::string& path) {
    int w = 0, h = 0, comp = 0;
    // Force RGBA so alpha is always available for the transparent->white rule.
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!px) return LoadedImage{};

    std::vector<uint8_t> lum(static_cast<size_t>(w) * h);
    for (int i = 0; i < w * h; ++i) {
        const unsigned char* p = px + static_cast<size_t>(i) * 4;
        lum[i] = rgba_to_luma(p[0], p[1], p[2], p[3]);
    }
    stbi_image_free(px);
    return LoadedImage{std::move(lum), w, h};
}

}  // namespace cpp_zxing

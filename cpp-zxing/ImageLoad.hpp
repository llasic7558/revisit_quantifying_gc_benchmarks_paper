#ifndef CPP_ZXING_IMAGELOAD_HPP
#define CPP_ZXING_IMAGELOAD_HPP
#include "ReadBarcode.h"   // ZXing::ImageView, ImageFormat
#include <cstdint>
#include <string>
#include <vector>

namespace cpp_zxing {

// Rounded ITU-601 luma (round(coef*65536) fixed-point, >255 clamped);
// transparent (a==0) maps to white, mirroring Java BufferedImageLuminanceSource
// and c-zxing/image_loader.c:33.
uint8_t rgba_to_luma(uint8_t r, uint8_t g, uint8_t b, uint8_t a);

// RAII owner of a decoded grayscale (Lum) plane.
class LoadedImage {
public:
    LoadedImage() = default;
    LoadedImage(std::vector<uint8_t> lum, int w, int h)
        : lum_(std::move(lum)), w_(w), h_(h) {}
    bool ok() const { return w_ > 0 && h_ > 0; }
    ZXing::ImageView view() const {
        return ZXing::ImageView(lum_.data(), w_, h_, ZXing::ImageFormat::Lum);
    }
private:
    std::vector<uint8_t> lum_;
    int w_ = 0, h_ = 0;
};

// Loads any stb-supported image and converts to a Lum plane. On failure,
// returns a LoadedImage with ok()==false.
LoadedImage load_image(const std::string& path);

}  // namespace cpp_zxing
#endif

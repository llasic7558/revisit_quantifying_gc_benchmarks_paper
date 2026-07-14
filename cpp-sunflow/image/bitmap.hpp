#ifndef CPP_SUNFLOW_IMAGE_BITMAP_HPP
#define CPP_SUNFLOW_IMAGE_BITMAP_HPP

#include "color.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace org { namespace sunflow { namespace image {

class Bitmap {
public:
    Bitmap(int width, int height, bool isHDR);

    void setPixel(int x, int y, const Color& c);
    Color getPixel(int x, int y) const;

    int getWidth() const;
    int getHeight() const;
    bool isHDR() const;

    const std::vector<std::uint32_t>& pixels() const;
    std::vector<std::uint32_t> argbPixels() const;

    bool save(const std::string& filename) const;

private:
    int width_;
    int height_;
    bool isHDR_;
    std::vector<std::uint32_t> pixels_;

    bool saveHDR(const std::string& filename) const;
    bool savePNG(const std::string& filename) const;
    bool saveTGA(const std::string& filename) const;
};

}}}  // namespace org::sunflow::image

#endif

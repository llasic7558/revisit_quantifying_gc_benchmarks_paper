#ifndef CPP_SUNFLOW_CORE_DISPLAY_HPP
#define CPP_SUNFLOW_CORE_DISPLAY_HPP

#include "../image/color.hpp"

#include <vector>

namespace org { namespace sunflow { namespace core {

class Display {
public:
    virtual ~Display() = default;

    virtual void imageBegin(int width, int height, int bucketSize) = 0;
    virtual void imagePrepare(int x, int y, int width, int height, int id) = 0;
    virtual void imageUpdate(int x, int y, int width, int height,
                             const std::vector<image::Color>& data,
                             const std::vector<float>& alpha) = 0;
    virtual void imageFill(int x, int y, int width, int height,
                           const image::Color& c,
                           float alpha) = 0;
    virtual void imageEnd() = 0;
};

}}}  // namespace org::sunflow::core

#endif

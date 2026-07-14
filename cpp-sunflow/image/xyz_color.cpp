#include "xyz_color.hpp"

#include <cstdio>

namespace org { namespace sunflow { namespace image {

XYZColor::XYZColor() : X_(0.0f), Y_(0.0f), Z_(0.0f) {}

XYZColor::XYZColor(float X, float Y, float Z) : X_(X), Y_(Y), Z_(Z) {}

XYZColor& XYZColor::mul(float s) {
    X_ *= s;
    Y_ *= s;
    Z_ *= s;
    return *this;
}

void XYZColor::normalize() {
    float XYZ = X_ + Y_ + Z_;
    if (XYZ < 1.0e-6f) {
        return;
    }
    float s = 1.0f / XYZ;
    X_ *= s;
    Y_ *= s;
    Z_ *= s;
}

std::string XYZColor::toString() const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "(%.3f, %.3f, %.3f)", X_, Y_, Z_);
    return std::string(buf);
}

}}}  // namespace org::sunflow::image

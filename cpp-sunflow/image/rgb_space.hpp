#ifndef CPP_SUNFLOW_IMAGE_RGB_SPACE_HPP
#define CPP_SUNFLOW_IMAGE_RGB_SPACE_HPP

#include "xyz_color.hpp"

#include <array>
#include <string>

namespace org { namespace sunflow { namespace image {

class Color;

class RGBSpace {
public:
    RGBSpace(float xRed, float yRed,
             float xGreen, float yGreen,
             float xBlue, float yBlue,
             float xWhite, float yWhite,
             float gamma, float breakPoint);

    Color convertXYZtoRGB(const XYZColor& c) const;
    Color convertXYZtoRGB(float X, float Y, float Z) const;
    XYZColor convertRGBtoXYZ(const Color& c) const;
    bool insideGamut(float r, float g, float b) const;
    float gammaCorrect(float v) const;
    float ungammaCorrect(float vp) const;
    int rgbToNonLinear(int rgb) const;
    int rgbToLinear(int rgb) const;
    std::string toString() const;

    static const RGBSpace ADOBE;
    static const RGBSpace APPLE;
    static const RGBSpace NTSC;
    static const RGBSpace HDTV;
    static const RGBSpace SRGB;
    static const RGBSpace CIE;
    static const RGBSpace EBU;
    static const RGBSpace SMPTE_C;
    static const RGBSpace SMPTE_240M;
    static const RGBSpace WIDE_GAMUT;

private:
    float gamma_;
    float breakPoint_;
    float slope_;
    float slopeMatch_;
    float segmentOffset_;
    float xr_, yr_, zr_, xg_, yg_, zg_, xb_, yb_, zb_;
    float xw_, yw_, zw_;
    float rx_, ry_, rz_, gx_, gy_, gz_, bx_, by_, bz_;
    float rw_, gw_, bw_;
    std::array<int, 256> gammaCurve_;
    std::array<int, 256> invGammaCurve_;
};

}}}  // namespace org::sunflow::image

#endif

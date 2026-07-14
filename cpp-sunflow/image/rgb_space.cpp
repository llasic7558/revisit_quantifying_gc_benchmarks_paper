#include "rgb_space.hpp"

#include "color.hpp"
#include "../math/math_utils.hpp"

#include <cmath>
#include <cstdio>

namespace org { namespace sunflow { namespace image {

RGBSpace::RGBSpace(float xRed, float yRed,
                   float xGreen, float yGreen,
                   float xBlue, float yBlue,
                   float xWhite, float yWhite,
                   float gamma, float breakPoint)
    : gamma_(gamma), breakPoint_(breakPoint),
      slope_(0.0f), slopeMatch_(0.0f), segmentOffset_(0.0f),
      xr_(0.0f), yr_(0.0f), zr_(0.0f),
      xg_(0.0f), yg_(0.0f), zg_(0.0f),
      xb_(0.0f), yb_(0.0f), zb_(0.0f),
      xw_(0.0f), yw_(0.0f), zw_(0.0f),
      rx_(0.0f), ry_(0.0f), rz_(0.0f),
      gx_(0.0f), gy_(0.0f), gz_(0.0f),
      bx_(0.0f), by_(0.0f), bz_(0.0f),
      rw_(0.0f), gw_(0.0f), bw_(0.0f),
      gammaCurve_{}, invGammaCurve_{} {
    if (breakPoint_ > 0.0f) {
        slope_ = 1.0f / (gamma_ / std::pow(breakPoint_, 1.0f / gamma_ - 1.0f) -
                         gamma_ * breakPoint_ + breakPoint_);
        slopeMatch_ = gamma_ * slope_ / std::pow(breakPoint_, 1.0f / gamma_ - 1.0f);
        segmentOffset_ = slopeMatch_ * std::pow(breakPoint_, 1.0f / gamma_) -
                         slope_ * breakPoint_;
    } else {
        slope_ = 1.0f;
        slopeMatch_ = 1.0f;
        segmentOffset_ = 0.0f;
    }

    for (int i = 0; i < 256; ++i) {
        float c = i / 255.0f;
        gammaCurve_[static_cast<std::size_t>(i)] =
            math::MathUtils::clamp(static_cast<int>(gammaCorrect(c) * 255.0f + 0.5f), 0, 255);
        invGammaCurve_[static_cast<std::size_t>(i)] =
            math::MathUtils::clamp(static_cast<int>(ungammaCorrect(c) * 255.0f + 0.5f), 0, 255);
    }

    float xr = xRed;
    float yr = yRed;
    float zr = 1.0f - (xr + yr);
    float xg = xGreen;
    float yg = yGreen;
    float zg = 1.0f - (xg + yg);
    float xb = xBlue;
    float yb = yBlue;
    float zb = 1.0f - (xb + yb);

    xw_ = xWhite;
    yw_ = yWhite;
    zw_ = 1.0f - (xw_ + yw_);

    float rx = (yg * zb) - (yb * zg);
    float ry = (xb * zg) - (xg * zb);
    float rz = (xg * yb) - (xb * yg);
    float gx = (yb * zr) - (yr * zb);
    float gy = (xr * zb) - (xb * zr);
    float gz = (xb * yr) - (xr * yb);
    float bx = (yr * zg) - (yg * zr);
    float by = (xg * zr) - (xr * zg);
    float bz = (xr * yg) - (xg * yr);

    rw_ = ((rx * xw_) + (ry * yw_) + (rz * zw_)) / yw_;
    gw_ = ((gx * xw_) + (gy * yw_) + (gz * zw_)) / yw_;
    bw_ = ((bx * xw_) + (by * yw_) + (bz * zw_)) / yw_;

    rx_ = rx / rw_;
    ry_ = ry / rw_;
    rz_ = rz / rw_;
    gx_ = gx / gw_;
    gy_ = gy / gw_;
    gz_ = gz / gw_;
    bx_ = bx / bw_;
    by_ = by / bw_;
    bz_ = bz / bw_;

    float s = 1.0f / (rx_ * (gy_ * bz_ - by_ * gz_) -
                      ry_ * (gx_ * bz_ - bx_ * gz_) +
                      rz_ * (gx_ * by_ - bx_ * gy_));
    xr_ = s * (gy_ * bz_ - gz_ * by_);
    xg_ = s * (rz_ * by_ - ry_ * bz_);
    xb_ = s * (ry_ * gz_ - rz_ * gy_);

    yr_ = s * (gz_ * bx_ - gx_ * bz_);
    yg_ = s * (rx_ * bz_ - rz_ * bx_);
    yb_ = s * (rz_ * gx_ - rx_ * gz_);

    zr_ = s * (gx_ * by_ - gy_ * bx_);
    zg_ = s * (ry_ * bx_ - rx_ * by_);
    zb_ = s * (rx_ * gy_ - ry_ * gx_);
}

Color RGBSpace::convertXYZtoRGB(const XYZColor& c) const {
    return convertXYZtoRGB(c.getX(), c.getY(), c.getZ());
}

Color RGBSpace::convertXYZtoRGB(float X, float Y, float Z) const {
    float r = (rx_ * X) + (ry_ * Y) + (rz_ * Z);
    float g = (gx_ * X) + (gy_ * Y) + (gz_ * Z);
    float b = (bx_ * X) + (by_ * Y) + (bz_ * Z);
    return Color(r, g, b);
}

XYZColor RGBSpace::convertRGBtoXYZ(const Color& c) const {
    auto rgb = c.getRGB();
    float X = (xr_ * rgb[0]) + (xg_ * rgb[1]) + (xb_ * rgb[2]);
    float Y = (yr_ * rgb[0]) + (yg_ * rgb[1]) + (yb_ * rgb[2]);
    float Z = (zr_ * rgb[0]) + (zg_ * rgb[1]) + (zb_ * rgb[2]);
    return XYZColor(X, Y, Z);
}

bool RGBSpace::insideGamut(float r, float g, float b) const {
    return r >= 0.0f && g >= 0.0f && b >= 0.0f;
}

float RGBSpace::gammaCorrect(float v) const {
    if (v <= 0.0f) {
        return 0.0f;
    }
    if (v >= 1.0f) {
        return 1.0f;
    }
    if (v <= breakPoint_) {
        return slope_ * v;
    }
    return slopeMatch_ * std::pow(v, 1.0f / gamma_) - segmentOffset_;
}

float RGBSpace::ungammaCorrect(float vp) const {
    if (vp <= 0.0f) {
        return 0.0f;
    }
    if (vp >= 1.0f) {
        return 1.0f;
    }
    if (vp <= breakPoint_ * slope_) {
        return vp / slope_;
    }
    return std::pow((vp + segmentOffset_) / slopeMatch_, gamma_);
}

int RGBSpace::rgbToNonLinear(int rgb) const {
    int rp = gammaCurve_[static_cast<std::size_t>((rgb >> 16) & 0xFF)];
    int gp = gammaCurve_[static_cast<std::size_t>((rgb >> 8) & 0xFF)];
    int bp = gammaCurve_[static_cast<std::size_t>(rgb & 0xFF)];
    return (rp << 16) | (gp << 8) | bp;
}

int RGBSpace::rgbToLinear(int rgb) const {
    int rp = invGammaCurve_[static_cast<std::size_t>((rgb >> 16) & 0xFF)];
    int gp = invGammaCurve_[static_cast<std::size_t>((rgb >> 8) & 0xFF)];
    int bp = invGammaCurve_[static_cast<std::size_t>(rgb & 0xFF)];
    return (rp << 16) | (gp << 8) | bp;
}

std::string RGBSpace::toString() const {
    char buf[1024];
    std::snprintf(buf, sizeof(buf),
                  "Gamma function parameters:\n"
                  "  * Gamma:          %7.4f\n"
                  "  * Breakpoint:     %7.4f\n"
                  "  * Slope:          %7.4f\n"
                  "  * Slope Match:    %7.4f\n"
                  "  * Segment Offset: %7.4f\n"
                  "XYZ -> RGB Matrix:\n"
                  "| %7.4f %7.4f %7.4f|\n"
                  "| %7.4f %7.4f %7.4f|\n"
                  "| %7.4f %7.4f %7.4f|\n"
                  "RGB -> XYZ Matrix:\n"
                  "| %7.4f %7.4f %7.4f|\n"
                  "| %7.4f %7.4f %7.4f|\n"
                  "| %7.4f %7.4f %7.4f|\n",
                  gamma_, breakPoint_, slope_, slopeMatch_, segmentOffset_,
                  rx_, ry_, rz_, gx_, gy_, gz_, bx_, by_, bz_,
                  xr_, xg_, xb_, yr_, yg_, yb_, zr_, zg_, zb_);
    return std::string(buf);
}

const RGBSpace RGBSpace::ADOBE =
    RGBSpace(0.6400f, 0.3300f, 0.2100f, 0.7100f, 0.1500f, 0.0600f, 0.31271f, 0.32902f, 2.2f, 0.0f);
const RGBSpace RGBSpace::APPLE =
    RGBSpace(0.6250f, 0.3400f, 0.2800f, 0.5950f, 0.1550f, 0.0700f, 0.31271f, 0.32902f, 1.8f, 0.0f);
const RGBSpace RGBSpace::NTSC =
    RGBSpace(0.6700f, 0.3300f, 0.2100f, 0.7100f, 0.1400f, 0.0800f, 0.31010f, 0.31620f, 20.0f / 9.0f, 0.018f);
const RGBSpace RGBSpace::HDTV =
    RGBSpace(0.6400f, 0.3300f, 0.3000f, 0.6000f, 0.1500f, 0.0600f, 0.31271f, 0.32902f, 20.0f / 9.0f, 0.018f);
const RGBSpace RGBSpace::SRGB =
    RGBSpace(0.6400f, 0.3300f, 0.3000f, 0.6000f, 0.1500f, 0.0600f, 0.31271f, 0.32902f, 2.4f, 0.00304f);
const RGBSpace RGBSpace::CIE =
    RGBSpace(0.7350f, 0.2650f, 0.2740f, 0.7170f, 0.1670f, 0.0090f, 1.0f / 3.0f, 1.0f / 3.0f, 2.2f, 0.0f);
const RGBSpace RGBSpace::EBU =
    RGBSpace(0.6400f, 0.3300f, 0.2900f, 0.6000f, 0.1500f, 0.0600f, 0.31271f, 0.32902f, 20.0f / 9.0f, 0.018f);
const RGBSpace RGBSpace::SMPTE_C =
    RGBSpace(0.6300f, 0.3400f, 0.3100f, 0.5950f, 0.1550f, 0.0700f, 0.31271f, 0.32902f, 20.0f / 9.0f, 0.018f);
const RGBSpace RGBSpace::SMPTE_240M =
    RGBSpace(0.6300f, 0.3400f, 0.3100f, 0.5950f, 0.1550f, 0.0700f, 0.31271f, 0.32902f, 20.0f / 9.0f, 0.018f);
const RGBSpace RGBSpace::WIDE_GAMUT =
    RGBSpace(0.7347f, 0.2653f, 0.1152f, 0.8264f, 0.1566f, 0.0177f, 0.3457f, 0.3585f, 2.2f, 0.0f);

}}}  // namespace org::sunflow::image

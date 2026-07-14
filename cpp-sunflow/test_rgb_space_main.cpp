#include "image/rgb_space.hpp"
#include "image/color.hpp"
#include "image/xyz_color.hpp"

#include <cmath>
#include <iostream>

using org::sunflow::image::Color;
using org::sunflow::image::RGBSpace;
using org::sunflow::image::XYZColor;

namespace {

void require(bool cond, const char* msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg << "\n";
        std::exit(1);
    }
}

bool close(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    require(close(RGBSpace::SRGB.gammaCorrect(0.0f), 0.0f), "gamma 0");
    require(close(RGBSpace::SRGB.gammaCorrect(1.0f), 1.0f), "gamma 1");
    require(close(RGBSpace::SRGB.gammaCorrect(0.5f), 0.73536f, 1.0e-4f), "sRGB gamma 0.5");
    require(close(RGBSpace::SRGB.ungammaCorrect(RGBSpace::SRGB.gammaCorrect(0.25f)), 0.25f, 1.0e-4f),
            "sRGB gamma roundtrip");

    require(RGBSpace::SRGB.rgbToNonLinear(0x808080) == 0xBCBCBC, "rgbToNonLinear table");
    require(RGBSpace::SRGB.rgbToLinear(0x808080) == 0x373737, "rgbToLinear table");
    require(RGBSpace::SRGB.insideGamut(0.0f, 0.5f, 1.0f), "inside gamut");
    require(!RGBSpace::SRGB.insideGamut(-0.1f, 0.5f, 1.0f), "outside gamut");

    Color white(1.0f, 1.0f, 1.0f);
    XYZColor xyz = RGBSpace::SRGB.convertRGBtoXYZ(white);
    Color round = RGBSpace::SRGB.convertXYZtoRGB(xyz);
    require(close(round.getR(), 1.0f, 1.0e-4f) &&
            close(round.getG(), 1.0f, 1.0e-4f) &&
            close(round.getB(), 1.0f, 1.0e-4f), "RGB XYZ roundtrip white");

    XYZColor c(1.0f, 2.0f, 3.0f);
    c.normalize();
    require(close(c.getX() + c.getY() + c.getZ(), 1.0f), "XYZ normalize");
    c.mul(2.0f);
    require(close(c.getX() + c.getY() + c.getZ(), 2.0f), "XYZ mul");

    return 0;
}

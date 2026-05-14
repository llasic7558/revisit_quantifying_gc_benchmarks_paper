#include "color.hpp"
#include <cmath>

namespace org { namespace sunflow { namespace image {

Color::Color() : r_(0.0f), g_(0.0f), b_(0.0f) {}
Color::Color(float gray) : r_(gray), g_(gray), b_(gray) {}
Color::Color(float r, float g, float b) : r_(r), g_(g), b_(b) {}
Color::Color(const Color& other) : r_(other.r_), g_(other.g_), b_(other.b_) {}

ColorPtr Color::copy() const {
    return std::make_shared<Color>(*this);
}

Color& Color::set(float r, float g, float b) {
    r_ = r; g_ = g; b_ = b;
    return *this;
}
Color& Color::set(const Color& other) {
    r_ = other.r_; g_ = other.g_; b_ = other.b_;
    return *this;
}

Color& Color::add(const Color& other) {
    r_ += other.r_; g_ += other.g_; b_ += other.b_;
    return *this;
}
Color& Color::mul(float s) {
    r_ *= s; g_ *= s; b_ *= s;
    return *this;
}
Color& Color::mul(const Color& other) {
    r_ *= other.r_; g_ *= other.g_; b_ *= other.b_;
    return *this;
}
Color& Color::sub(const Color& other) {
    r_ -= other.r_; g_ -= other.g_; b_ -= other.b_;
    return *this;
}

ColorPtr Color::add(const Color& a, const Color& b, ColorPtr out) {
    out->r_ = a.r_ + b.r_;
    out->g_ = a.g_ + b.g_;
    out->b_ = a.b_ + b.b_;
    return out;
}
ColorPtr Color::mul(float s, const Color& a, ColorPtr out) {
    out->r_ = s * a.r_;
    out->g_ = s * a.g_;
    out->b_ = s * a.b_;
    return out;
}

bool Color::isBlack() const {
    return r_ <= 0.0f && g_ <= 0.0f && b_ <= 0.0f;
}

float Color::getLuminance() const {
    // Standard Rec.709 luminance weights.
    return 0.2126f * r_ + 0.7152f * g_ + 0.0722f * b_;
}

namespace {
inline float clamp01(float x) {
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}
}  // namespace

ColorPtr Color::toNonLinear() const {
    // Linear -> non-linear (display) via gamma 2.2 (1/2.2 exponent).
    constexpr float inv_gamma = 1.0f / 2.2f;
    return std::make_shared<Color>(
        std::pow(clamp01(r_), inv_gamma),
        std::pow(clamp01(g_), inv_gamma),
        std::pow(clamp01(b_), inv_gamma));
}

ColorPtr Color::toLinear() const {
    // Non-linear -> linear via gamma 2.2.
    return std::make_shared<Color>(
        std::pow(clamp01(r_), 2.2f),
        std::pow(clamp01(g_), 2.2f),
        std::pow(clamp01(b_), 2.2f));
}

int Color::toRGB() const {
    constexpr float inv_gamma = 1.0f / 2.2f;
    auto to8 = [](float v) -> int {
        v = clamp01(v);
        v = std::pow(v, inv_gamma);
        int i = static_cast<int>(v * 255.0f + 0.5f);
        if (i < 0)   i = 0;
        if (i > 255) i = 255;
        return i;
    };
    int ri = to8(r_), gi = to8(g_), bi = to8(b_);
    return (ri << 16) | (gi << 8) | bi;
}

// Static singleton constants. One allocation each, constructed at program
// startup. Java equivalent: "public static final Color BLACK = new Color(0,0,0);"
const ColorPtr Color::BLACK   = std::make_shared<Color>(0.0f, 0.0f, 0.0f);
const ColorPtr Color::WHITE   = std::make_shared<Color>(1.0f, 1.0f, 1.0f);
const ColorPtr Color::RED     = std::make_shared<Color>(1.0f, 0.0f, 0.0f);
const ColorPtr Color::GREEN   = std::make_shared<Color>(0.0f, 1.0f, 0.0f);
const ColorPtr Color::BLUE    = std::make_shared<Color>(0.0f, 0.0f, 1.0f);
const ColorPtr Color::YELLOW  = std::make_shared<Color>(1.0f, 1.0f, 0.0f);
const ColorPtr Color::CYAN    = std::make_shared<Color>(0.0f, 1.0f, 1.0f);
const ColorPtr Color::MAGENTA = std::make_shared<Color>(1.0f, 0.0f, 1.0f);
const ColorPtr Color::GRAY    = std::make_shared<Color>(0.5f, 0.5f, 0.5f);

}}}  // namespace org::sunflow::image

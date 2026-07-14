#include "color.hpp"
#include "rgb_space.hpp"
#include "../math/math_utils.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <string>

namespace org { namespace sunflow { namespace image {

namespace {

const std::array<float, 256>& exponentTable() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> values{};
        values[0] = 0.0f;
        for (int i = 1; i < 256; ++i) {
            float f = 1.0f;
            int e = i - (128 + 8);
            if (e > 0) {
                for (int j = 0; j < e; ++j) {
                    f *= 2.0f;
                }
            } else {
                for (int j = 0; j < -e; ++j) {
                    f *= 0.5f;
                }
            }
            values[static_cast<std::size_t>(i)] = f;
        }
        return values;
    }();
    return table;
}

}  // namespace

Color::Color() : r_(0.0f), g_(0.0f), b_(0.0f) {}
Color::Color(float gray) : r_(gray), g_(gray), b_(gray) {}
Color::Color(float r, float g, float b) : r_(r), g_(g), b_(b) {}
Color::Color(const Color& other) : r_(other.r_), g_(other.g_), b_(other.b_) {}
Color::Color(int rgb)
    : r_(((rgb >> 16) & 0xFF) / 255.0f),
      g_(((rgb >> 8) & 0xFF) / 255.0f),
      b_((rgb & 0xFF) / 255.0f) {}

Color& Color::operator=(const Color& other) {
    if (this != &other) {
        r_ = other.r_;
        g_ = other.g_;
        b_ = other.b_;
    }
    return *this;
}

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

Color& Color::setRGB(int rgb) {
    r_ = ((rgb >> 16) & 0xFF) / 255.0f;
    g_ = ((rgb >> 8) & 0xFF) / 255.0f;
    b_ = (rgb & 0xFF) / 255.0f;
    return *this;
}

Color& Color::setRGBE(int rgbe) {
    const auto& exponent = exponentTable();
    float f = exponent[static_cast<std::size_t>(rgbe & 0xFF)];
    r_ = f * ((static_cast<std::uint32_t>(rgbe) >> 24) + 0.5f);
    g_ = f * (((rgbe >> 16) & 0xFF) + 0.5f);
    b_ = f * (((rgbe >> 8) & 0xFF) + 0.5f);
    return *this;
}

Color& Color::add(const Color& other) {
    r_ += other.r_; g_ += other.g_; b_ += other.b_;
    return *this;
}

Color& Color::madd(float s, const Color& other) {
    r_ += s * other.r_;
    g_ += s * other.g_;
    b_ += s * other.b_;
    return *this;
}

Color& Color::madd(const Color& s, const Color& other) {
    r_ += s.r_ * other.r_;
    g_ += s.g_ * other.g_;
    b_ += s.b_ * other.b_;
    return *this;
}

Color& Color::sub(const Color& other) {
    r_ -= other.r_; g_ -= other.g_; b_ -= other.b_;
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

Color& Color::div(const Color& other) {
    r_ /= other.r_; g_ /= other.g_; b_ /= other.b_;
    return *this;
}

Color& Color::exp() {
    r_ = std::exp(r_);
    g_ = std::exp(g_);
    b_ = std::exp(b_);
    return *this;
}

Color& Color::opposite() {
    r_ = 1.0f - r_;
    g_ = 1.0f - g_;
    b_ = 1.0f - b_;
    return *this;
}

Color& Color::clamp(float minValue, float maxValue) {
    r_ = math::MathUtils::clamp(r_, minValue, maxValue);
    // Mirrors Sunflow's Java bytecode exactly: g and b clamp from the
    // already-updated r field instead of their own channels.
    g_ = math::MathUtils::clamp(r_, minValue, maxValue);
    b_ = math::MathUtils::clamp(r_, minValue, maxValue);
    return *this;
}

Color& Color::constrainRGB() {
    float w = -math::MathUtils::min(0.0f, r_, g_, b_);
    if (w > 0.0f) {
        r_ += w;
        g_ += w;
        b_ += w;
    }
    return *this;
}

ColorPtr Color::add(const Color& a, const Color& b) {
    return add(a, b, std::make_shared<Color>());
}

ColorPtr Color::add(const Color& a, const Color& b, ColorPtr out) {
    out->r_ = a.r_ + b.r_;
    out->g_ = a.g_ + b.g_;
    out->b_ = a.b_ + b.b_;
    return out;
}

ColorPtr Color::sub(const Color& a, const Color& b) {
    return sub(a, b, std::make_shared<Color>());
}

ColorPtr Color::sub(const Color& a, const Color& b, ColorPtr out) {
    out->r_ = a.r_ - b.r_;
    out->g_ = a.g_ - b.g_;
    out->b_ = a.b_ - b.b_;
    return out;
}

ColorPtr Color::mul(const Color& a, const Color& b) {
    return mul(a, b, std::make_shared<Color>());
}

ColorPtr Color::mul(const Color& a, const Color& b, ColorPtr out) {
    out->r_ = a.r_ * b.r_;
    out->g_ = a.g_ * b.g_;
    out->b_ = a.b_ * b.b_;
    return out;
}

ColorPtr Color::mul(float s, const Color& a) {
    return mul(s, a, std::make_shared<Color>());
}

ColorPtr Color::mul(float s, const Color& a, ColorPtr out) {
    out->r_ = s * a.r_;
    out->g_ = s * a.g_;
    out->b_ = s * a.b_;
    return out;
}

ColorPtr Color::div(const Color& a, const Color& b) {
    return div(a, b, std::make_shared<Color>());
}

ColorPtr Color::div(const Color& a, const Color& b, ColorPtr out) {
    out->r_ = a.r_ / b.r_;
    out->g_ = a.g_ / b.g_;
    out->b_ = a.b_ / b.b_;
    return out;
}

ColorPtr Color::blend(const Color& a, const Color& b, float t) {
    return blend(a, b, t, std::make_shared<Color>());
}

ColorPtr Color::blend(const Color& a, const Color& b, float t, ColorPtr out) {
    out->r_ = (1.0f - t) * a.r_ + t * b.r_;
    out->g_ = (1.0f - t) * a.g_ + t * b.g_;
    out->b_ = (1.0f - t) * a.b_ + t * b.b_;
    return out;
}

ColorPtr Color::blend(const Color& a, const Color& b, const Color& t) {
    return blend(a, b, t, std::make_shared<Color>());
}

ColorPtr Color::blend(const Color& a, const Color& b, const Color& t, ColorPtr out) {
    out->r_ = (1.0f - t.r_) * a.r_ + t.r_ * b.r_;
    out->g_ = (1.0f - t.g_) * a.g_ + t.g_ * b.g_;
    out->b_ = (1.0f - t.b_) * a.b_ + t.b_ * b.b_;
    return out;
}

bool Color::hasContrast(const Color& a, const Color& b, float thresh) {
    if (std::abs(a.r_ - b.r_) / (a.r_ + b.r_) > thresh) return true;
    if (std::abs(a.g_ - b.g_) / (a.g_ + b.g_) > thresh) return true;
    if (std::abs(a.b_ - b.b_) / (a.b_ + b.b_) > thresh) return true;
    return false;
}

bool Color::isBlack() const {
    return r_ <= 0.0f && g_ <= 0.0f && b_ <= 0.0f;
}

float Color::getLuminance() const {
    return 0.2989f * r_ + 0.5866f * g_ + 0.1145f * b_;
}

float Color::getMin() const {
    return math::MathUtils::min(r_, g_, b_);
}

float Color::getMax() const {
    return math::MathUtils::max(r_, g_, b_);
}

float Color::getAverage() const {
    return (r_ + g_ + b_) / 3.0f;
}

std::array<float, 3> Color::getRGB() const {
    return {r_, g_, b_};
}

bool Color::isNan() const {
    return std::isnan(r_) || std::isnan(g_) || std::isnan(b_);
}

bool Color::isInf() const {
    return std::isinf(r_) || std::isinf(g_) || std::isinf(b_);
}

Color& Color::toNonLinear() {
    r_ = RGBSpace::SRGB.gammaCorrect(r_);
    g_ = RGBSpace::SRGB.gammaCorrect(g_);
    b_ = RGBSpace::SRGB.gammaCorrect(b_);
    return *this;
}

Color& Color::toLinear() {
    r_ = RGBSpace::SRGB.ungammaCorrect(r_);
    g_ = RGBSpace::SRGB.ungammaCorrect(g_);
    b_ = RGBSpace::SRGB.ungammaCorrect(b_);
    return *this;
}

int Color::toRGB() const {
    int ri = static_cast<int>(r_ * 255.0f + 0.5f);
    int gi = static_cast<int>(g_ * 255.0f + 0.5f);
    int bi = static_cast<int>(b_ * 255.0f + 0.5f);
    ri = math::MathUtils::clamp(ri, 0, 255);
    gi = math::MathUtils::clamp(gi, 0, 255);
    bi = math::MathUtils::clamp(bi, 0, 255);
    return (ri << 16) | (gi << 8) | bi;
}

int Color::toRGBE() const {
    float v = math::MathUtils::max(r_, g_, b_);
    if (v < 1.0e-32f) {
        return 0;
    }

    float m = v;
    int e = 0;
    if (v > 1.0f) {
        while (m > 1.0f) {
            m *= 0.5f;
            ++e;
        }
    } else if (v <= 0.5f) {
        while (m <= 0.5f) {
            m *= 2.0f;
            --e;
        }
    }
    v = (m * 255.0f) / v;
    int c = (e + 128);
    c |= (static_cast<int>(r_ * v) << 24);
    c |= (static_cast<int>(g_ * v) << 16);
    c |= (static_cast<int>(b_ * v) << 8);
    return c;
}

std::string Color::toString() const {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "(%.3f, %.3f, %.3f)", r_, g_, b_);
    return std::string(buf);
}

ColorPtr Color::black() {
    return std::make_shared<Color>();
}

ColorPtr Color::white() {
    return std::make_shared<Color>(1.0f, 1.0f, 1.0f);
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

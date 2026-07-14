#ifndef CPP_SUNFLOW_IMAGE_COLOR_HPP
#define CPP_SUNFLOW_IMAGE_COLOR_HPP

#include "../sunflow_types.hpp"

#include <array>
#include <string>

namespace org { namespace sunflow { namespace image {

// Mirrors org.sunflow.image.Color. r/g/b are private in Java; expose
// public getters here.
class Color {
public:
    Color();
    explicit Color(float gray);
    Color(float r_, float g_, float b_);
    Color(const Color& other);
    explicit Color(int rgb);
    Color& operator=(const Color& other);

    // Per-channel access (Java has no public r/g/b accessors but most uses
    // go through getR/getG/getB or whole-color ops; we expose simple getters).
    float getR() const { return r_; }
    float getG() const { return g_; }
    float getB() const { return b_; }

    // copy() allocates a new Color (Java: returns 'new Color(this)').
    ColorPtr copy() const;

    Color& set(float r_, float g_, float b_);
    Color& set(const Color& other);
    Color& setRGB(int rgb);
    Color& setRGBE(int rgbe);

    Color& add(const Color& other);
    Color& madd(float s, const Color& other);
    Color& madd(const Color& s, const Color& other);
    Color& sub(const Color& other);
    Color& mul(const Color& other);
    Color& mul(float s);
    Color& div(const Color& other);
    Color& exp();
    Color& opposite();
    Color& clamp(float min, float max);
    Color& constrainRGB();

    static ColorPtr add(const Color& a, const Color& b);
    static ColorPtr add(const Color& a, const Color& b, ColorPtr out);
    static ColorPtr sub(const Color& a, const Color& b);
    static ColorPtr sub(const Color& a, const Color& b, ColorPtr out);
    static ColorPtr mul(const Color& a, const Color& b);
    static ColorPtr mul(const Color& a, const Color& b, ColorPtr out);
    static ColorPtr mul(float s, const Color& a);
    static ColorPtr mul(float s, const Color& a, ColorPtr out);
    static ColorPtr div(const Color& a, const Color& b);
    static ColorPtr div(const Color& a, const Color& b, ColorPtr out);
    static ColorPtr blend(const Color& a, const Color& b, float t);
    static ColorPtr blend(const Color& a, const Color& b, float t, ColorPtr out);
    static ColorPtr blend(const Color& a, const Color& b, const Color& t);
    static ColorPtr blend(const Color& a, const Color& b, const Color& t, ColorPtr out);
    static bool hasContrast(const Color& a, const Color& b, float thresh);

    bool  isBlack() const;
    float getLuminance() const;
    float getMin() const;
    float getMax() const;
    float getAverage() const;
    std::array<float, 3> getRGB() const;
    bool isNan() const;
    bool isInf() const;

    Color& toNonLinear();
    Color& toLinear();

    int toRGB() const;
    int toRGBE() const;
    std::string toString() const;

    static ColorPtr black();
    static ColorPtr white();

    // Static singleton color constants. Initialized once at program start
    // via std::make_shared, mirroring Java's "static final Color BLACK = ..."
    // (one allocation per constant for the lifetime of the program).
    static const ColorPtr BLACK;
    static const ColorPtr WHITE;
    static const ColorPtr RED;
    static const ColorPtr GREEN;
    static const ColorPtr BLUE;
    static const ColorPtr YELLOW;
    static const ColorPtr CYAN;
    static const ColorPtr MAGENTA;
    static const ColorPtr GRAY;

private:
    float r_, g_, b_;
};

}}}  // namespace org::sunflow::image

#endif

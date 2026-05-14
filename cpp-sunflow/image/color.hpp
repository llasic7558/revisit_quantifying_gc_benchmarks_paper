#ifndef CPP_SUNFLOW_IMAGE_COLOR_HPP
#define CPP_SUNFLOW_IMAGE_COLOR_HPP

#include "../sunflow_types.hpp"

namespace org { namespace sunflow { namespace image {

// Mirrors org.sunflow.image.Color. r/g/b are private in Java; expose
// public getters here.
class Color {
public:
    Color();
    explicit Color(float gray);
    Color(float r_, float g_, float b_);
    Color(const Color& other);

    // Per-channel access (Java has no public r/g/b accessors but most uses
    // go through getR/getG/getB or whole-color ops; we expose simple getters).
    float getR() const { return r_; }
    float getG() const { return g_; }
    float getB() const { return b_; }

    // copy() allocates a new Color (Java: returns 'new Color(this)').
    ColorPtr copy() const;

    Color& set(float r_, float g_, float b_);
    Color& set(const Color& other);

    // Mutating add/sub/mul; return *this (no allocation).
    Color& add(const Color& other);
    Color& mul(float s);
    Color& mul(const Color& other);
    Color& sub(const Color& other);

    // Static add/mul write into out (no allocation).
    static ColorPtr add(const Color& a, const Color& b, ColorPtr out);
    static ColorPtr mul(float s, const Color& a, ColorPtr out);

    bool  isBlack() const;
    float getLuminance() const;

    // Gamma 2.2 transfer (Phase 1 approximation; sRGB exact form is a Phase
    // 2+ refinement).
    ColorPtr toNonLinear() const;
    ColorPtr toLinear() const;

    // 0xRRGGBB packed integer, gamma 2.2 then clamp to [0,255].
    int toRGB() const;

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

#include "image/color.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

using org::sunflow::image::Color;
using org::sunflow::ColorPtr;

static int failures = 0;

static bool nearly(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}
static void check(bool cond, const char* label) {
    if (!cond) {
        std::fprintf(stderr, "FAIL [%s]\n", label);
        ++failures;
    }
}

int main() {
    // ---- numerical correctness --------------------------------------------
    {
        Color c(0.5f);
        check(nearly(c.getR(), 0.5f) && nearly(c.getG(), 0.5f) && nearly(c.getB(), 0.5f),
              "grayscale ctor");
    }
    {
        Color c(0.1f, 0.2f, 0.3f);
        Color d = c;  // copy
        d.add(c);
        check(nearly(d.getR(), 0.2f) && nearly(d.getG(), 0.4f) && nearly(d.getB(), 0.6f),
              "instance add mutates");
    }
    {
        Color a(0.1f, 0.2f, 0.3f), b(0.4f, 0.5f, 0.6f);
        auto out = std::make_shared<Color>();
        Color::add(a, b, out);
        check(nearly(out->getR(), 0.5f) && nearly(out->getG(), 0.7f) && nearly(out->getB(), 0.9f),
              "static add(a,b,out)");
        Color::mul(2.0f, a, out);
        check(nearly(out->getR(), 0.2f) && nearly(out->getG(), 0.4f) && nearly(out->getB(), 0.6f),
              "static mul(s,a,out)");
    }
    {
        check(Color::BLACK->isBlack(), "BLACK.isBlack()");
        check(!Color::WHITE->isBlack(), "WHITE !isBlack()");
    }
    {
        Color w(1.0f, 1.0f, 1.0f);
        check(nearly(w.getLuminance(), 1.0f, 1e-3f), "white luminance ~1");
        Color red(1.0f, 0.0f, 0.0f);
        check(nearly(red.getLuminance(), 0.2989f), "Sunflow red luminance weight");
    }
    {
        Color black(0.0f, 0.0f, 0.0f);
        check(black.toRGB() == 0, "black -> 0x000000");
        Color white(1.0f, 1.0f, 1.0f);
        check(white.toRGB() == 0xFFFFFF, "white -> 0xFFFFFF");
        Color mid(0.5f, 0.5f, 0.5f);
        check(mid.toRGB() == 0x808080, "linear 0.5 -> 0x808080");
    }
    {
        Color c(0.3f, 0.6f, 0.9f);
        c.toNonLinear();
        c.toLinear();
        check(nearly(c.getR(), 0.3f, 1e-3f) &&
              nearly(c.getG(), 0.6f, 1e-3f) &&
              nearly(c.getB(), 0.9f, 1e-3f),
              "toLinear(toNonLinear(c)) mutating roundtrip");
    }
    {
        Color c(0.5f, 0.5f, 0.5f);
        c.toNonLinear();
        check(c.toRGB() == 0xBCBCBC, "sRGB nonlinear 0.5 -> 0xBCBCBC");
    }
    {
        Color c(0x336699);
        check(nearly(c.getR(), 0x33 / 255.0f) &&
              nearly(c.getG(), 0x66 / 255.0f) &&
              nearly(c.getB(), 0x99 / 255.0f), "packed RGB ctor");
        c.setRGB(0x112233);
        check(c.toRGB() == 0x112233, "setRGB/toRGB roundtrip");
    }
    {
        Color c(2.0f, 1.0f, 0.5f);
        int rgbe = c.toRGBE();
        Color d;
        d.setRGBE(rgbe);
        check(nearly(d.getR(), 2.0f, 0.02f) &&
              nearly(d.getG(), 1.0f, 0.02f) &&
              nearly(d.getB(), 0.5f, 0.02f), "RGBE roundtrip");
    }
    {
        Color c(-0.2f, 0.5f, 1.0f);
        c.constrainRGB();
        check(nearly(c.getR(), 0.0f) && nearly(c.getG(), 0.7f) && nearly(c.getB(), 1.2f),
              "constrainRGB lifts negative channel");
    }
    {
        Color c(-1.0f, 0.5f, 2.0f);
        c.clamp(0.0f, 1.0f);
        check(nearly(c.getR(), 0.0f) && nearly(c.getG(), 0.0f) && nearly(c.getB(), 0.0f),
              "Color.clamp mirrors Java channel-clamp bug");
    }
    {
        Color a(0.1f, 0.2f, 0.3f), b(0.9f, 0.8f, 0.7f);
        auto out = Color::blend(a, b, 0.25f);
        check(nearly(out->getR(), 0.3f) && nearly(out->getG(), 0.35f) && nearly(out->getB(), 0.4f),
              "blend scalar");
        out = Color::div(b, Color(3.0f, 2.0f, 1.0f));
        check(nearly(out->getR(), 0.3f) && nearly(out->getG(), 0.4f) && nearly(out->getB(), 0.7f),
              "static div alloc");
        check(Color::hasContrast(a, b, 0.5f), "contrast test");
    }

    // ---- allocation behavior ----------------------------------------------
    Color a(0.1f, 0.2f, 0.3f), b(0.4f, 0.5f, 0.6f);
    auto out = std::make_shared<Color>();

    track_allocs = 1;

    long base = alloc_count.load();
    // copy() and static no-out operations allocate.
    auto cp = a.copy();
    auto added = Color::add(a, b);
    auto scaled = Color::mul(0.5f, a);
    long after_no_out = alloc_count.load() - base;
    check(after_no_out >= 3, "copy + no-out static ops allocate >= 3");

    long mid = alloc_count.load();
    // Mutating instance operations do NOT allocate.
    a.add(b);
    a.madd(0.5f, b);
    a.mul(2.0f);
    a.mul(b);
    a.sub(b);
    a.div(b);
    a.toNonLinear();
    a.toLinear();
    // Static add/mul with out param do NOT allocate.
    Color::add(a, b, out);
    Color::mul(0.5f, a, out);
    long after_out = alloc_count.load() - mid;
    check(after_out == 0, "in-place ops + out-param overloads do not allocate");

    track_allocs = 0;

    std::fprintf(stderr, "Color alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d Color failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All Color tests passed\n");
    return 0;
}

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
        // Rec.709 weights sum to ~1.0, so luminance of pure white ≈ 1.
        check(nearly(w.getLuminance(), 1.0f, 1e-3f), "white luminance ~1");
    }
    {
        Color black(0.0f, 0.0f, 0.0f);
        check(black.toRGB() == 0, "black -> 0x000000");
        Color white(1.0f, 1.0f, 1.0f);
        check(white.toRGB() == 0xFFFFFF, "white -> 0xFFFFFF");
    }
    {
        // toLinear / toNonLinear should be approximate inverses.
        Color c(0.3f, 0.6f, 0.9f);
        ColorPtr nl = c.toNonLinear();
        ColorPtr round = nl->toLinear();
        check(nearly(round->getR(), 0.3f, 1e-3f) &&
              nearly(round->getG(), 0.6f, 1e-3f) &&
              nearly(round->getB(), 0.9f, 1e-3f),
              "toLinear(toNonLinear(c)) ≈ c");
    }

    // ---- allocation behavior ----------------------------------------------
    Color a(0.1f, 0.2f, 0.3f), b(0.4f, 0.5f, 0.6f);
    auto out = std::make_shared<Color>();

    track_allocs = 1;

    long base = alloc_count.load();
    // copy() and toLinear()/toNonLinear() each allocate.
    auto cp = a.copy();
    auto nl = a.toNonLinear();
    auto ln = a.toLinear();
    long after_no_out = alloc_count.load() - base;
    check(after_no_out >= 3, "copy + toNonLinear + toLinear allocate >= 3");

    long mid = alloc_count.load();
    // Mutating instance add/mul/sub do NOT allocate.
    a.add(b);
    a.mul(2.0f);
    a.mul(b);
    a.sub(b);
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

#include "math/vector3.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

using org::sunflow::math::Vector3;
using org::sunflow::Vector3Ptr;

static int failures = 0;

static bool nearly(float a, float b, float eps = 1e-5f) {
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
        Vector3 a(1.0f, 2.0f, 3.0f);
        check(nearly(a.lengthSquared(), 14.0f), "lengthSquared");
        check(nearly(a.length(), std::sqrt(14.0f)), "length");
    }
    {
        Vector3 a(3.0f, 0.0f, 0.0f);
        Vector3& n = a.normalize();
        check(&n == &a &&
                  nearly(a.x, 1.0f) && nearly(a.y, 0.0f) && nearly(a.z, 0.0f),
              "normalize x-axis");
    }
    {
        Vector3 a(1.0f, 2.0f, 3.0f), b(4.0f, -5.0f, 6.0f);
        check(nearly(Vector3::dot(a, b), 4.0f - 10.0f + 18.0f), "static dot");
        check(nearly(a.dot(4.0f, -5.0f, 6.0f), 12.0f), "3-arg dot");
    }
    {
        Vector3 a(1.0f, 0.0f, 0.0f), b(0.0f, 1.0f, 0.0f);
        auto out = std::make_shared<Vector3>();
        Vector3::cross(a, b, out);
        check(nearly(out->x, 0.0f) && nearly(out->y, 0.0f) && nearly(out->z, 1.0f),
              "x cross y = z");
    }
    {
        Vector3 a(1.0f, 2.0f, 3.0f), b(4.0f, 5.0f, 6.0f);
        auto out = std::make_shared<Vector3>();
        Vector3::add(a, b, out);
        check(nearly(out->x, 5.0f) && nearly(out->y, 7.0f) && nearly(out->z, 9.0f),
              "add(a,b,out)");
        Vector3::sub(b, a, out);
        check(nearly(out->x, 3.0f) && nearly(out->y, 3.0f) && nearly(out->z, 3.0f),
              "sub(b,a,out)");
    }
    {
        Vector3 a(2.0f, -4.0f, 6.0f);
        Vector3& m = a.mul(0.5f);
        check(&m == &a &&
                  nearly(a.x, 1.0f) && nearly(a.y, -2.0f) && nearly(a.z, 3.0f),
              "mul scalar");
        Vector3& d = a.div(0.5f);
        check(&d == &a &&
                  nearly(a.x, 2.0f) && nearly(a.y, -4.0f) && nearly(a.z, 6.0f),
              "div scalar");
        Vector3& neg = a.negate();
        check(&neg == &a &&
                  nearly(a.x, -2.0f) && nearly(a.y, 4.0f) && nearly(a.z, -6.0f),
              "negate");
    }
    {
        Vector3 a(0.0f, 3.0f, 4.0f);
        float prevLen = a.normalizeLength();
        check(nearly(prevLen, 5.0f), "normalizeLength returns previous length");
        check(nearly(a.length(), 1.0f), "normalizeLength leaves unit vector");
    }
    {
        Vector3 zero(0.0f, 0.0f, 0.0f);
        zero.normalize();
        check(!std::isfinite(zero.x) && !std::isfinite(zero.y) && !std::isfinite(zero.z),
              "normalize zero vector matches Java non-finite result");
        Vector3 zero2(0.0f, 0.0f, 0.0f);
        float prevLen = zero2.normalizeLength();
        check(prevLen == 0.0f, "normalizeLength zero vector returns zero length");
        check(!std::isfinite(zero2.x) && !std::isfinite(zero2.y) && !std::isfinite(zero2.z),
              "normalizeLength zero vector matches Java non-finite result");
        auto outZero = std::make_shared<Vector3>();
        Vector3::normalize(zero2, outZero);
        check(!std::isfinite(outZero->x) && !std::isfinite(outZero->y) && !std::isfinite(outZero->z),
              "normalize(out) zero vector matches Java non-finite result");
    }

    // ---- allocation behavior ----------------------------------------------
    Vector3 a(1.0f, 2.0f, 3.0f), b(4.0f, 5.0f, 6.0f);
    auto out = std::make_shared<Vector3>();

    track_allocs = 1;
    long base = alloc_count.load();

    // No-out Vector3 operations mutate and do not allocate.
    a.normalize();
    a.negate();
    a.mul(2.0f);
    a.div(2.0f);
    long allocs_after_no_out = alloc_count.load() - base;
    check(allocs_after_no_out == 0,
          "no-out mutating methods do not allocate");

    long mid = alloc_count.load();
    // Out-param overloads should NOT allocate any Vector3 objects.
    Vector3::add(a, b, out);
    Vector3::sub(a, b, out);
    Vector3::cross(a, b, out);
    Vector3::normalize(a, out);
    Vector3::negate(a, out);
    Vector3::mul(a, 3.0f, out);
    Vector3::div(a, 3.0f, out);
    long allocs_after_out = alloc_count.load() - mid;
    check(allocs_after_out == 0,
          "out-param overloads do not allocate");

    track_allocs = 0;

    std::fprintf(stderr, "Vector3 alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d Vector3 failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All Vector3 tests passed\n");
    return 0;
}

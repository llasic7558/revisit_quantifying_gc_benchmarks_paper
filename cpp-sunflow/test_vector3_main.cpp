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
        Vector3Ptr n = a.normalize();
        check(nearly(n->x, 1.0f) && nearly(n->y, 0.0f) && nearly(n->z, 0.0f),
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
        Vector3Ptr m = a.mul(0.5f);
        check(nearly(m->x, 1.0f) && nearly(m->y, -2.0f) && nearly(m->z, 3.0f),
              "mul scalar");
        Vector3Ptr d = a.div(2.0f);
        check(nearly(d->x, 1.0f) && nearly(d->y, -2.0f) && nearly(d->z, 3.0f),
              "div scalar");
        Vector3Ptr neg = a.negate();
        check(nearly(neg->x, -2.0f) && nearly(neg->y, 4.0f) && nearly(neg->z, -6.0f),
              "negate");
    }
    {
        Vector3 a(0.0f, 3.0f, 4.0f);
        float prevLen = a.normalizeLength();
        check(nearly(prevLen, 5.0f), "normalizeLength returns previous length");
        check(nearly(a.length(), 1.0f), "normalizeLength leaves unit vector");
    }

    // ---- allocation behavior ----------------------------------------------
    Vector3 a(1.0f, 2.0f, 3.0f), b(4.0f, 5.0f, 6.0f);
    auto out = std::make_shared<Vector3>();

    track_allocs = 1;
    long base = alloc_count.load();

    // No-out overloads should each allocate.
    auto r1 = a.normalize();
    auto r2 = a.negate();
    auto r3 = a.mul(2.0f);
    auto r4 = a.div(2.0f);
    long allocs_after_no_out = alloc_count.load() - base;
    check(allocs_after_no_out >= 4,
          "no-out methods allocate at least 4 objects");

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

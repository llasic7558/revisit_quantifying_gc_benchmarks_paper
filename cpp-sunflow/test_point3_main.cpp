#include "math/point3.hpp"
#include "math/vector3.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

using org::sunflow::math::Point3;
using org::sunflow::math::Vector3;
using org::sunflow::Point3Ptr;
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
        Point3 a(0.0f, 0.0f, 0.0f), b(3.0f, 4.0f, 0.0f);
        check(nearly(a.distanceTo(b), 5.0f), "distanceTo 3-4-5");
        check(nearly(a.distanceToSquared(b), 25.0f), "distanceToSquared");
        check(nearly(a.distanceTo(3.0f, 4.0f, 0.0f), 5.0f), "distanceTo floats");
    }
    {
        Point3 p(1.0f, 2.0f, 3.0f);
        Vector3 v(10.0f, 20.0f, 30.0f);
        auto out = std::make_shared<Point3>();
        Point3::add(p, v, out);
        check(nearly(out->x, 11.0f) && nearly(out->y, 22.0f) && nearly(out->z, 33.0f),
              "Point3::add(p,v,out)");
    }
    {
        Point3 a(5.0f, 7.0f, 9.0f), b(1.0f, 2.0f, 3.0f);
        auto out = std::make_shared<Vector3>();
        Point3::sub(a, b, out);
        check(nearly(out->x, 4.0f) && nearly(out->y, 5.0f) && nearly(out->z, 6.0f),
              "Point3::sub yields vector");
    }
    {
        Point3 a(0.0f, 0.0f, 0.0f), b(2.0f, 4.0f, 6.0f);
        auto out = std::make_shared<Point3>();
        Point3::mid(a, b, out);
        check(nearly(out->x, 1.0f) && nearly(out->y, 2.0f) && nearly(out->z, 3.0f),
              "Point3::mid");
    }
    {
        // Triangle in z=0 plane wound CCW => normal +z.
        Point3 a(0.0f, 0.0f, 0.0f), b(1.0f, 0.0f, 0.0f), c(0.0f, 1.0f, 0.0f);
        Vector3Ptr n = Point3::normal(a, b, c);
        check(nearly(n->x, 0.0f) && nearly(n->y, 0.0f) && nearly(n->z, 1.0f),
              "Point3::normal 3-arg yields +z");
        auto out = std::make_shared<Vector3>();
        Point3::normal(a, b, c, out);
        check(nearly(out->x, 0.0f) && nearly(out->y, 0.0f) && nearly(out->z, 1.0f),
              "Point3::normal 4-arg yields +z");
    }

    // ---- allocation behavior ----------------------------------------------
    Point3 a(0.0f, 0.0f, 0.0f), b(1.0f, 0.0f, 0.0f), c(0.0f, 1.0f, 0.0f);
    Vector3 v(1.0f, 1.0f, 1.0f);
    auto pout = std::make_shared<Point3>();
    auto vout = std::make_shared<Vector3>();

    track_allocs = 1;

    long base = alloc_count.load();
    // 3-arg normal allocates a Vector3.
    auto n = Point3::normal(a, b, c);
    long after_alloc = alloc_count.load() - base;
    check(after_alloc >= 1, "normal(a,b,c) allocates >= 1");

    long mid = alloc_count.load();
    // Out-param overloads should not allocate.
    Point3::add(a, v, pout);
    Point3::sub(b, a, vout);
    Point3::mid(a, b, pout);
    Point3::normal(a, b, c, vout);
    long after_out = alloc_count.load() - mid;
    check(after_out == 0, "Point3 out-param overloads do not allocate");

    track_allocs = 0;

    std::fprintf(stderr, "Point3 alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d Point3 failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All Point3 tests passed\n");
    return 0;
}

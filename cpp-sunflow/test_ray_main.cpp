#include "core/ray.hpp"
#include "math/point3.hpp"
#include "math/vector3.hpp"
#include "math/matrix4.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

using org::sunflow::core::Ray;
using org::sunflow::math::Point3;
using org::sunflow::math::Vector3;
using org::sunflow::math::Matrix4;
using org::sunflow::Point3Ptr;
using org::sunflow::Vector3Ptr;
using org::sunflow::RayPtr;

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

    // 6-float ctor — direction normalized in-place (matches Java bytecode).
    {
        Ray r(1.0f, 2.0f, 3.0f, 0.0f, 3.0f, 4.0f);  // input length 5
        check(nearly(r.ox, 1.0f) && nearly(r.oy, 2.0f) && nearly(r.oz, 3.0f),
              "6-float ctor origin");
        float len = std::sqrt(r.dx*r.dx + r.dy*r.dy + r.dz*r.dz);
        check(nearly(len, 1.0f), "6-float ctor direction normalized");
        check(nearly(r.dx, 0.0f) && nearly(r.dy, 0.6f) && nearly(r.dz, 0.8f),
              "6-float ctor direction values");
        check(nearly(r.getMin(), 0.0f), "6-float ctor tMin = 0");
        check(std::isinf(r.getMax()) && r.getMax() > 0.0f,
              "6-float ctor tMax = +infinity");
    }

    // (Point3, Vector3) ctor — direction normalized in-place.
    {
        Point3 o(1.0f, 1.0f, 1.0f);
        Vector3 d(0.0f, 3.0f, 4.0f);  // length 5
        Ray r(o, d);
        check(nearly(r.ox, 1.0f) && nearly(r.oy, 1.0f) && nearly(r.oz, 1.0f),
              "(Point3,Vector3) origin");
        float len = std::sqrt(r.dx*r.dx + r.dy*r.dy + r.dz*r.dz);
        check(nearly(len, 1.0f), "(Point3,Vector3) direction normalized");
        check(nearly(r.dx, 0.0f) && nearly(r.dy, 0.6f) && nearly(r.dz, 0.8f),
              "(Point3,Vector3) direction values");
        check(nearly(r.getMin(), 0.0f), "(Point3,Vector3) tMin = EPSILON");
        check(std::isinf(r.getMax()) && r.getMax() > 0.0f,
              "(Point3,Vector3) tMax = +infinity");
    }

    // (Point3, Point3) ctor.
    {
        Point3 a(0.0f, 0.0f, 0.0f);
        Point3 b(0.0f, 3.0f, 4.0f);  // distance 5
        Ray r(a, b);
        float len = std::sqrt(r.dx*r.dx + r.dy*r.dy + r.dz*r.dz);
        check(nearly(len, 1.0f), "(Point3,Point3) direction normalized");
        check(nearly(r.dx, 0.0f) && nearly(r.dy, 0.6f) && nearly(r.dz, 0.8f),
              "(Point3,Point3) direction values");
        check(nearly(r.getMin(), 0.0f), "(Point3,Point3) tMin = EPSILON");
        check(nearly(r.getMax(), 5.0f), "(Point3,Point3) tMax = len - EPSILON");
    }

    // isInside / setMax / getMin / getMax.
    {
        Point3 a(0.0f, 0.0f, 0.0f);
        Point3 b(10.0f, 0.0f, 0.0f);
        Ray r(a, b);
        check(r.isInside(5.0f), "isInside middle");
        check(!r.isInside(0.0f), "isInside before tMin");
        check(!r.isInside(20.0f), "isInside after tMax");
        check(!r.isInside(r.getMin()), "isInside boundary tMin (exclusive)");
        check(!r.isInside(r.getMax()), "isInside boundary tMax (exclusive)");
        r.setMax(2.5f);
        check(nearly(r.getMax(), 2.5f), "setMax updates tMax");
    }

    // dot overloads. The 6-float ctor normalizes direction, so use a unit
    // direction so the expected values are easy to read.
    {
        Ray r(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
        Vector3 v(4.0f, -5.0f, 6.0f);
        check(nearly(r.dot(v), 4.0f), "dot(Vector3)");
        check(nearly(r.dot(4.0f, -5.0f, 6.0f), 4.0f), "dot(float,float,float)");
    }

    // normalize() in-place.
    {
        Ray r(0.0f, 0.0f, 0.0f, 0.0f, 3.0f, 4.0f);
        r.normalize();
        check(nearly(r.dx, 0.0f) && nearly(r.dy, 0.6f) && nearly(r.dz, 0.8f),
              "normalize() in-place");
    }

    // ---- allocation behavior ----------------------------------------------

    // (Point3, Vector3) and (Point3, Point3) ctors must NOT allocate.
    track_allocs = 1;
    {
        Point3 o(0.0f, 0.0f, 0.0f);
        Vector3 d(0.0f, 0.0f, 1.0f);
        long base = alloc_count.load();
        Ray r(o, d);
        long delta = alloc_count.load() - base;
        check(delta == 0, "Ray(Point3,Vector3) ctor does not allocate");
        (void)r;
    }
    {
        Point3 a(0.0f, 0.0f, 0.0f), b(0.0f, 0.0f, 1.0f);
        long base = alloc_count.load();
        Ray r(a, b);
        long delta = alloc_count.load() - base;
        check(delta == 0, "Ray(Point3,Point3) ctor does not allocate");
        (void)r;
    }

    // getPoint(out) — no allocation; getDirection() — exactly one allocation.
    {
        Ray r(1.0f, 2.0f, 3.0f, 0.0f, 0.0f, 1.0f);
        r.setMax(5.0f);
        auto out = std::make_shared<Point3>();

        long base = alloc_count.load();
        Point3Ptr ret = r.getPoint(out);
        long delta = alloc_count.load() - base;
        check(delta == 0, "getPoint(dest) does not allocate");
        check(ret == out, "getPoint returns the provided dest");
        check(nearly(out->x, 1.0f) && nearly(out->y, 2.0f) && nearly(out->z, 8.0f),
              "getPoint(dest) writes ox + tMax*dx etc.");

        long base2 = alloc_count.load();
        Vector3Ptr d = r.getDirection();
        long delta2 = alloc_count.load() - base2;
        check(delta2 == 1, "getDirection() allocates exactly one Vector3");
        check(nearly(d->x, 0.0f) && nearly(d->y, 0.0f) && nearly(d->z, 1.0f),
              "getDirection() values");
    }

    // transform(Matrix4) — translation-only matrix, verify numerical + alloc=1.
    {
        Ray r(1.0f, 2.0f, 3.0f, 0.0f, 0.0f, 1.0f);
        // Translation by (10, 20, 30): row-major affine
        Matrix4 m(1, 0, 0, 10,
                  0, 1, 0, 20,
                  0, 0, 1, 30,
                  0, 0, 0, 1);
        long base = alloc_count.load();
        RayPtr tr = r.transform(m);
        long delta = alloc_count.load() - base;
        check(delta == 1, "transform(Matrix4) allocates exactly one Ray");
        check(nearly(tr->ox, 11.0f) && nearly(tr->oy, 22.0f) && nearly(tr->oz, 33.0f),
              "transform translates origin");
        check(nearly(tr->dx, 0.0f) && nearly(tr->dy, 0.0f) && nearly(tr->dz, 1.0f),
              "transform leaves direction unchanged (no rotation)");
    }

    // Aggregate alloc-fidelity check.
    {
        Ray r(0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
        r.setMax(2.0f);
        auto out = std::make_shared<Point3>();
        const int N = 32;

        long base = alloc_count.load();
        for (int i = 0; i < N; ++i) {
            r.getPoint(out);
        }
        long delta = alloc_count.load() - base;
        check(delta == 0, "N*getPoint(out) allocates 0");

        long base2 = alloc_count.load();
        for (int i = 0; i < N; ++i) {
            Vector3Ptr d = r.getDirection();
            (void)d;
        }
        long delta2 = alloc_count.load() - base2;
        check(delta2 == N, "N*getDirection() allocates N");
    }

    track_allocs = 0;

    std::fprintf(stderr, "Ray alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d Ray failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All Ray tests passed\n");
    return 0;
}

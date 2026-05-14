#include "math/point2.hpp"
#include "alloc_track.hpp"

#include <cmath>
#include <cstdio>

using org::sunflow::math::Point2;
using org::sunflow::Point2Ptr;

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
        Point2 p(3.0f, 4.0f);
        check(nearly(p.x, 3.0f) && nearly(p.y, 4.0f), "two-arg ctor");
    }
    {
        Point2 p;
        check(nearly(p.x, 0.0f) && nearly(p.y, 0.0f), "default ctor zero-init");
    }
    {
        Point2 a(1.0f, 2.0f);
        Point2 b(a);
        check(nearly(b.x, 1.0f) && nearly(b.y, 2.0f), "copy ctor");
    }
    {
        Point2 p;
        Point2& r = p.set(5.0f, 6.0f);
        check(&r == &p, "set(x,y) returns *this");
        check(nearly(p.x, 5.0f) && nearly(p.y, 6.0f), "set(x,y) updates fields");
    }
    {
        Point2 a(7.0f, 8.0f);
        Point2 b;
        Point2& r = b.set(a);
        check(&r == &b, "set(Point2) returns *this");
        check(nearly(b.x, 7.0f) && nearly(b.y, 8.0f), "set(Point2) copies");
    }

    // ---- allocation behavior ----------------------------------------------
    track_allocs = 1;

    // Stack-local Point2 should not call operator new.
    long base1 = alloc_count.load();
    {
        Point2 p(1.0f, 2.0f);
        Point2 q;
        q.set(3.0f, 4.0f);
        q.set(p);
        (void)p; (void)q;
    }
    long delta1 = alloc_count.load() - base1;
    check(delta1 == 0, "stack-local Point2 + set() do not allocate");

    // make_shared<Point2> should increment alloc_count.
    long base2 = alloc_count.load();
    auto sp = std::make_shared<Point2>(9.0f, 10.0f);
    long delta2 = alloc_count.load() - base2;
    check(delta2 >= 1, "make_shared<Point2> allocates");
    check(nearly(sp->x, 9.0f) && nearly(sp->y, 10.0f), "make_shared<Point2> fields");

    track_allocs = 0;

    std::fprintf(stderr, "Point2 alloc-stats:\n");
    print_alloc_stats(stderr);

    if (failures) {
        std::fprintf(stderr, "%d Point2 failures\n", failures);
        return 1;
    }
    std::fprintf(stderr, "All Point2 tests passed\n");
    return 0;
}

#include "math/bounding_box.hpp"
#include "math/matrix4.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using org::sunflow::math::BoundingBox;
using org::sunflow::math::Matrix4;
using org::sunflow::math::Point3;

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static bool nearly(float a, float b, float eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}

int main() {
    {
        BoundingBox box;
        require(box.isEmpty(), "default box starts empty");
        box.include(1.0f, 2.0f, 3.0f);
        box.include(-1.0f, 4.0f, 2.0f);
        require(!box.isEmpty(), "included box is non-empty");
        require(nearly(box.getMinimum().x, -1.0f), "minimum x");
        require(nearly(box.getMinimum().y, 2.0f), "minimum y");
        require(nearly(box.getMinimum().z, 2.0f), "minimum z");
        require(nearly(box.getMaximum().x, 1.0f), "maximum x");
        require(nearly(box.getMaximum().y, 4.0f), "maximum y");
        require(nearly(box.getMaximum().z, 3.0f), "maximum z");
        require(box.contains(Point3(0.0f, 3.0f, 2.5f)), "contains point");
        require(!box.contains(Point3(2.0f, 3.0f, 2.5f)), "excludes point");
    }

    {
        BoundingBox box(1.0f);
        auto center = box.getCenter();
        auto corner = box.getCorner(7);
        auto extents = box.getExtents();
        require(nearly(center->x, 0.0f) && nearly(center->y, 0.0f) &&
                nearly(center->z, 0.0f), "center");
        require(nearly(corner->x, 1.0f) && nearly(corner->y, 1.0f) &&
                nearly(corner->z, 1.0f), "corner 7");
        require(nearly(extents->x, 2.0f) && nearly(extents->y, 2.0f) &&
                nearly(extents->z, 2.0f), "extents");
        require(nearly(box.getArea(), 24.0f), "area");
        require(nearly(box.getVolume(), 8.0f), "volume");
    }

    {
        BoundingBox a(0.0f, 0.0f, 0.0f);
        a.include(2.0f, 2.0f, 2.0f);
        BoundingBox b(1.0f, 1.0f, 1.0f);
        b.include(3.0f, 3.0f, 3.0f);
        BoundingBox c(4.0f, 4.0f, 4.0f);
        c.include(5.0f, 5.0f, 5.0f);
        require(a.intersects(b), "intersects overlapping box");
        require(!a.intersects(c), "does not intersect disjoint box");
        a.include(c);
        require(a.contains(5.0f, 5.0f, 5.0f), "include box");
    }

    {
        BoundingBox box(1.0f);
        auto moved = Matrix4::translation(2.0f, 3.0f, 4.0f)->transform(box);
        require(nearly(moved->getMinimum().x, 1.0f), "transformed min x");
        require(nearly(moved->getMinimum().y, 2.0f), "transformed min y");
        require(nearly(moved->getMinimum().z, 3.0f), "transformed min z");
        require(nearly(moved->getMaximum().x, 3.0f), "transformed max x");
        require(nearly(moved->getMaximum().y, 4.0f), "transformed max y");
        require(nearly(moved->getMaximum().z, 5.0f), "transformed max z");
    }

    {
        BoundingBox box(1.0f);
        box.enlargeUlps();
        require(box.getMinimum().x < -1.0f, "enlarge min");
        require(box.getMaximum().x > 1.0f, "enlarge max");
        require(box.toString() == "(-1.00, -1.00, -1.00) to (1.00, 1.00, 1.00)",
                "toString rounds to two decimals");
    }

    return 0;
}

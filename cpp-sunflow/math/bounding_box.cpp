#include "bounding_box.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>

namespace org { namespace sunflow { namespace math {

BoundingBox::BoundingBox()
    : minimum(std::numeric_limits<float>::infinity(),
              std::numeric_limits<float>::infinity(),
              std::numeric_limits<float>::infinity()),
      maximum(-std::numeric_limits<float>::infinity(),
              -std::numeric_limits<float>::infinity(),
              -std::numeric_limits<float>::infinity()) {}

BoundingBox::BoundingBox(const BoundingBox& b)
    : minimum(b.minimum), maximum(b.maximum) {}

BoundingBox::BoundingBox(const Point3& p)
    : BoundingBox(p.x, p.y, p.z) {}

BoundingBox::BoundingBox(float x, float y, float z)
    : minimum(x, y, z), maximum(x, y, z) {}

BoundingBox::BoundingBox(float size)
    : minimum(-size, -size, -size), maximum(size, size, size) {}

Point3& BoundingBox::getMinimum() { return minimum; }
const Point3& BoundingBox::getMinimum() const { return minimum; }
Point3& BoundingBox::getMaximum() { return maximum; }
const Point3& BoundingBox::getMaximum() const { return maximum; }

Point3Ptr BoundingBox::getCenter() const {
    return Point3::mid(minimum, maximum, std::make_shared<Point3>());
}

Point3Ptr BoundingBox::getCorner(int i) const {
    float x = (i & 1) == 0 ? minimum.x : maximum.x;
    float y = (i & 2) == 0 ? minimum.y : maximum.y;
    float z = (i & 4) == 0 ? minimum.z : maximum.z;
    return std::make_shared<Point3>(x, y, z);
}

float BoundingBox::getBound(int i) const {
    switch (i) {
        case 0: return minimum.x;
        case 1: return maximum.x;
        case 2: return minimum.y;
        case 3: return maximum.y;
        case 4: return minimum.z;
        case 5: return maximum.z;
        default: return 0.0f;
    }
}

Vector3Ptr BoundingBox::getExtents() const {
    return Point3::sub(maximum, minimum, std::make_shared<Vector3>());
}

float BoundingBox::getArea() const {
    Vector3Ptr w = getExtents();
    float ax = std::max(w->x, 0.0f);
    float ay = std::max(w->y, 0.0f);
    float az = std::max(w->z, 0.0f);
    return 2.0f * (ax * ay + ay * az + az * ax);
}

float BoundingBox::getVolume() const {
    Vector3Ptr w = getExtents();
    float ax = std::max(w->x, 0.0f);
    float ay = std::max(w->y, 0.0f);
    float az = std::max(w->z, 0.0f);
    return ax * ay * az;
}

static float ulp(float x) {
    float next = std::nextafterf(x, std::numeric_limits<float>::infinity());
    return std::fabs(next - x);
}

void BoundingBox::enlargeUlps() {
    constexpr float eps = 0.0001f;
    minimum.x -= std::max(eps, ulp(minimum.x));
    minimum.y -= std::max(eps, ulp(minimum.y));
    minimum.z -= std::max(eps, ulp(minimum.z));
    maximum.x += std::max(eps, ulp(maximum.x));
    maximum.y += std::max(eps, ulp(maximum.y));
    maximum.z += std::max(eps, ulp(maximum.z));
}

bool BoundingBox::isEmpty() const {
    return maximum.x < minimum.x || maximum.y < minimum.y || maximum.z < minimum.z;
}

bool BoundingBox::intersects(const BoundingBox* b) const {
    return b != nullptr && intersects(*b);
}

bool BoundingBox::intersects(const BoundingBox& b) const {
    return minimum.x <= b.maximum.x && maximum.x >= b.minimum.x &&
           minimum.y <= b.maximum.y && maximum.y >= b.minimum.y &&
           minimum.z <= b.maximum.z && maximum.z >= b.minimum.z;
}

bool BoundingBox::contains(const Point3* p) const {
    return p != nullptr && contains(*p);
}

bool BoundingBox::contains(const Point3& p) const {
    return contains(p.x, p.y, p.z);
}

bool BoundingBox::contains(float x, float y, float z) const {
    return x >= minimum.x && x <= maximum.x &&
           y >= minimum.y && y <= maximum.y &&
           z >= minimum.z && z <= maximum.z;
}

void BoundingBox::include(const Point3* p) {
    if (p != nullptr) include(*p);
}

void BoundingBox::include(const Point3& p) {
    include(p.x, p.y, p.z);
}

void BoundingBox::include(float x, float y, float z) {
    if (x < minimum.x) minimum.x = x;
    if (x > maximum.x) maximum.x = x;
    if (y < minimum.y) minimum.y = y;
    if (y > maximum.y) maximum.y = y;
    if (z < minimum.z) minimum.z = z;
    if (z > maximum.z) maximum.z = z;
}

void BoundingBox::include(const BoundingBox* b) {
    if (b != nullptr) include(*b);
}

void BoundingBox::include(const BoundingBox& b) {
    include(b.minimum);
    include(b.maximum);
}

std::string BoundingBox::toString() const {
    char buf[128];
    std::snprintf(buf, sizeof(buf),
                  "(%.2f, %.2f, %.2f) to (%.2f, %.2f, %.2f)",
                  minimum.x, minimum.y, minimum.z,
                  maximum.x, maximum.y, maximum.z);
    return std::string(buf);
}

}}}  // namespace org::sunflow::math

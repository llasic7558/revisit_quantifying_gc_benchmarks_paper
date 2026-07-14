#include "ray.hpp"

#include "../math/matrix4.hpp"

#include <cmath>
#include <limits>

namespace org { namespace sunflow { namespace core {

const float Ray::EPSILON = 0.0f;

Ray::Ray()
    : ox(0.0f), oy(0.0f), oz(0.0f),
      dx(0.0f), dy(0.0f), dz(0.0f),
      tMin(0.0f), tMax(0.0f) {}

Ray::Ray(float ox_, float oy_, float oz_, float dx_, float dy_, float dz_)
    : ox(ox_), oy(oy_), oz(oz_),
      dx(dx_), dy(dy_), dz(dz_),
      tMin(0.0f), tMax(std::numeric_limits<float>::infinity()) {
    // Java's Ray(float×6) normalizes direction in-place via primitive math.
    float n = 1.0f / static_cast<float>(
        std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
    dx *= n; dy *= n; dz *= n;
}

Ray::Ray(const math::Point3& origin, const math::Vector3& direction)
    : ox(origin.x), oy(origin.y), oz(origin.z),
      dx(direction.x), dy(direction.y), dz(direction.z),
      tMin(EPSILON),
      tMax(std::numeric_limits<float>::infinity()) {
    // Normalize direction in-place via primitive math — mirrors Java's
    // Ray(Point3, Vector3) ctor, which does NOT call Vector3.normalize()
    // (that would allocate).
    float n = 1.0f / static_cast<float>(
        std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
    dx *= n;
    dy *= n;
    dz *= n;
}

Ray::Ray(const math::Point3& a, const math::Point3& b)
    : ox(a.x), oy(a.y), oz(a.z),
      dx(b.x - a.x), dy(b.y - a.y), dz(b.z - a.z),
      tMin(EPSILON), tMax(0.0f) {
    float n = static_cast<float>(
        std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
    float in = 1.0f / n;
    dx *= in;
    dy *= in;
    dz *= in;
    tMax = n - EPSILON;
}

RayPtr Ray::transform(const math::Matrix4& m) const {
    auto r = std::make_shared<Ray>();
    r->ox = m.transformPX(ox, oy, oz);
    r->oy = m.transformPY(ox, oy, oz);
    r->oz = m.transformPZ(ox, oy, oz);
    r->dx = m.transformVX(dx, dy, dz);
    r->dy = m.transformVY(dx, dy, dz);
    r->dz = m.transformVZ(dx, dy, dz);
    r->tMin = tMin;
    r->tMax = tMax;
    return r;
}

void Ray::normalize() {
    float n = 1.0f / static_cast<float>(
        std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz)));
    dx *= n;
    dy *= n;
    dz *= n;
}

float Ray::getMin() const { return tMin; }
float Ray::getMax() const { return tMax; }

Vector3Ptr Ray::getDirection() const {
    return std::make_shared<math::Vector3>(dx, dy, dz);
}

bool Ray::isInside(float t) const {
    return (t > tMin) && (t < tMax);
}

Point3Ptr Ray::getPoint(Point3Ptr dest) const {
    dest->x = ox + tMax * dx;
    dest->y = oy + tMax * dy;
    dest->z = oz + tMax * dz;
    return dest;
}

float Ray::dot(const math::Vector3& v) const {
    return dx * v.x + dy * v.y + dz * v.z;
}

float Ray::dot(float vx, float vy, float vz) const {
    return dx * vx + dy * vy + dz * vz;
}

void Ray::setMax(float t) {
    tMax = t;
}

}}}  // namespace org::sunflow::core

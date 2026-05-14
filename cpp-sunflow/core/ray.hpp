#ifndef CPP_SUNFLOW_CORE_RAY_HPP
#define CPP_SUNFLOW_CORE_RAY_HPP

#include "../sunflow_types.hpp"
#include "../math/point3.hpp"
#include "../math/vector3.hpp"

namespace org { namespace sunflow { namespace math {
// Forward declaration only — Matrix4 is not ported in Phase 2.
// Ray::transform takes it by const-ref but does not access any fields.
class Matrix4;
}}}

namespace org { namespace sunflow { namespace core {

// Mirrors org.sunflow.core.Ray.
//
// Public ox/oy/oz/dx/dy/dz fields like the Java original. tMin and tMax are
// private in Java; we keep them private here as well. Constructors that take
// only primitive math NEVER allocate — direction is normalized in-place
// without going through Vector3::normalize() (which would allocate).
class Ray {
public:
    float ox, oy, oz;
    float dx, dy, dz;

    static const float EPSILON;

    Ray();  // private in Java; exposed here for parity with default-construct sites.
    Ray(float ox_, float oy_, float oz_, float dx_, float dy_, float dz_);

    // Origin + direction. Normalizes direction in-place using primitive math
    // (no Vector3 allocation). tMin = EPSILON, tMax = +infinity.
    Ray(const math::Point3& origin, const math::Vector3& direction);

    // Two-point constructor. Direction = (b - a) normalized; tMin = EPSILON,
    // tMax = ||b - a|| - EPSILON. No allocation.
    Ray(const math::Point3& a, const math::Point3& b);

    // Allocates exactly one new Ray (allocation-fidelity matches Java).
    RayPtr transform(const math::Matrix4& m) const;

    // In-place normalization of direction. No allocation.
    void normalize();

    float getMin() const;
    float getMax() const;

    // Allocates a new Vector3 holding (dx, dy, dz).
    Vector3Ptr getDirection() const;

    bool isInside(float t) const;

    // Writes into the provided Point3Ptr and returns it. No allocation.
    Point3Ptr getPoint(Point3Ptr dest) const;

    float dot(const math::Vector3& v) const;
    float dot(float vx, float vy, float vz) const;

    void setMax(float t);

private:
    float tMin, tMax;
};

}}}  // namespace org::sunflow::core

#endif

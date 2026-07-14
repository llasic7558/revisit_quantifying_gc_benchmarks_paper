#ifndef CPP_SUNFLOW_MATH_POINT3_HPP
#define CPP_SUNFLOW_MATH_POINT3_HPP

#include "../sunflow_types.hpp"
#include "vector3.hpp"

namespace org { namespace sunflow { namespace math {

// Mirrors org.sunflow.math.Point3.
class Point3 {
public:
    float x, y, z;

    Point3();
    Point3(float x_, float y_, float z_);
    Point3(const Point3& other);
    Point3& operator=(const Point3& other);

    float distanceTo(const Point3& p) const;
    float distanceTo(float px, float py, float pz) const;
    float distanceToSquared(const Point3& p) const;

    Point3& set(float x_, float y_, float z_);
    Point3& set(const Point3& other);

    // Static helpers.
    static Point3Ptr  add(const Point3& p, const Vector3& v, Point3Ptr out);
    static Vector3Ptr sub(const Point3& a, const Point3& b, Vector3Ptr out);
    static Point3Ptr  mid(const Point3& a, const Point3& b, Point3Ptr out);

    // 3-arg normal allocates a new Vector3; 4-arg writes into out.
    static Vector3Ptr normal(const Point3& a, const Point3& b, const Point3& c);
    static Vector3Ptr normal(const Point3& a, const Point3& b, const Point3& c,
                             Vector3Ptr out);
};

}}}  // namespace org::sunflow::math

#endif

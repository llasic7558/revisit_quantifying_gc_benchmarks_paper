#ifndef CPP_SUNFLOW_MATH_VECTOR3_HPP
#define CPP_SUNFLOW_MATH_VECTOR3_HPP

#include "../sunflow_types.hpp"

namespace org { namespace sunflow { namespace math {

// Mirrors org.sunflow.math.Vector3.
//
// Public x/y/z fields like the Java original. Methods that return a Vector3
// in Java without an out-param overload allocate via std::make_shared<Vector3>;
// out-param overloads write through and return the existing Vector3Ptr.
class Vector3 {
public:
    float x, y, z;

    Vector3();
    Vector3(float x_, float y_, float z_);
    Vector3(const Vector3& other);
    Vector3& operator=(const Vector3& other);

    // Length / squared length.
    float length() const;
    float lengthSquared() const;

    // Negate. The no-arg overload mutates this vector and returns *this;
    // the out-param overload writes into *out and returns out.
    Vector3& negate();
    static Vector3Ptr negate(const Vector3& in, Vector3Ptr out);

    // Scalar multiply. The no-arg overload mutates this vector.
    Vector3& mul(float s);
    static Vector3Ptr mul(const Vector3& in, float s, Vector3Ptr out);

    // Scalar divide. The no-arg overload mutates this vector.
    Vector3& div(float s);
    static Vector3Ptr div(const Vector3& in, float s, Vector3Ptr out);

    // Normalize in place; returns the previous length (mirrors Java's
    // normalizeLength()).
    float normalizeLength();

    // Normalize. The no-arg overload mutates this vector.
    Vector3& normalize();
    static Vector3Ptr normalize(const Vector3& in, Vector3Ptr out);

    // Setters return *this (no allocation).
    Vector3& set(float x_, float y_, float z_);
    Vector3& set(const Vector3& other);

    // Three-arg dot is a convenience: this . (a, b, c).
    float dot(float bx, float by, float bz) const;

    // Static helpers — allocate-free, write into 'out'.
    static float       dot(const Vector3& a, const Vector3& b);
    static Vector3Ptr  add(const Vector3& a, const Vector3& b, Vector3Ptr out);
    static Vector3Ptr  sub(const Vector3& a, const Vector3& b, Vector3Ptr out);
    static Vector3Ptr  cross(const Vector3& a, const Vector3& b, Vector3Ptr out);
};

}}}  // namespace org::sunflow::math

#endif

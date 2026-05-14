#include "vector3.hpp"
#include <cmath>

namespace org { namespace sunflow { namespace math {

Vector3::Vector3() : x(0.0f), y(0.0f), z(0.0f) {}
Vector3::Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
Vector3::Vector3(const Vector3& other) : x(other.x), y(other.y), z(other.z) {}

float Vector3::length() const {
    return std::sqrt(x*x + y*y + z*z);
}
float Vector3::lengthSquared() const {
    return x*x + y*y + z*z;
}

Vector3Ptr Vector3::negate() const {
    return std::make_shared<Vector3>(-x, -y, -z);
}
Vector3Ptr Vector3::negate(const Vector3& in, Vector3Ptr out) {
    out->x = -in.x;
    out->y = -in.y;
    out->z = -in.z;
    return out;
}

Vector3Ptr Vector3::mul(float s) const {
    return std::make_shared<Vector3>(x * s, y * s, z * s);
}
Vector3Ptr Vector3::mul(const Vector3& in, float s, Vector3Ptr out) {
    out->x = in.x * s;
    out->y = in.y * s;
    out->z = in.z * s;
    return out;
}

Vector3Ptr Vector3::div(float s) const {
    return std::make_shared<Vector3>(x / s, y / s, z / s);
}
Vector3Ptr Vector3::div(const Vector3& in, float s, Vector3Ptr out) {
    out->x = in.x / s;
    out->y = in.y / s;
    out->z = in.z / s;
    return out;
}

float Vector3::normalizeLength() {
    float lenSq = x*x + y*y + z*z;
    float len = std::sqrt(lenSq);
    if (len > 0.0f) {
        float inv = 1.0f / len;
        x *= inv;
        y *= inv;
        z *= inv;
    }
    return len;
}

Vector3Ptr Vector3::normalize() const {
    float lenSq = x*x + y*y + z*z;
    float len = std::sqrt(lenSq);
    if (len > 0.0f) {
        float inv = 1.0f / len;
        return std::make_shared<Vector3>(x * inv, y * inv, z * inv);
    }
    return std::make_shared<Vector3>(x, y, z);
}
Vector3Ptr Vector3::normalize(const Vector3& in, Vector3Ptr out) {
    float lenSq = in.x*in.x + in.y*in.y + in.z*in.z;
    float len = std::sqrt(lenSq);
    if (len > 0.0f) {
        float inv = 1.0f / len;
        out->x = in.x * inv;
        out->y = in.y * inv;
        out->z = in.z * inv;
    } else {
        out->x = in.x;
        out->y = in.y;
        out->z = in.z;
    }
    return out;
}

Vector3& Vector3::set(float x_, float y_, float z_) {
    x = x_; y = y_; z = z_;
    return *this;
}
Vector3& Vector3::set(const Vector3& other) {
    x = other.x; y = other.y; z = other.z;
    return *this;
}

float Vector3::dot(float bx, float by, float bz) const {
    return x*bx + y*by + z*bz;
}
float Vector3::dot(const Vector3& a, const Vector3& b) {
    return a.x*b.x + a.y*b.y + a.z*b.z;
}

Vector3Ptr Vector3::add(const Vector3& a, const Vector3& b, Vector3Ptr out) {
    out->x = a.x + b.x;
    out->y = a.y + b.y;
    out->z = a.z + b.z;
    return out;
}
Vector3Ptr Vector3::sub(const Vector3& a, const Vector3& b, Vector3Ptr out) {
    out->x = a.x - b.x;
    out->y = a.y - b.y;
    out->z = a.z - b.z;
    return out;
}
Vector3Ptr Vector3::cross(const Vector3& a, const Vector3& b, Vector3Ptr out) {
    // Out-param may alias a or b in Java; compute into temporaries first.
    float cx = a.y * b.z - a.z * b.y;
    float cy = a.z * b.x - a.x * b.z;
    float cz = a.x * b.y - a.y * b.x;
    out->x = cx;
    out->y = cy;
    out->z = cz;
    return out;
}

}}}  // namespace org::sunflow::math

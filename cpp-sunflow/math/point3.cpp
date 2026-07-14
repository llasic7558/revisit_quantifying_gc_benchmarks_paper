#include "point3.hpp"
#include <cmath>

namespace org { namespace sunflow { namespace math {

Point3::Point3() : x(0.0f), y(0.0f), z(0.0f) {}
Point3::Point3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
Point3::Point3(const Point3& other) : x(other.x), y(other.y), z(other.z) {}

Point3& Point3::operator=(const Point3& other) {
    if (this != &other) {
        x = other.x;
        y = other.y;
        z = other.z;
    }
    return *this;
}

float Point3::distanceTo(const Point3& p) const {
    float dx = x - p.x, dy = y - p.y, dz = z - p.z;
    return std::sqrt(dx*dx + dy*dy + dz*dz);
}
float Point3::distanceTo(float px, float py, float pz) const {
    float dx = x - px, dy = y - py, dz = z - pz;
    return std::sqrt(dx*dx + dy*dy + dz*dz);
}
float Point3::distanceToSquared(const Point3& p) const {
    float dx = x - p.x, dy = y - p.y, dz = z - p.z;
    return dx*dx + dy*dy + dz*dz;
}

Point3& Point3::set(float x_, float y_, float z_) {
    x = x_; y = y_; z = z_;
    return *this;
}
Point3& Point3::set(const Point3& other) {
    x = other.x; y = other.y; z = other.z;
    return *this;
}

Point3Ptr Point3::add(const Point3& p, const Vector3& v, Point3Ptr out) {
    out->x = p.x + v.x;
    out->y = p.y + v.y;
    out->z = p.z + v.z;
    return out;
}
Vector3Ptr Point3::sub(const Point3& a, const Point3& b, Vector3Ptr out) {
    out->x = a.x - b.x;
    out->y = a.y - b.y;
    out->z = a.z - b.z;
    return out;
}
Point3Ptr Point3::mid(const Point3& a, const Point3& b, Point3Ptr out) {
    out->x = 0.5f * (a.x + b.x);
    out->y = 0.5f * (a.y + b.y);
    out->z = 0.5f * (a.z + b.z);
    return out;
}

Vector3Ptr Point3::normal(const Point3& a, const Point3& b, const Point3& c) {
    // (b - a) x (c - a)
    float ex = b.x - a.x, ey = b.y - a.y, ez = b.z - a.z;
    float fx = c.x - a.x, fy = c.y - a.y, fz = c.z - a.z;
    float nx = ey * fz - ez * fy;
    float ny = ez * fx - ex * fz;
    float nz = ex * fy - ey * fx;
    return std::make_shared<Vector3>(nx, ny, nz);
}
Vector3Ptr Point3::normal(const Point3& a, const Point3& b, const Point3& c,
                          Vector3Ptr out) {
    float ex = b.x - a.x, ey = b.y - a.y, ez = b.z - a.z;
    float fx = c.x - a.x, fy = c.y - a.y, fz = c.z - a.z;
    out->x = ey * fz - ez * fy;
    out->y = ez * fx - ex * fz;
    out->z = ex * fy - ey * fx;
    return out;
}

}}}  // namespace org::sunflow::math

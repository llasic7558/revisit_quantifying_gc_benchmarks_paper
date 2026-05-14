#include "ortho_normal_basis.hpp"
#include <cmath>

namespace org { namespace sunflow { namespace math {

OrthoNormalBasis::OrthoNormalBasis()
    : u(std::make_shared<Vector3>(1.0f, 0.0f, 0.0f)),
      v(std::make_shared<Vector3>(0.0f, 1.0f, 0.0f)),
      w(std::make_shared<Vector3>(0.0f, 0.0f, 1.0f)) {}

OrthoNormalBasisPtr OrthoNormalBasis::makeFromW(const Vector3& wIn) {
    auto onb = std::make_shared<OrthoNormalBasis>();
    // Normalize W.
    Vector3::normalize(wIn, onb->w);
    // Build U as a vector orthogonal to W. Pick the smallest component of
    // |W| as the "least dominant" axis (standard trick for stable bases).
    float ax = std::fabs(onb->w->x);
    float ay = std::fabs(onb->w->y);
    float az = std::fabs(onb->w->z);
    Vector3 axis;
    if (ax <= ay && ax <= az)      axis.set(1.0f, 0.0f, 0.0f);
    else if (ay <= ax && ay <= az) axis.set(0.0f, 1.0f, 0.0f);
    else                           axis.set(0.0f, 0.0f, 1.0f);
    // U = normalize(axis x W)
    Vector3::cross(axis, *onb->w, onb->u);
    Vector3::normalize(*onb->u, onb->u);
    // V = W x U (already unit length given U,W are orthonormal)
    Vector3::cross(*onb->w, *onb->u, onb->v);
    return onb;
}

OrthoNormalBasisPtr OrthoNormalBasis::makeFromWV(const Vector3& wIn,
                                                  const Vector3& vIn) {
    auto onb = std::make_shared<OrthoNormalBasis>();
    Vector3::normalize(wIn, onb->w);
    // U = normalize(V_hint x W)
    Vector3::cross(vIn, *onb->w, onb->u);
    Vector3::normalize(*onb->u, onb->u);
    // V = W x U
    Vector3::cross(*onb->w, *onb->u, onb->v);
    return onb;
}

Vector3Ptr OrthoNormalBasis::transform(const Vector3& a) const {
    auto out = std::make_shared<Vector3>();
    return transform(a, out);
}
Vector3Ptr OrthoNormalBasis::transform(const Vector3& a, Vector3Ptr out) const {
    // Local -> world: a.x * u + a.y * v + a.z * w
    out->x = a.x * u->x + a.y * v->x + a.z * w->x;
    out->y = a.x * u->y + a.y * v->y + a.z * w->y;
    out->z = a.x * u->z + a.y * v->z + a.z * w->z;
    return out;
}

Vector3Ptr OrthoNormalBasis::untransform(const Vector3& a) const {
    auto out = std::make_shared<Vector3>();
    return untransform(a, out);
}
Vector3Ptr OrthoNormalBasis::untransform(const Vector3& a, Vector3Ptr out) const {
    // World -> local: dot with each basis vector.
    out->x = Vector3::dot(a, *u);
    out->y = Vector3::dot(a, *v);
    out->z = Vector3::dot(a, *w);
    return out;
}

}}}  // namespace org::sunflow::math

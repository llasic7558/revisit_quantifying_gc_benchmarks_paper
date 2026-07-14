#include "ortho_normal_basis.hpp"
#include <cmath>

namespace org { namespace sunflow { namespace math {

OrthoNormalBasis::OrthoNormalBasis()
    : u(std::make_shared<Vector3>(1.0f, 0.0f, 0.0f)),
      v(std::make_shared<Vector3>(0.0f, 1.0f, 0.0f)),
      w(std::make_shared<Vector3>(0.0f, 0.0f, 1.0f)) {}

OrthoNormalBasisPtr OrthoNormalBasis::makeFromW(const Vector3& wIn) {
    auto onb = std::make_shared<OrthoNormalBasis>();
    Vector3::normalize(wIn, onb->w);
    float ax = std::fabs(onb->w->x);
    float ay = std::fabs(onb->w->y);
    float az = std::fabs(onb->w->z);
    if (ax < ay && ax < az) {
        onb->v->set(0.0f, onb->w->z, -onb->w->y);
    } else if (ay < az) {
        onb->v->set(onb->w->z, 0.0f, -onb->w->x);
    } else {
        onb->v->set(onb->w->y, -onb->w->x, 0.0f);
    }
    onb->v->normalize();
    Vector3::cross(*onb->v, *onb->w, onb->u);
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

void OrthoNormalBasis::flipU() {
    u->x = -u->x;
    u->y = -u->y;
    u->z = -u->z;
}

void OrthoNormalBasis::flipV() {
    v->x = -v->x;
    v->y = -v->y;
    v->z = -v->z;
}

void OrthoNormalBasis::flipW() {
    w->x = -w->x;
    w->y = -w->y;
    w->z = -w->z;
}

}}}  // namespace org::sunflow::math

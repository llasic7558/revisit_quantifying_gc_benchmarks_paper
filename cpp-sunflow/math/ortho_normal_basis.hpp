#ifndef CPP_SUNFLOW_MATH_ORTHO_NORMAL_BASIS_HPP
#define CPP_SUNFLOW_MATH_ORTHO_NORMAL_BASIS_HPP

#include "../sunflow_types.hpp"
#include "vector3.hpp"

namespace org { namespace sunflow { namespace math {

// Mirrors org.sunflow.math.OrthoNormalBasis. Holds three orthonormal axes
// (u, v, w) as Vector3 objects. Java's makeFromW / makeFromWV allocate the
// new basis (and its three Vector3 members) on the heap; we mirror that with
// std::make_shared<OrthoNormalBasis>() and per-field std::make_shared<Vector3>.
class OrthoNormalBasis {
public:
    Vector3Ptr u, v, w;

    OrthoNormalBasis();

    // Build a basis from a given W axis. Java: "public static OrthoNormalBasis
    // makeFromW(Vector3)". Allocates a new basis.
    static OrthoNormalBasisPtr makeFromW(const Vector3& w);

    // Build a basis from W and a hint V. The W axis is normalized; V is
    // re-orthogonalized via Gram–Schmidt.
    static OrthoNormalBasisPtr makeFromWV(const Vector3& w, const Vector3& v);

    // Transform a vector from local (u,v,w) basis to world. No-arg overload
    // allocates; out-param overload writes through.
    Vector3Ptr transform(const Vector3& a) const;
    Vector3Ptr transform(const Vector3& a, Vector3Ptr out) const;

    // Inverse transform: world -> local basis coords.
    Vector3Ptr untransform(const Vector3& a) const;
    Vector3Ptr untransform(const Vector3& a, Vector3Ptr out) const;

    // In-place axis flips used by ShadingState::faceforward.
    void flipU();
    void flipV();
    void flipW();
};

}}}  // namespace org::sunflow::math

#endif

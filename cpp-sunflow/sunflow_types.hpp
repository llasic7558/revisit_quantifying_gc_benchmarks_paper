#ifndef CPP_SUNFLOW_SUNFLOW_TYPES_HPP
#define CPP_SUNFLOW_SUNFLOW_TYPES_HPP

// Forward declarations and shared_ptr aliases for the cpp-sunflow port.
//
// Allocation-fidelity rationale: every Java method that returns a freshly
// constructed Vector3/Point3/Color/OrthoNormalBasis allocates a new object
// on the JVM heap. To mirror that exactly we use std::shared_ptr<T> created
// via std::make_shared<T>(...). Allocations are tracked by the global
// operator new interposer in cpp-common/alloc_track.hpp.
//
// "Out-param" overloads (e.g. Vector3::add(a, b, out)) write through a
// reference and return it without allocating, matching Java's optimized paths.

#include <memory>

namespace org { namespace sunflow {

namespace math {
class Vector3;
class Point3;
class Point2;
class OrthoNormalBasis;
class Matrix4;
class BoundingBox;  // not yet ported
}

namespace image {
class Color;
}

namespace core {
class Ray;
class IntersectionState;  // pooled per-thread; no Ptr alias by design.
class ShadingState;
}

using Vector3Ptr          = std::shared_ptr<math::Vector3>;
using Point3Ptr           = std::shared_ptr<math::Point3>;
using Point2Ptr           = std::shared_ptr<math::Point2>;
using BoundingBoxPtr      = std::shared_ptr<math::BoundingBox>;
using ColorPtr            = std::shared_ptr<image::Color>;
using OrthoNormalBasisPtr = std::shared_ptr<math::OrthoNormalBasis>;
using Matrix4Ptr          = std::shared_ptr<math::Matrix4>;
using RayPtr              = std::shared_ptr<core::Ray>;
using ShadingStatePtr     = std::shared_ptr<core::ShadingState>;

}}  // namespace org::sunflow

#endif

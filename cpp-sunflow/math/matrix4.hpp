#ifndef CPP_SUNFLOW_MATH_MATRIX4_HPP
#define CPP_SUNFLOW_MATH_MATRIX4_HPP

#include "../sunflow_types.hpp"

#include <array>
#include <memory>

namespace org { namespace sunflow { namespace math {

class Vector3;
class Point3;
class OrthoNormalBasis;
class BoundingBox;  // forward-decl only — not ported in Phase 3.

// Mirrors org.sunflow.math.Matrix4 — a 4x4 row-major affine transform.
//
// Java's m00..m33 fields are private and named m_<row><col>. We mirror that
// exactly: 16 private floats, accessed externally only through the public
// transform/multiply/inverse/etc methods (plus a tiny accessor for tests).
//
// Allocation fidelity: every Java method that allocates a fresh Matrix4 /
// Vector3 / Point3 / float[16] mirrors with std::make_shared on the C++ side.
class Matrix4 {
public:
    static const Matrix4 ZERO;
    static const Matrix4 IDENTITY;

    // Default ctor — all zeros.
    Matrix4();

    // 16-float ctor, in row-major order.
    Matrix4(float m00_, float m01_, float m02_, float m03_,
            float m10_, float m11_, float m12_, float m13_,
            float m20_, float m21_, float m22_, float m23_,
            float m30_, float m31_, float m32_, float m33_);

    // From a length-16 float array. rowMajor=true reads in natural order;
    // rowMajor=false reads as column-major (i.e. transposes during load).
    Matrix4(const float* arr, bool rowMajor);

    // Read-only accessor for tests / debugging.
    float at(int row, int col) const;

    // Allocates a new float[16] in row-major order. Mirrors Java's
    // float[]-returning method.
    std::shared_ptr<std::array<float, 16>> asRowMajor() const;
    // Same but column-major order.
    std::shared_ptr<std::array<float, 16>> asColMajor() const;

    float determinant() const;

    // Returns null (empty shared_ptr) if |det| < 1e-12, mirroring Java.
    std::shared_ptr<Matrix4> inverse() const;

    // Standard 4x4 row-major matmul. Allocates one new Matrix4.
    std::shared_ptr<Matrix4> multiply(const Matrix4& b) const;

    // BoundingBox is not ported in Phase 3; this is a stub returning empty.
    std::shared_ptr<BoundingBox> transform(const BoundingBox& bb) const;

    // Vector / point transforms — each allocates exactly one fresh object.
    std::shared_ptr<Vector3> transformV(const Vector3& a) const;
    std::shared_ptr<Vector3> transformTransposeV(const Vector3& a) const;
    std::shared_ptr<Point3>  transformP(const Point3& a) const;

    // Component-wise transforms. Pure math; no allocation.
    float transformVX(float x, float y, float z) const;
    float transformVY(float x, float y, float z) const;
    float transformVZ(float x, float y, float z) const;
    float transformTransposeVX(float x, float y, float z) const;
    float transformTransposeVY(float x, float y, float z) const;
    float transformTransposeVZ(float x, float y, float z) const;
    float transformPX(float x, float y, float z) const;
    float transformPY(float x, float y, float z) const;
    float transformPZ(float x, float y, float z) const;

    // Static factory methods. Each allocates exactly one Matrix4 (except
    // fromBasis, which mirrors Java's bytecode and allocates 1 Matrix4 +
    // 3 Vector3 = 4 objects).
    static std::shared_ptr<Matrix4> translation(float x, float y, float z);
    static std::shared_ptr<Matrix4> rotateX(float theta);
    static std::shared_ptr<Matrix4> rotateY(float theta);
    static std::shared_ptr<Matrix4> rotateZ(float theta);
    static std::shared_ptr<Matrix4> rotate(float x, float y, float z, float theta);
    static std::shared_ptr<Matrix4> scale(float s);
    static std::shared_ptr<Matrix4> scale(float sx, float sy, float sz);
    static std::shared_ptr<Matrix4> fromBasis(const OrthoNormalBasis& basis);
    static std::shared_ptr<Matrix4> blend(const Matrix4& a, const Matrix4& b, float t);

private:
    float m00, m01, m02, m03;
    float m10, m11, m12, m13;
    float m20, m21, m22, m23;
    float m30, m31, m32, m33;
};

}}}  // namespace org::sunflow::math

#endif

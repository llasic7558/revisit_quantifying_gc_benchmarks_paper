#include "matrix4.hpp"

#include "vector3.hpp"
#include "point3.hpp"
#include "ortho_normal_basis.hpp"
#include "bounding_box.hpp"

#include <cmath>

namespace org { namespace sunflow { namespace math {

// ---------------------------------------------------------------------------
// Constructors
// ---------------------------------------------------------------------------

Matrix4::Matrix4()
    : m00(0.0f), m01(0.0f), m02(0.0f), m03(0.0f),
      m10(0.0f), m11(0.0f), m12(0.0f), m13(0.0f),
      m20(0.0f), m21(0.0f), m22(0.0f), m23(0.0f),
      m30(0.0f), m31(0.0f), m32(0.0f), m33(0.0f) {}

Matrix4::Matrix4(float m00_, float m01_, float m02_, float m03_,
                 float m10_, float m11_, float m12_, float m13_,
                 float m20_, float m21_, float m22_, float m23_,
                 float m30_, float m31_, float m32_, float m33_)
    : m00(m00_), m01(m01_), m02(m02_), m03(m03_),
      m10(m10_), m11(m11_), m12(m12_), m13(m13_),
      m20(m20_), m21(m21_), m22(m22_), m23(m23_),
      m30(m30_), m31(m31_), m32(m32_), m33(m33_) {}

Matrix4::Matrix4(const float* arr, bool rowMajor) {
    if (rowMajor) {
        m00 = arr[0];  m01 = arr[1];  m02 = arr[2];  m03 = arr[3];
        m10 = arr[4];  m11 = arr[5];  m12 = arr[6];  m13 = arr[7];
        m20 = arr[8];  m21 = arr[9];  m22 = arr[10]; m23 = arr[11];
        m30 = arr[12]; m31 = arr[13]; m32 = arr[14]; m33 = arr[15];
    } else {
        // Column-major load: arr[col*4 + row].
        m00 = arr[0];  m01 = arr[4];  m02 = arr[8];  m03 = arr[12];
        m10 = arr[1];  m11 = arr[5];  m12 = arr[9];  m13 = arr[13];
        m20 = arr[2];  m21 = arr[6];  m22 = arr[10]; m23 = arr[14];
        m30 = arr[3];  m31 = arr[7];  m32 = arr[11]; m33 = arr[15];
    }
}

// ---------------------------------------------------------------------------
// Accessors
// ---------------------------------------------------------------------------

float Matrix4::at(int row, int col) const {
    // row*4 + col index into the conceptual row-major layout.
    switch (row * 4 + col) {
        case  0: return m00; case  1: return m01; case  2: return m02; case  3: return m03;
        case  4: return m10; case  5: return m11; case  6: return m12; case  7: return m13;
        case  8: return m20; case  9: return m21; case 10: return m22; case 11: return m23;
        case 12: return m30; case 13: return m31; case 14: return m32; case 15: return m33;
    }
    return 0.0f;
}

std::shared_ptr<std::array<float, 16>> Matrix4::asRowMajor() const {
    return std::make_shared<std::array<float, 16>>(std::array<float, 16>{
        m00, m01, m02, m03,
        m10, m11, m12, m13,
        m20, m21, m22, m23,
        m30, m31, m32, m33});
}

std::shared_ptr<std::array<float, 16>> Matrix4::asColMajor() const {
    return std::make_shared<std::array<float, 16>>(std::array<float, 16>{
        m00, m10, m20, m30,
        m01, m11, m21, m31,
        m02, m12, m22, m32,
        m03, m13, m23, m33});
}

// ---------------------------------------------------------------------------
// Determinant / inverse
// ---------------------------------------------------------------------------

// Helpers — mirrors the 12 subdeterminants computed by the Java bytecode.
float Matrix4::determinant() const {
    float s0 = m00 * m11 - m01 * m10;
    float s1 = m00 * m12 - m02 * m10;
    float s2 = m00 * m13 - m03 * m10;
    float s3 = m01 * m12 - m02 * m11;
    float s4 = m01 * m13 - m03 * m11;
    float s5 = m02 * m13 - m03 * m12;
    float c5 = m22 * m33 - m23 * m32;
    float c4 = m21 * m33 - m23 * m31;
    float c3 = m21 * m32 - m22 * m31;
    float c2 = m20 * m33 - m23 * m30;
    float c1 = m20 * m32 - m22 * m30;
    float c0 = m20 * m31 - m21 * m30;
    return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
}

std::shared_ptr<Matrix4> Matrix4::inverse() const {
    float s0 = m00 * m11 - m01 * m10;
    float s1 = m00 * m12 - m02 * m10;
    float s2 = m00 * m13 - m03 * m10;
    float s3 = m01 * m12 - m02 * m11;
    float s4 = m01 * m13 - m03 * m11;
    float s5 = m02 * m13 - m03 * m12;
    float c5 = m22 * m33 - m23 * m32;
    float c4 = m21 * m33 - m23 * m31;
    float c3 = m21 * m32 - m22 * m31;
    float c2 = m20 * m33 - m23 * m30;
    float c1 = m20 * m32 - m22 * m30;
    float c0 = m20 * m31 - m21 * m30;
    float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    if (std::fabs(det) < 1.0e-12f) {
        // Java returns null on singular; mirror with empty shared_ptr.
        return {};
    }
    float invDet = 1.0f / det;

    auto out = std::make_shared<Matrix4>();
    out->m00 = (m11 * c5 - m12 * c4 + m13 * c3) * invDet;
    out->m10 = (-m10 * c5 + m12 * c2 - m13 * c1) * invDet;
    out->m20 = (m10 * c4 - m11 * c2 + m13 * c0) * invDet;
    out->m30 = (-m10 * c3 + m11 * c1 - m12 * c0) * invDet;

    out->m01 = (-m01 * c5 + m02 * c4 - m03 * c3) * invDet;
    out->m11 = (m00 * c5 - m02 * c2 + m03 * c1) * invDet;
    out->m21 = (-m00 * c4 + m01 * c2 - m03 * c0) * invDet;
    out->m31 = (m00 * c3 - m01 * c1 + m02 * c0) * invDet;

    out->m02 = (m31 * s5 - m32 * s4 + m33 * s3) * invDet;
    out->m12 = (-m30 * s5 + m32 * s2 - m33 * s1) * invDet;
    out->m22 = (m30 * s4 - m31 * s2 + m33 * s0) * invDet;
    out->m32 = (-m30 * s3 + m31 * s1 - m32 * s0) * invDet;

    out->m03 = (-m21 * s5 + m22 * s4 - m23 * s3) * invDet;
    out->m13 = (m20 * s5 - m22 * s2 + m23 * s1) * invDet;
    out->m23 = (-m20 * s4 + m21 * s2 - m23 * s0) * invDet;
    out->m33 = (m20 * s3 - m21 * s1 + m22 * s0) * invDet;
    return out;
}

// ---------------------------------------------------------------------------
// Multiply
// ---------------------------------------------------------------------------

std::shared_ptr<Matrix4> Matrix4::multiply(const Matrix4& b) const {
    // C[i,j] = sum_k A[i,k] * B[k,j].
    float r00 = m00*b.m00 + m01*b.m10 + m02*b.m20 + m03*b.m30;
    float r01 = m00*b.m01 + m01*b.m11 + m02*b.m21 + m03*b.m31;
    float r02 = m00*b.m02 + m01*b.m12 + m02*b.m22 + m03*b.m32;
    float r03 = m00*b.m03 + m01*b.m13 + m02*b.m23 + m03*b.m33;

    float r10 = m10*b.m00 + m11*b.m10 + m12*b.m20 + m13*b.m30;
    float r11 = m10*b.m01 + m11*b.m11 + m12*b.m21 + m13*b.m31;
    float r12 = m10*b.m02 + m11*b.m12 + m12*b.m22 + m13*b.m32;
    float r13 = m10*b.m03 + m11*b.m13 + m12*b.m23 + m13*b.m33;

    float r20 = m20*b.m00 + m21*b.m10 + m22*b.m20 + m23*b.m30;
    float r21 = m20*b.m01 + m21*b.m11 + m22*b.m21 + m23*b.m31;
    float r22 = m20*b.m02 + m21*b.m12 + m22*b.m22 + m23*b.m32;
    float r23 = m20*b.m03 + m21*b.m13 + m22*b.m23 + m23*b.m33;

    float r30 = m30*b.m00 + m31*b.m10 + m32*b.m20 + m33*b.m30;
    float r31 = m30*b.m01 + m31*b.m11 + m32*b.m21 + m33*b.m31;
    float r32 = m30*b.m02 + m31*b.m12 + m32*b.m22 + m33*b.m32;
    float r33 = m30*b.m03 + m31*b.m13 + m32*b.m23 + m33*b.m33;

    return std::make_shared<Matrix4>(
        r00, r01, r02, r03,
        r10, r11, r12, r13,
        r20, r21, r22, r23,
        r30, r31, r32, r33);
}

std::shared_ptr<BoundingBox> Matrix4::transform(const BoundingBox& bb) const {
    if (bb.isEmpty()) {
        return std::make_shared<BoundingBox>();
    }
    auto rb = std::make_shared<BoundingBox>(*transformP(bb.getMinimum()));
    rb->include(*transformP(bb.getMaximum()));
    for (int i = 1; i < 7; ++i) {
        rb->include(*transformP(*bb.getCorner(i)));
    }
    return rb;
}

// ---------------------------------------------------------------------------
// Vector3 / Point3 transforms (object overloads)
// ---------------------------------------------------------------------------

std::shared_ptr<Vector3> Matrix4::transformV(const Vector3& a) const {
    return std::make_shared<Vector3>(
        transformVX(a.x, a.y, a.z),
        transformVY(a.x, a.y, a.z),
        transformVZ(a.x, a.y, a.z));
}

std::shared_ptr<Vector3> Matrix4::transformTransposeV(const Vector3& a) const {
    return std::make_shared<Vector3>(
        transformTransposeVX(a.x, a.y, a.z),
        transformTransposeVY(a.x, a.y, a.z),
        transformTransposeVZ(a.x, a.y, a.z));
}

std::shared_ptr<Point3> Matrix4::transformP(const Point3& a) const {
    return std::make_shared<Point3>(
        transformPX(a.x, a.y, a.z),
        transformPY(a.x, a.y, a.z),
        transformPZ(a.x, a.y, a.z));
}

// ---------------------------------------------------------------------------
// Component-wise transforms (no allocation)
// ---------------------------------------------------------------------------

float Matrix4::transformVX(float x, float y, float z) const { return m00*x + m01*y + m02*z; }
float Matrix4::transformVY(float x, float y, float z) const { return m10*x + m11*y + m12*z; }
float Matrix4::transformVZ(float x, float y, float z) const { return m20*x + m21*y + m22*z; }

float Matrix4::transformTransposeVX(float x, float y, float z) const { return m00*x + m10*y + m20*z; }
float Matrix4::transformTransposeVY(float x, float y, float z) const { return m01*x + m11*y + m21*z; }
float Matrix4::transformTransposeVZ(float x, float y, float z) const { return m02*x + m12*y + m22*z; }

float Matrix4::transformPX(float x, float y, float z) const { return m00*x + m01*y + m02*z + m03; }
float Matrix4::transformPY(float x, float y, float z) const { return m10*x + m11*y + m12*z + m13; }
float Matrix4::transformPZ(float x, float y, float z) const { return m20*x + m21*y + m22*z + m23; }

// ---------------------------------------------------------------------------
// Static factory methods
// ---------------------------------------------------------------------------

std::shared_ptr<Matrix4> Matrix4::translation(float x, float y, float z) {
    auto m = std::make_shared<Matrix4>();
    m->m00 = m->m11 = m->m22 = m->m33 = 1.0f;
    m->m03 = x;
    m->m13 = y;
    m->m23 = z;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::rotateX(float theta) {
    auto m = std::make_shared<Matrix4>();
    float s = static_cast<float>(std::sin(static_cast<double>(theta)));
    float c = static_cast<float>(std::cos(static_cast<double>(theta)));
    m->m00 = 1.0f;
    m->m33 = 1.0f;
    m->m11 = c;
    m->m22 = c;
    m->m12 = -s;
    m->m21 = s;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::rotateY(float theta) {
    auto m = std::make_shared<Matrix4>();
    float s = static_cast<float>(std::sin(static_cast<double>(theta)));
    float c = static_cast<float>(std::cos(static_cast<double>(theta)));
    m->m11 = 1.0f;
    m->m33 = 1.0f;
    m->m00 = c;
    m->m22 = c;
    m->m02 = s;
    m->m20 = -s;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::rotateZ(float theta) {
    auto m = std::make_shared<Matrix4>();
    float s = static_cast<float>(std::sin(static_cast<double>(theta)));
    float c = static_cast<float>(std::cos(static_cast<double>(theta)));
    m->m22 = 1.0f;
    m->m33 = 1.0f;
    m->m00 = c;
    m->m11 = c;
    m->m01 = -s;
    m->m10 = s;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::rotate(float x, float y, float z, float theta) {
    auto m = std::make_shared<Matrix4>();
    // Normalize axis.
    float invLen = 1.0f / static_cast<float>(std::sqrt(
        static_cast<double>(x*x + y*y + z*z)));
    x *= invLen;
    y *= invLen;
    z *= invLen;
    float s = static_cast<float>(std::sin(static_cast<double>(theta)));
    float c = static_cast<float>(std::cos(static_cast<double>(theta)));
    float t = 1.0f - c;
    m->m00 = t*x*x + c;
    m->m11 = t*y*y + c;
    m->m22 = t*z*z + c;
    {
        float txy = t*x*y;
        float sz  = s*z;
        m->m01 = txy - sz;
        m->m10 = txy + sz;
    }
    {
        float txz = t*x*z;
        float sy  = s*y;
        m->m02 = txz + sy;
        m->m20 = txz - sy;
    }
    {
        float tyz = t*y*z;
        float sx  = s*x;
        m->m12 = tyz - sx;
        m->m21 = tyz + sx;
    }
    m->m33 = 1.0f;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::scale(float s) {
    auto m = std::make_shared<Matrix4>();
    m->m00 = m->m11 = m->m22 = s;
    m->m33 = 1.0f;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::scale(float sx, float sy, float sz) {
    auto m = std::make_shared<Matrix4>();
    m->m00 = sx;
    m->m11 = sy;
    m->m22 = sz;
    m->m33 = 1.0f;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::fromBasis(const OrthoNormalBasis& basis) {
    // Java bytecode: allocates 1 Matrix4 and 3 transformed Vector3s, then
    // copies their components into the matrix's rotation block.
    auto m = std::make_shared<Matrix4>();
    Vector3 ex(1.0f, 0.0f, 0.0f);
    Vector3 ey(0.0f, 1.0f, 0.0f);
    Vector3 ez(0.0f, 0.0f, 1.0f);
    auto u = basis.transform(ex);  // allocates 1 Vector3
    auto v = basis.transform(ey);  // allocates 1 Vector3
    auto w = basis.transform(ez);  // allocates 1 Vector3
    m->m00 = u->x; m->m01 = v->x; m->m02 = w->x;
    m->m10 = u->y; m->m11 = v->y; m->m12 = w->y;
    m->m20 = u->z; m->m21 = v->z; m->m22 = w->z;
    m->m33 = 1.0f;
    return m;
}

std::shared_ptr<Matrix4> Matrix4::blend(const Matrix4& a, const Matrix4& b, float t) {
    auto m = std::make_shared<Matrix4>();
    float u = 1.0f - t;
    m->m00 = u*a.m00 + t*b.m00;
    m->m01 = u*a.m01 + t*b.m01;
    m->m02 = u*a.m02 + t*b.m02;
    m->m03 = u*a.m03 + t*b.m03;
    m->m10 = u*a.m10 + t*b.m10;
    m->m11 = u*a.m11 + t*b.m11;
    m->m12 = u*a.m12 + t*b.m12;
    m->m13 = u*a.m13 + t*b.m13;
    m->m20 = u*a.m20 + t*b.m20;
    m->m21 = u*a.m21 + t*b.m21;
    m->m22 = u*a.m22 + t*b.m22;
    m->m23 = u*a.m23 + t*b.m23;
    m->m30 = u*a.m30 + t*b.m30;
    m->m31 = u*a.m31 + t*b.m31;
    m->m32 = u*a.m32 + t*b.m32;
    m->m33 = u*a.m33 + t*b.m33;
    return m;
}

// ---------------------------------------------------------------------------
// Static constants — defined once.
// ---------------------------------------------------------------------------

const Matrix4 Matrix4::ZERO     = Matrix4();
const Matrix4 Matrix4::IDENTITY = Matrix4(1.0f, 0.0f, 0.0f, 0.0f,
                                          0.0f, 1.0f, 0.0f, 0.0f,
                                          0.0f, 0.0f, 1.0f, 0.0f,
                                          0.0f, 0.0f, 0.0f, 1.0f);

}}}  // namespace org::sunflow::math

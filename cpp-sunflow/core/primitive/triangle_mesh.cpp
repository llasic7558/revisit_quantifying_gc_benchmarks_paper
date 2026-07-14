#include "triangle_mesh.hpp"

#include "../intersection_state.hpp"
#include "../ray.hpp"
#include "../shading_state.hpp"
#include "../../math/bounding_box.hpp"
#include "../../math/ortho_normal_basis.hpp"
#include "../../math/point2.hpp"
#include "../../math/point3.hpp"
#include "../../math/vector3.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>

namespace org { namespace sunflow { namespace core { namespace primitive {

TriangleMesh::TriangleMesh()
    : points_(), triangles_(), normals_(), uvs_(), faceShaders_() {}

bool TriangleMesh::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    auto points = pl.getPointArray("points");
    std::vector<int> triangles = pl.getIntArray("triangles");
    if (points.data.empty() || triangles.empty() || points.data.size() % 3 != 0 ||
        triangles.size() % 3 != 0) {
        std::cerr << "TriangleMesh requires point and triangle arrays\n";
        return false;
    }
    int pointCount = static_cast<int>(points.data.size() / 3);
    for (int index : triangles) {
        if (index < 0 || index >= pointCount) {
            std::cerr << "TriangleMesh triangle index out of bounds\n";
            return false;
        }
    }

    points_ = std::move(points.data);
    triangles_ = std::move(triangles);
    pl.setVertexCount(pointCount);
    pl.setFaceCount(getNumPrimitives());
    pl.setFaceVertexCount(static_cast<int>(triangles_.size()));
    normals_ = pl.getVectorArray("normals");
    uvs_ = pl.getTexCoordArray("uvs");
    if (uvs_.data.empty()) {
        uvs_ = pl.getTexCoordArray("uv");
    }
    faceShaders_ = pl.getIntArray("faceshaders");
    if (faceShaders_.empty()) {
        faceShaders_ = pl.getIntArray("face_shaders");
    }
    int faceCount = getNumPrimitives();
    if (!faceShaders_.empty() && static_cast<int>(faceShaders_.size()) != faceCount) {
        std::cerr << "TriangleMesh face shader array length mismatch\n";
        return false;
    }
    waldTriangles_.clear();
    waldTriangles_.reserve(static_cast<std::size_t>(faceCount));
    for (int primID = 0; primID < faceCount; ++primID) {
        waldTriangles_.push_back(buildWaldTriangle(primID));
    }
    return true;
}

BoundingBoxPtr TriangleMesh::getWorldBounds(const math::Matrix4* objectToWorld) {
    auto bounds = std::make_shared<math::BoundingBox>();
    for (int i = 0; i < getNumPoints(); ++i) {
        math::Point3 p = pointAt(i);
        if (objectToWorld) {
            bounds->include(*objectToWorld->transformP(p));
        } else {
            bounds->include(p);
        }
    }
    return bounds;
}

int TriangleMesh::getNumPrimitives() const {
    return static_cast<int>(triangles_.size() / 3);
}

int TriangleMesh::getNumPoints() const {
    return static_cast<int>(points_.size() / 3);
}

float TriangleMesh::getPrimitiveBound(int primID, int i) const {
    int axis = i >> 1;
    bool wantMax = (i & 1) != 0;
    float value = wantMax ? -std::numeric_limits<float>::infinity()
                          : std::numeric_limits<float>::infinity();
    for (int corner = 0; corner < 3; ++corner) {
        int v = vertexIndex(primID, corner);
        float c = points_[static_cast<std::size_t>(3 * v + axis)];
        value = wantMax ? std::max(value, c) : std::min(value, c);
    }
    return value;
}

void TriangleMesh::intersectPrimitive(Ray& ray, int primID, IntersectionState& state) {
    if (primID < 0 || primID >= static_cast<int>(waldTriangles_.size())) {
        return;
    }

    const WaldTriangle& tri = waldTriangles_[static_cast<std::size_t>(primID)];
    float t = 0.0f;
    float hu = 0.0f;
    float hv = 0.0f;
    switch (tri.k) {
        case 0: {
            float det = 1.0f / (ray.dx + tri.nu * ray.dy + tri.nv * ray.dz);
            t = (tri.nd - ray.ox - tri.nu * ray.oy - tri.nv * ray.oz) * det;
            if (!ray.isInside(t)) {
                return;
            }
            float u = ray.oy + t * ray.dy;
            float v = ray.oz + t * ray.dz;
            hu = u * tri.bnu + v * tri.bnv + tri.bnd;
            if (hu < 0.0f) {
                return;
            }
            hv = u * tri.cnu + v * tri.cnv + tri.cnd;
            if (hv < 0.0f || hu + hv > 1.0f) {
                return;
            }
            break;
        }
        case 1: {
            float det = 1.0f / (ray.dy + tri.nu * ray.dz + tri.nv * ray.dx);
            t = (tri.nd - ray.oy - tri.nu * ray.oz - tri.nv * ray.ox) * det;
            if (!ray.isInside(t)) {
                return;
            }
            float u = ray.oz + t * ray.dz;
            float v = ray.ox + t * ray.dx;
            hu = u * tri.bnu + v * tri.bnv + tri.bnd;
            if (hu < 0.0f) {
                return;
            }
            hv = u * tri.cnu + v * tri.cnv + tri.cnd;
            if (hv < 0.0f || hu + hv > 1.0f) {
                return;
            }
            break;
        }
        default: {
            float det = 1.0f / (ray.dz + tri.nu * ray.dx + tri.nv * ray.dy);
            t = (tri.nd - ray.oz - tri.nu * ray.ox - tri.nv * ray.oy) * det;
            if (!ray.isInside(t)) {
                return;
            }
            float u = ray.ox + t * ray.dx;
            float v = ray.oy + t * ray.dy;
            hu = u * tri.bnu + v * tri.bnv + tri.bnd;
            if (hu < 0.0f) {
                return;
            }
            hv = u * tri.cnu + v * tri.cnv + tri.cnd;
            if (hv < 0.0f || hu + hv > 1.0f) {
                return;
            }
            break;
        }
    }

    if (!ray.isInside(t)) {
        return;
    }
    ray.setMax(t);
    state.setIntersection(primID, hu, hv);
}

void TriangleMesh::prepareShadingState(ShadingState& state) {
    state.init();
    if (state.getRay() && state.getPoint()) {
        state.getRay()->getPoint(state.getPoint());
    }
    int primID = state.primitiveID;
    int i0 = vertexIndex(primID, 0);
    int i1 = vertexIndex(primID, 1);
    int i2 = vertexIndex(primID, 2);
    float u = state.hitU;
    float v = state.hitV;
    float w = 1.0f - u - v;

    math::Point3 p0 = pointAt(i0);
    math::Point3 p1 = pointAt(i1);
    math::Point3 p2 = pointAt(i2);
    math::Vector3 geo = *math::Point3::normal(p0, p1, p2);
    geo.normalizeLength();

    math::Vector3 normal = geo;
    if (!normals_.data.empty()) {
        if (normals_.interp == ParameterList::InterpolationType::Vertex) {
            math::Vector3 n0 = vectorAt(normals_.data, i0);
            math::Vector3 n1 = vectorAt(normals_.data, i1);
            math::Vector3 n2 = vectorAt(normals_.data, i2);
            normal.set(w * n0.x + u * n1.x + v * n2.x,
                       w * n0.y + u * n1.y + v * n2.y,
                       w * n0.z + u * n1.z + v * n2.z);
        } else if (normals_.interp == ParameterList::InterpolationType::FaceVarying) {
            int base = 3 * primID;
            math::Vector3 n0 = vectorAt(normals_.data, base);
            math::Vector3 n1 = vectorAt(normals_.data, base + 1);
            math::Vector3 n2 = vectorAt(normals_.data, base + 2);
            normal.set(w * n0.x + u * n1.x + v * n2.x,
                       w * n0.y + u * n1.y + v * n2.y,
                       w * n0.z + u * n1.z + v * n2.z);
        }
        normal.normalizeLength();
    }

    if (state.instance) {
        normal = state.instance->transformNormalObjectToWorld(normal);
        geo = state.instance->transformNormalObjectToWorld(geo);
        normal.normalizeLength();
        geo.normalizeLength();
    }
    state.getNormal()->set(normal);
    state.getGeoNormal()->set(geo);

    bool hasUVBasis = false;
    math::Point2 t0;
    math::Point2 t1;
    math::Point2 t2;
    if (!uvs_.data.empty()) {
        if (uvs_.interp == ParameterList::InterpolationType::Vertex) {
            t0 = uvAt(uvs_.data, i0);
            t1 = uvAt(uvs_.data, i1);
            t2 = uvAt(uvs_.data, i2);
            hasUVBasis = true;
        } else if (uvs_.interp == ParameterList::InterpolationType::FaceVarying) {
            int base = 3 * primID;
            t0 = uvAt(uvs_.data, base);
            t1 = uvAt(uvs_.data, base + 1);
            t2 = uvAt(uvs_.data, base + 2);
            hasUVBasis = true;
        }
        state.getUV()->set(w * t0.x + u * t1.x + v * t2.x,
                           w * t0.y + u * t1.y + v * t2.y);
    }

    if (hasUVBasis) {
        float du1 = t0.x - t2.x;
        float du2 = t1.x - t2.x;
        float dv1 = t0.y - t2.y;
        float dv2 = t1.y - t2.y;
        float determinant = du1 * dv2 - dv1 * du2;
        if (determinant == 0.0f) {
            state.setBasis(math::OrthoNormalBasis::makeFromW(*state.getNormal()));
        } else {
            float invDet = 1.0f / determinant;
            math::Vector3 dp1 = *math::Point3::sub(p0, p2, std::make_shared<math::Vector3>());
            math::Vector3 dp2 = *math::Point3::sub(p1, p2, std::make_shared<math::Vector3>());
            math::Vector3 tangent((-du2 * dp1.x + du1 * dp2.x) * invDet,
                                  (-du2 * dp1.y + du1 * dp2.y) * invDet,
                                  (-du2 * dp1.z + du1 * dp2.z) * invDet);
            if (state.instance) {
                tangent = state.instance->transformVectorObjectToWorld(tangent);
            }
            state.setBasis(math::OrthoNormalBasis::makeFromWV(*state.getNormal(), tangent));
        }
    } else {
        state.setBasis(math::OrthoNormalBasis::makeFromW(*state.getNormal()));
    }

    int shaderIndex = faceShaders_.empty() ? 0 : faceShaders_[static_cast<std::size_t>(primID)];
    if (state.instance) {
        state.setShader(state.instance->getShader(shaderIndex));
        state.setModifier(state.instance->getModifier(shaderIndex));
    }
}

std::shared_ptr<PrimitiveList> TriangleMesh::getBakingPrimitives() {
    return {};
}

int TriangleMesh::vertexIndex(int primID, int corner) const {
    return triangles_[static_cast<std::size_t>(3 * primID + corner)];
}

math::Point3 TriangleMesh::pointAt(int vertex) const {
    std::size_t base = static_cast<std::size_t>(3 * vertex);
    return math::Point3(points_[base], points_[base + 1], points_[base + 2]);
}

math::Point3 TriangleMesh::primitiveCenter(int primID) const {
    math::Point3 p0 = pointAt(vertexIndex(primID, 0));
    math::Point3 p1 = pointAt(vertexIndex(primID, 1));
    math::Point3 p2 = pointAt(vertexIndex(primID, 2));
    return math::Point3((p0.x + p1.x + p2.x) / 3.0f,
                        (p0.y + p1.y + p2.y) / 3.0f,
                        (p0.z + p1.z + p2.z) / 3.0f);
}

math::Vector3 TriangleMesh::primitiveNormal(int primID) const {
    math::Point3 p0 = pointAt(vertexIndex(primID, 0));
    math::Point3 p1 = pointAt(vertexIndex(primID, 1));
    math::Point3 p2 = pointAt(vertexIndex(primID, 2));
    math::Vector3 normal = *math::Point3::normal(p0, p1, p2);
    normal.normalizeLength();
    return normal;
}

TriangleMesh::WaldTriangle TriangleMesh::buildWaldTriangle(int primID) const {
    math::Point3 p0 = pointAt(vertexIndex(primID, 0));
    math::Point3 p1 = pointAt(vertexIndex(primID, 1));
    math::Point3 p2 = pointAt(vertexIndex(primID, 2));
    math::Vector3 normal = *math::Point3::normal(p0, p1, p2);

    WaldTriangle tri;
    float ax = std::fabs(normal.x);
    float ay = std::fabs(normal.y);
    float az = std::fabs(normal.z);
    if (ax > ay && ax > az) {
        tri.k = 0;
    } else if (ay > az) {
        tri.k = 1;
    } else {
        tri.k = 2;
    }

    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 0.0f;
    float v1 = 0.0f;
    float u2 = 0.0f;
    float v2 = 0.0f;
    switch (tri.k) {
        case 0:
            tri.nu = normal.y / normal.x;
            tri.nv = normal.z / normal.x;
            tri.nd = p0.x + tri.nu * p0.y + tri.nv * p0.z;
            u0 = p0.y;
            v0 = p0.z;
            u1 = p2.y - u0;
            v1 = p2.z - v0;
            u2 = p1.y - u0;
            v2 = p1.z - v0;
            break;
        case 1:
            tri.nu = normal.z / normal.y;
            tri.nv = normal.x / normal.y;
            tri.nd = tri.nv * p0.x + p0.y + tri.nu * p0.z;
            u0 = p0.z;
            v0 = p0.x;
            u1 = p2.z - u0;
            v1 = p2.x - v0;
            u2 = p1.z - u0;
            v2 = p1.x - v0;
            break;
        default:
            tri.nu = normal.x / normal.z;
            tri.nv = normal.y / normal.z;
            tri.nd = tri.nu * p0.x + tri.nv * p0.y + p0.z;
            u0 = p0.x;
            v0 = p0.y;
            u1 = p2.x - u0;
            v1 = p2.y - v0;
            u2 = p1.x - u0;
            v2 = p1.y - v0;
            break;
    }

    float det = u1 * v2 - v1 * u2;
    tri.bnu = -v1 / det;
    tri.bnv = u1 / det;
    tri.bnd = (v1 * u0 - u1 * v0) / det;
    tri.cnu = v2 / det;
    tri.cnv = -u2 / det;
    tri.cnd = (u2 * v0 - v2 * u0) / det;
    return tri;
}

float TriangleMesh::primitiveArea(int primID) const {
    math::Point3 p0 = pointAt(vertexIndex(primID, 0));
    math::Point3 p1 = pointAt(vertexIndex(primID, 1));
    math::Point3 p2 = pointAt(vertexIndex(primID, 2));
    math::Vector3 normal = *math::Point3::normal(p0, p1, p2);
    return 0.5f * normal.length();
}

math::Vector3 TriangleMesh::vectorAt(const std::vector<float>& data, int vertex) const {
    std::size_t base = static_cast<std::size_t>(3 * vertex);
    return math::Vector3(data[base], data[base + 1], data[base + 2]);
}

math::Point2 TriangleMesh::uvAt(const std::vector<float>& data, int vertex) const {
    std::size_t base = static_cast<std::size_t>(2 * vertex);
    return math::Point2(data[base], data[base + 1]);
}

}}}}  // namespace org::sunflow::core::primitive

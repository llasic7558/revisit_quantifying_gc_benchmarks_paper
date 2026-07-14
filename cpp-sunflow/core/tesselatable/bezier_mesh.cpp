#include "bezier_mesh.hpp"

#include "../parameter_list.hpp"
#include "../primitive/triangle_mesh.hpp"
#include "../../math/bounding_box.hpp"
#include "../../math/matrix4.hpp"

#include <iostream>
#include <utility>

namespace org { namespace sunflow { namespace core { namespace tesselatable {

namespace {

void appendPoint(const BezierMesh::Patch& patch,
                 const std::array<float, 4>& bu,
                 const std::array<float, 4>& bv,
                 const std::array<float, 4>* du,
                 const std::array<float, 4>* dv,
                 std::vector<float>& points,
                 std::vector<float>* normals) {
    float px = 0.0f, py = 0.0f, pz = 0.0f;
    float dux = 0.0f, duy = 0.0f, duz = 0.0f;
    float dvx = 0.0f, dvy = 0.0f, dvz = 0.0f;
    int index = 0;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            const float b = bu[static_cast<std::size_t>(col)] * bv[static_cast<std::size_t>(row)];
            const float x = patch[static_cast<std::size_t>(index + 0)];
            const float y = patch[static_cast<std::size_t>(index + 1)];
            const float z = patch[static_cast<std::size_t>(index + 2)];
            px += x * b;
            py += y * b;
            pz += z * b;
            if (normals && du && dv) {
                const float bdu = (*du)[static_cast<std::size_t>(col)] * bv[static_cast<std::size_t>(row)];
                const float bdv = bu[static_cast<std::size_t>(col)] * (*dv)[static_cast<std::size_t>(row)];
                dux += x * bdu;
                duy += y * bdu;
                duz += z * bdu;
                dvx += x * bdv;
                dvy += y * bdv;
                dvz += z * bdv;
            }
            index += 3;
        }
    }

    points.push_back(px);
    points.push_back(py);
    points.push_back(pz);
    if (normals) {
        normals->push_back(duy * dvz - duz * dvy);
        normals->push_back(duz * dvx - dux * dvz);
        normals->push_back(dux * dvy - duy * dvx);
    }
}

}  // namespace

BezierMesh::BezierMesh()
    : subdivs_(8), smooth_(true), quads_(false), patches_() {}

BezierMesh::BezierMesh(std::vector<Patch> patches)
    : subdivs_(8), smooth_(true), quads_(false), patches_(std::move(patches)) {}

bool BezierMesh::update(ParameterList& pl, SunflowAPI* api) {
    (void) api;
    subdivs_ = pl.getInt("subdivs", subdivs_);
    smooth_ = pl.getBoolean("smooth", smooth_);
    quads_ = pl.getBoolean("quads", quads_);
    if (subdivs_ < 1) {
        std::cerr << "BezierMesh requires subdivs >= 1\n";
        return false;
    }
    if (quads_) {
        std::cerr << "BezierMesh quad output is not implemented in cpp-sunflow\n";
        return false;
    }
    if (patches_.empty()) {
        std::cerr << "BezierMesh requires at least one patch\n";
        return false;
    }
    return true;
}

BoundingBoxPtr BezierMesh::getWorldBounds(const math::Matrix4* objectToWorld) {
    auto bounds = std::make_shared<math::BoundingBox>();
    for (const Patch& patch : patches_) {
        for (int i = 0; i < 48; i += 3) {
            const float x = patch[static_cast<std::size_t>(i + 0)];
            const float y = patch[static_cast<std::size_t>(i + 1)];
            const float z = patch[static_cast<std::size_t>(i + 2)];
            if (objectToWorld) {
                bounds->include(objectToWorld->transformPX(x, y, z),
                                objectToWorld->transformPY(x, y, z),
                                objectToWorld->transformPZ(x, y, z));
            } else {
                bounds->include(x, y, z);
            }
        }
    }
    return bounds;
}

std::shared_ptr<PrimitiveList> BezierMesh::tesselate() {
    if (patches_.empty() || subdivs_ < 1 || quads_) {
        return {};
    }

    const int grid = subdivs_ + 1;
    const int patchVertices = grid * grid;
    const int vertexCount = static_cast<int>(patches_.size()) * patchVertices;
    std::vector<float> points;
    std::vector<float> normals;
    std::vector<float> uvs;
    std::vector<int> triangles;
    points.reserve(static_cast<std::size_t>(vertexCount * 3));
    if (smooth_) {
        normals.reserve(static_cast<std::size_t>(vertexCount * 3));
    }
    uvs.reserve(static_cast<std::size_t>(vertexCount * 2));
    triangles.reserve(patches_.size() * static_cast<std::size_t>(subdivs_ * subdivs_ * 6));

    const float step = 1.0f / static_cast<float>(subdivs_);
    for (const Patch& patch : patches_) {
        const int patchBase = static_cast<int>(points.size() / 3);
        for (int iu = 0; iu <= subdivs_; ++iu) {
            const float u = static_cast<float>(iu) * step;
            const auto bu = bernstein(u);
            const auto du = bernsteinDeriv(u);
            for (int iv = 0; iv <= subdivs_; ++iv) {
                const float v = static_cast<float>(iv) * step;
                const auto bv = bernstein(v);
                const auto dv = bernsteinDeriv(v);
                appendPoint(patch, bu, bv, smooth_ ? &du : nullptr, smooth_ ? &dv : nullptr,
                            points, smooth_ ? &normals : nullptr);
                uvs.push_back(u);
                uvs.push_back(v);
            }
        }

        for (int iu = 0; iu < subdivs_; ++iu) {
            for (int iv = 0; iv < subdivs_; ++iv) {
                const int v00 = patchBase + iu * grid + iv;
                const int v10 = patchBase + (iu + 1) * grid + iv;
                const int v01 = patchBase + iu * grid + iv + 1;
                const int v11 = patchBase + (iu + 1) * grid + iv + 1;
                triangles.push_back(v00);
                triangles.push_back(v10);
                triangles.push_back(v01);
                triangles.push_back(v10);
                triangles.push_back(v11);
                triangles.push_back(v01);
            }
        }
    }

    ParameterList params;
    params.addPoints("points", ParameterList::InterpolationType::Vertex, points);
    params.addIntegerArray("triangles", triangles);
    params.addTexCoords("uvs", ParameterList::InterpolationType::Vertex, uvs);
    if (smooth_) {
        params.addVectors("normals", ParameterList::InterpolationType::Vertex, normals);
    }

    auto mesh = std::make_shared<primitive::TriangleMesh>();
    if (!mesh->update(params, nullptr)) {
        return {};
    }
    return mesh;
}

int BezierMesh::patchCount() const {
    return static_cast<int>(patches_.size());
}

int BezierMesh::subdivisions() const {
    return subdivs_;
}

std::array<float, 4> BezierMesh::bernstein(float t) {
    const float s = 1.0f - t;
    return {s * s * s, 3.0f * t * s * s, 3.0f * t * t * s, t * t * t};
}

std::array<float, 4> BezierMesh::bernsteinDeriv(float t) {
    const float s = 1.0f - t;
    return {-3.0f * s * s,
            3.0f * (s * s - 2.0f * t * s),
            3.0f * (2.0f * t * s - t * t),
            3.0f * t * t};
}

}}}}  // namespace org::sunflow::core::tesselatable

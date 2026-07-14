#ifndef CPP_SUNFLOW_CORE_TESSELATABLE_BEZIER_MESH_HPP
#define CPP_SUNFLOW_CORE_TESSELATABLE_BEZIER_MESH_HPP

#include "../../render_object_map.hpp"

#include <array>
#include <vector>

namespace org { namespace sunflow { namespace core { namespace tesselatable {

class BezierMesh : public Tesselatable {
public:
    using Patch = std::array<float, 48>;

    BezierMesh();
    explicit BezierMesh(std::vector<Patch> patches);

    bool update(ParameterList& pl, SunflowAPI* api) override;
    BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld) override;
    std::shared_ptr<PrimitiveList> tesselate() override;

    int patchCount() const;
    int subdivisions() const;

private:
    int subdivs_;
    bool smooth_;
    bool quads_;
    std::vector<Patch> patches_;

    static std::array<float, 4> bernstein(float t);
    static std::array<float, 4> bernsteinDeriv(float t);
};

}}}}  // namespace org::sunflow::core::tesselatable

#endif

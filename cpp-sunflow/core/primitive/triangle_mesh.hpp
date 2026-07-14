#ifndef CPP_SUNFLOW_CORE_PRIMITIVE_TRIANGLE_MESH_HPP
#define CPP_SUNFLOW_CORE_PRIMITIVE_TRIANGLE_MESH_HPP

#include "../../render_object_map.hpp"

#include <vector>

namespace org { namespace sunflow { namespace core { namespace primitive {

class TriangleMesh : public PrimitiveList {
public:
    TriangleMesh();

    bool update(ParameterList& pl, SunflowAPI* api) override;
    BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld) override;
    int getNumPrimitives() const override;
    float getPrimitiveBound(int primID, int i) const override;
    void intersectPrimitive(Ray& ray, int primID, IntersectionState& state) override;
    void prepareShadingState(ShadingState& state) override;
    std::shared_ptr<PrimitiveList> getBakingPrimitives() override;

    int getNumPoints() const;

protected:
    std::vector<float> points_;
    std::vector<int> triangles_;
    ParameterList::FloatParameter normals_;
    ParameterList::FloatParameter uvs_;
    std::vector<int> faceShaders_;

    int vertexIndex(int primID, int corner) const;
    math::Point3 pointAt(int vertex) const;
    math::Point3 primitiveCenter(int primID) const;
    math::Vector3 primitiveNormal(int primID) const;
    float primitiveArea(int primID) const;

private:
    struct WaldTriangle {
        int k = 0;
        float nu = 0.0f;
        float nv = 0.0f;
        float nd = 0.0f;
        float bnu = 0.0f;
        float bnv = 0.0f;
        float bnd = 0.0f;
        float cnu = 0.0f;
        float cnv = 0.0f;
        float cnd = 0.0f;
    };

    std::vector<WaldTriangle> waldTriangles_;

    WaldTriangle buildWaldTriangle(int primID) const;
    math::Vector3 vectorAt(const std::vector<float>& data, int vertex) const;
    math::Point2 uvAt(const std::vector<float>& data, int vertex) const;
};

}}}}  // namespace org::sunflow::core::primitive

#endif

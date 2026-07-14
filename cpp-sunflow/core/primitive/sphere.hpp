#ifndef CPP_SUNFLOW_CORE_PRIMITIVE_SPHERE_HPP
#define CPP_SUNFLOW_CORE_PRIMITIVE_SPHERE_HPP

#include "../../render_object_map.hpp"

namespace org { namespace sunflow { namespace core { namespace primitive {

class Sphere final : public PrimitiveList {
public:
    bool update(ParameterList& pl, SunflowAPI* api) override;
    BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld) override;
    int getNumPrimitives() const override;
    float getPrimitiveBound(int primID, int i) const override;
    void intersectPrimitive(Ray& ray, int primID, IntersectionState& state) override;
    void prepareShadingState(ShadingState& state) override;
    std::shared_ptr<PrimitiveList> getBakingPrimitives() override;
};

}}}}  // namespace org::sunflow::core::primitive

#endif

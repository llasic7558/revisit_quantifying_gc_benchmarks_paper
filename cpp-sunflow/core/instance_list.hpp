#ifndef CPP_SUNFLOW_CORE_INSTANCE_LIST_HPP
#define CPP_SUNFLOW_CORE_INSTANCE_LIST_HPP

#include "../render_object_map.hpp"

#include <memory>
#include <vector>

namespace org { namespace sunflow { namespace core {

class InstanceList final : public PrimitiveList {
public:
    InstanceList();
    explicit InstanceList(std::vector<std::shared_ptr<Instance>> instances);

    BoundingBoxPtr getWorldBounds(const math::Matrix4* objectToWorld) override;
    int getNumPrimitives() const override;
    int getNumPrimitives(int primID) const;
    float getPrimitiveBound(int primID, int i) const override;
    void intersectPrimitive(Ray& ray, int primID, IntersectionState& state) override;
    void prepareShadingState(ShadingState& state) override;
    bool update(ParameterList& pl, SunflowAPI* api) override;
    std::shared_ptr<PrimitiveList> getBakingPrimitives() override;

private:
    std::vector<std::shared_ptr<Instance>> instances_;
};

}}}  // namespace org::sunflow::core

#endif

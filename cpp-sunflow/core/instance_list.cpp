#include "instance_list.hpp"

#include "intersection_state.hpp"
#include "ray.hpp"
#include "shading_state.hpp"

namespace org { namespace sunflow { namespace core {

InstanceList::InstanceList() : instances_() {}

InstanceList::InstanceList(std::vector<std::shared_ptr<Instance>> instances)
    : instances_(std::move(instances)) {}

BoundingBoxPtr InstanceList::getWorldBounds(const math::Matrix4* objectToWorld) {
    (void) objectToWorld;
    auto bounds = std::make_shared<math::BoundingBox>();
    for (const auto& instance : instances_) {
        if (instance) {
            bounds->include(instance->getBounds().get());
        }
    }
    return bounds;
}

int InstanceList::getNumPrimitives() const {
    return static_cast<int>(instances_.size());
}

int InstanceList::getNumPrimitives(int primID) const {
    if (primID < 0 || primID >= static_cast<int>(instances_.size()) || !instances_[static_cast<std::size_t>(primID)]) {
        return 0;
    }
    return instances_[static_cast<std::size_t>(primID)]->getNumPrimitives();
}

float InstanceList::getPrimitiveBound(int primID, int i) const {
    if (primID < 0 || primID >= static_cast<int>(instances_.size()) || !instances_[static_cast<std::size_t>(primID)]) {
        return 0.0f;
    }
    auto bounds = instances_[static_cast<std::size_t>(primID)]->getBounds();
    return bounds ? bounds->getBound(i) : 0.0f;
}

void InstanceList::intersectPrimitive(Ray& ray, int primID, IntersectionState& state) {
    if (primID < 0 || primID >= static_cast<int>(instances_.size()) || !instances_[static_cast<std::size_t>(primID)]) {
        return;
    }
    instances_[static_cast<std::size_t>(primID)]->intersect(ray, state);
}

void InstanceList::prepareShadingState(ShadingState& state) {
    if (state.instance) {
        state.instance->prepareShadingState(state);
    }
}

bool InstanceList::update(ParameterList& pl, SunflowAPI* api) {
    (void) pl;
    (void) api;
    return true;
}

std::shared_ptr<PrimitiveList> InstanceList::getBakingPrimitives() {
    return {};
}

}}}  // namespace org::sunflow::core

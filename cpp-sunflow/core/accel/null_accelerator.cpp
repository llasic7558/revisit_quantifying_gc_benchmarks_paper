#include "null_accelerator.hpp"

#include "../ray.hpp"
#include "../../render_object_map.hpp"

namespace org { namespace sunflow { namespace core { namespace accel {

NullAccelerator::NullAccelerator() : primitives_(nullptr), n_(0) {}

void NullAccelerator::build(PrimitiveList& primitives) {
    primitives_ = &primitives;
    n_ = primitives.getNumPrimitives();
}

void NullAccelerator::intersect(Ray& ray, IntersectionState& state) {
    if (!primitives_) {
        return;
    }
    for (int i = 0; i < n_; ++i) {
        primitives_->intersectPrimitive(ray, i, state);
    }
}

int NullAccelerator::primitiveCount() const {
    return n_;
}

}}}}  // namespace org::sunflow::core::accel

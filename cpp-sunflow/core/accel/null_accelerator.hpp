#ifndef CPP_SUNFLOW_CORE_ACCEL_NULL_ACCELERATOR_HPP
#define CPP_SUNFLOW_CORE_ACCEL_NULL_ACCELERATOR_HPP

#include "../acceleration_structure.hpp"

namespace org { namespace sunflow { namespace core { namespace accel {

class NullAccelerator final : public AccelerationStructure {
public:
    NullAccelerator();

    void build(PrimitiveList& primitives) override;
    void intersect(Ray& ray, IntersectionState& state) override;

    int primitiveCount() const;

private:
    PrimitiveList* primitives_;
    int n_;
};

}}}}  // namespace org::sunflow::core::accel

#endif

#ifndef CPP_SUNFLOW_CORE_ACCELERATION_STRUCTURE_HPP
#define CPP_SUNFLOW_CORE_ACCELERATION_STRUCTURE_HPP

namespace org { namespace sunflow { namespace core {

class IntersectionState;
class PrimitiveList;
class Ray;

class AccelerationStructure {
public:
    virtual ~AccelerationStructure() = default;

    virtual void build(PrimitiveList& primitives) = 0;
    virtual void intersect(Ray& ray, IntersectionState& state) = 0;
};

}}}  // namespace org::sunflow::core

#endif

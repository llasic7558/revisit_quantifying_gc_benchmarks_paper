#ifndef CPP_SUNFLOW_CORE_ACCEL_BOUNDING_INTERVAL_HIERARCHY_HPP
#define CPP_SUNFLOW_CORE_ACCEL_BOUNDING_INTERVAL_HIERARCHY_HPP

#include "../acceleration_structure.hpp"

#include <vector>

namespace org { namespace sunflow { namespace core { namespace accel {

class BoundingIntervalHierarchy final : public AccelerationStructure {
public:
    BoundingIntervalHierarchy();

    void build(PrimitiveList& primitives) override;
    void intersect(Ray& ray, IntersectionState& state) override;

    int primitiveCount() const;
    int nodeCount() const;

private:
    struct PrimitiveBounds {
        float min[3];
        float max[3];
        int primitive;
    };

    struct Node {
        float min[3];
        float max[3];
        int left;
        int right;
        int start;
        int count;
        bool leaf;
    };

    PrimitiveList* primitives_;
    std::vector<PrimitiveBounds> bounds_;
    std::vector<int> primitiveOrder_;
    std::vector<Node> nodes_;

    int buildNode(int start, int end);
    bool intersectBounds(const Node& node, const Ray& ray) const;
};

}}}}  // namespace org::sunflow::core::accel

#endif

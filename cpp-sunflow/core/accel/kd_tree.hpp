#ifndef CPP_SUNFLOW_CORE_ACCEL_KD_TREE_HPP
#define CPP_SUNFLOW_CORE_ACCEL_KD_TREE_HPP

#include "../acceleration_structure.hpp"

#include <vector>

namespace org { namespace sunflow { namespace core { namespace accel {

class KDTree final : public AccelerationStructure {
public:
    KDTree();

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
        int axis;
        float split;
        bool leaf;
    };

    PrimitiveList* primitives_;
    std::vector<PrimitiveBounds> bounds_;
    std::vector<int> primitiveOrder_;
    std::vector<Node> nodes_;

    int buildNode(int start, int end, int depth);
    bool intersectBounds(const Node& node, const Ray& ray) const;
};

}}}}  // namespace org::sunflow::core::accel

#endif

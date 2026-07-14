#include "bounding_interval_hierarchy.hpp"

#include "../ray.hpp"
#include "../../render_object_map.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace org { namespace sunflow { namespace core { namespace accel {

namespace {

constexpr int kLeafSize = 2;

}  // namespace

BoundingIntervalHierarchy::BoundingIntervalHierarchy()
    : primitives_(nullptr), bounds_(), primitiveOrder_(), nodes_() {}

void BoundingIntervalHierarchy::build(PrimitiveList& primitives) {
    primitives_ = &primitives;
    bounds_.clear();
    primitiveOrder_.clear();
    nodes_.clear();

    int n = primitives.getNumPrimitives();
    bounds_.resize(static_cast<std::size_t>(n));
    primitiveOrder_.resize(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        PrimitiveBounds b{};
        for (int axis = 0; axis < 3; ++axis) {
            b.min[axis] = primitives.getPrimitiveBound(i, axis * 2);
            b.max[axis] = primitives.getPrimitiveBound(i, axis * 2 + 1);
        }
        b.primitive = i;
        bounds_[static_cast<std::size_t>(i)] = b;
        primitiveOrder_[static_cast<std::size_t>(i)] = i;
    }
    if (n > 0) {
        buildNode(0, n);
    }
}

void BoundingIntervalHierarchy::intersect(Ray& ray, IntersectionState& state) {
    if (!primitives_ || nodes_.empty()) {
        return;
    }

    std::vector<int> stack;
    stack.reserve(64);
    stack.push_back(0);
    while (!stack.empty()) {
        int nodeIndex = stack.back();
        stack.pop_back();
        const Node& node = nodes_[static_cast<std::size_t>(nodeIndex)];
        if (!intersectBounds(node, ray)) {
            continue;
        }
        if (node.leaf) {
            int end = node.start + node.count;
            for (int i = node.start; i < end; ++i) {
                int prim = primitiveOrder_[static_cast<std::size_t>(i)];
                primitives_->intersectPrimitive(ray, prim, state);
            }
        } else {
            stack.push_back(node.right);
            stack.push_back(node.left);
        }
    }
}

int BoundingIntervalHierarchy::primitiveCount() const {
    return static_cast<int>(primitiveOrder_.size());
}

int BoundingIntervalHierarchy::nodeCount() const {
    return static_cast<int>(nodes_.size());
}

int BoundingIntervalHierarchy::buildNode(int start, int end) {
    Node node{};
    for (int axis = 0; axis < 3; ++axis) {
        node.min[axis] = std::numeric_limits<float>::infinity();
        node.max[axis] = -std::numeric_limits<float>::infinity();
    }
    for (int i = start; i < end; ++i) {
        const PrimitiveBounds& b = bounds_[static_cast<std::size_t>(primitiveOrder_[static_cast<std::size_t>(i)])];
        for (int axis = 0; axis < 3; ++axis) {
            node.min[axis] = std::min(node.min[axis], b.min[axis]);
            node.max[axis] = std::max(node.max[axis], b.max[axis]);
        }
    }

    int nodeIndex = static_cast<int>(nodes_.size());
    nodes_.push_back(node);

    int count = end - start;
    if (count <= kLeafSize) {
        nodes_[static_cast<std::size_t>(nodeIndex)].leaf = true;
        nodes_[static_cast<std::size_t>(nodeIndex)].start = start;
        nodes_[static_cast<std::size_t>(nodeIndex)].count = count;
        nodes_[static_cast<std::size_t>(nodeIndex)].left = -1;
        nodes_[static_cast<std::size_t>(nodeIndex)].right = -1;
        return nodeIndex;
    }

    float extent[3] = {
        node.max[0] - node.min[0],
        node.max[1] - node.min[1],
        node.max[2] - node.min[2]
    };
    int axis = 0;
    if (extent[1] > extent[axis]) {
        axis = 1;
    }
    if (extent[2] > extent[axis]) {
        axis = 2;
    }

    int mid = start + count / 2;
    std::nth_element(
        primitiveOrder_.begin() + start,
        primitiveOrder_.begin() + mid,
        primitiveOrder_.begin() + end,
        [&](int a, int b) {
            const PrimitiveBounds& ba = bounds_[static_cast<std::size_t>(a)];
            const PrimitiveBounds& bb = bounds_[static_cast<std::size_t>(b)];
            return 0.5f * (ba.min[axis] + ba.max[axis]) <
                   0.5f * (bb.min[axis] + bb.max[axis]);
        });

    int left = buildNode(start, mid);
    int right = buildNode(mid, end);
    Node& stored = nodes_[static_cast<std::size_t>(nodeIndex)];
    stored.leaf = false;
    stored.start = 0;
    stored.count = 0;
    stored.left = left;
    stored.right = right;
    return nodeIndex;
}

bool BoundingIntervalHierarchy::intersectBounds(const Node& node, const Ray& ray) const {
    float tMin = ray.getMin();
    float tMax = ray.getMax();
    for (int axis = 0; axis < 3; ++axis) {
        float origin = axis == 0 ? ray.ox : (axis == 1 ? ray.oy : ray.oz);
        float dir = axis == 0 ? ray.dx : (axis == 1 ? ray.dy : ray.dz);
        if (std::fabs(dir) < 1.0e-12f) {
            if (origin < node.min[axis] || origin > node.max[axis]) {
                return false;
            }
            continue;
        }
        float inv = 1.0f / dir;
        float t0 = (node.min[axis] - origin) * inv;
        float t1 = (node.max[axis] - origin) * inv;
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        tMin = std::max(tMin, t0);
        tMax = std::min(tMax, t1);
        if (tMin > tMax) {
            return false;
        }
    }
    return true;
}

}}}}  // namespace org::sunflow::core::accel

#include "core/instance_list.hpp"
#include "core/intersection_state.hpp"
#include "core/ray.hpp"
#include "core/shading_state.hpp"

#include <cstdio>
#include <cstdlib>

using org::sunflow::core::Instance;
using org::sunflow::core::InstanceList;

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

}  // namespace

int main() {
    auto instance0 = std::make_shared<Instance>();
    auto instance1 = std::make_shared<Instance>();
    instance0->getBounds()->include(-1.0f, -2.0f, -3.0f);
    instance0->getBounds()->include(1.0f, 2.0f, 3.0f);
    instance1->getBounds()->include(10.0f, 20.0f, 30.0f);
    instance1->getBounds()->include(11.0f, 21.0f, 31.0f);

    InstanceList list({instance0, instance1});
    require(list.getNumPrimitives() == 2, "InstanceList primitive count");
    require(list.getNumPrimitives(0) == 0, "InstanceList nested primitive count without geometry");
    require(list.getPrimitiveBound(0, 0) == -1.0f, "InstanceList primitive min x");
    require(list.getPrimitiveBound(1, 5) == 31.0f, "InstanceList primitive max z");

    auto bounds = list.getWorldBounds(nullptr);
    require(bounds->getBound(0) == -1.0f && bounds->getBound(1) == 11.0f, "InstanceList world bounds x");
    require(bounds->getBound(4) == -3.0f && bounds->getBound(5) == 31.0f, "InstanceList world bounds z");

    org::sunflow::core::Ray ray;
    org::sunflow::core::IntersectionState state;
    list.intersectPrimitive(ray, 1, state);
    require(state.current == instance1.get(), "InstanceList delegates intersect to instance");

    org::sunflow::core::ParameterList params;
    require(list.update(params, nullptr), "InstanceList update");
    require(list.getBakingPrimitives() == nullptr, "InstanceList no baking primitives");

    return 0;
}

#include "acceleration_structure_factory.hpp"

#include "accel/bounding_interval_hierarchy.hpp"
#include "accel/kd_tree.hpp"
#include "accel/null_accelerator.hpp"

#include <iostream>

namespace org { namespace sunflow { namespace core { namespace AccelerationStructureFactory {

std::shared_ptr<AccelerationStructure> create(const std::string& name, int n, bool primitives) {
    if (name.empty() || name == "auto") {
        if (n <= 2) {
            return std::make_shared<accel::NullAccelerator>();
        }
        if (!primitives) {
            return std::make_shared<accel::BoundingIntervalHierarchy>();
        }
        return std::make_shared<accel::KDTree>();
    }
    if (name == "null") {
        return std::make_shared<accel::NullAccelerator>();
    }
    if (name == "bih") {
        return std::make_shared<accel::BoundingIntervalHierarchy>();
    }
    if (name == "kdtree") {
        return std::make_shared<accel::KDTree>();
    }
    if (name == "uniformgrid") {
        std::cerr << "Acceleration structure \"" << name << "\" is not ported yet - using null accelerator\n";
        return std::make_shared<accel::NullAccelerator>();
    }

    std::cerr << "Unrecognized intersection accelerator \"" << name << "\" - using auto\n";
    return create("", n, primitives);
}

}}}}  // namespace org::sunflow::core::AccelerationStructureFactory

#ifndef CPP_SUNFLOW_CORE_ACCELERATION_STRUCTURE_FACTORY_HPP
#define CPP_SUNFLOW_CORE_ACCELERATION_STRUCTURE_FACTORY_HPP

#include "acceleration_structure.hpp"

#include <memory>
#include <string>

namespace org { namespace sunflow { namespace core { namespace AccelerationStructureFactory {

std::shared_ptr<AccelerationStructure> create(const std::string& name, int n, bool primitives);

}}}}  // namespace org::sunflow::core::AccelerationStructureFactory

#endif

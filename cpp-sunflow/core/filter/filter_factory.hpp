#ifndef CPP_SUNFLOW_CORE_FILTER_FILTER_FACTORY_HPP
#define CPP_SUNFLOW_CORE_FILTER_FILTER_FACTORY_HPP

#include "../filter.hpp"

#include <memory>
#include <string>

namespace org { namespace sunflow { namespace core { namespace filter { namespace FilterFactory {

std::shared_ptr<Filter> get(const std::string& filter);

}}}}}  // namespace org::sunflow::core::filter::FilterFactory

#endif

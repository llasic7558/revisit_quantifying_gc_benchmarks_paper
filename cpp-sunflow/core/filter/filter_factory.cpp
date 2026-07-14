#include "filter_factory.hpp"

#include "box_filter.hpp"
#include "triangle_filter.hpp"

namespace org { namespace sunflow { namespace core { namespace filter { namespace FilterFactory {

std::shared_ptr<Filter> get(const std::string& filter) {
    if (filter == "box") {
        return std::make_shared<BoxFilter>(1.0f);
    }
    if (filter == "triangle") {
        return std::make_shared<TriangleFilter>(2.0f);
    }
    return {};
}

}}}}}  // namespace org::sunflow::core::filter::FilterFactory

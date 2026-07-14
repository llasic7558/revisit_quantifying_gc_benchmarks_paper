#include "box_filter.hpp"

namespace org { namespace sunflow { namespace core { namespace filter {

BoxFilter::BoxFilter(float size) : size_(size) {}

float BoxFilter::getSize() const {
    return size_;
}

float BoxFilter::get(float x, float y) const {
    (void) x;
    (void) y;
    return 1.0f;
}

}}}}  // namespace org::sunflow::core::filter

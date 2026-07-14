#include "triangle_filter.hpp"

#include <cmath>

namespace org { namespace sunflow { namespace core { namespace filter {

TriangleFilter::TriangleFilter(float size)
    : size_(size), inv_(1.0f / (size_ * 0.5f)) {}

float TriangleFilter::getSize() const {
    return size_;
}

float TriangleFilter::get(float x, float y) const {
    return (1.0f - std::abs(x * inv_)) * (1.0f - std::abs(y * inv_));
}

}}}}  // namespace org::sunflow::core::filter

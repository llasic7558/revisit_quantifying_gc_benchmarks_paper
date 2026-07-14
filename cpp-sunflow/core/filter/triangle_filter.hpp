#ifndef CPP_SUNFLOW_CORE_FILTER_TRIANGLE_FILTER_HPP
#define CPP_SUNFLOW_CORE_FILTER_TRIANGLE_FILTER_HPP

#include "../filter.hpp"

namespace org { namespace sunflow { namespace core { namespace filter {

class TriangleFilter final : public Filter {
public:
    explicit TriangleFilter(float size);

    float getSize() const override;
    float get(float x, float y) const override;

private:
    float size_;
    float inv_;
};

}}}}  // namespace org::sunflow::core::filter

#endif

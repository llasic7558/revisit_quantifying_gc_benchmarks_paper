#ifndef CPP_SUNFLOW_CORE_FILTER_BOX_FILTER_HPP
#define CPP_SUNFLOW_CORE_FILTER_BOX_FILTER_HPP

#include "../filter.hpp"

namespace org { namespace sunflow { namespace core { namespace filter {

class BoxFilter final : public Filter {
public:
    explicit BoxFilter(float size);

    float getSize() const override;
    float get(float x, float y) const override;

private:
    float size_;
};

}}}}  // namespace org::sunflow::core::filter

#endif

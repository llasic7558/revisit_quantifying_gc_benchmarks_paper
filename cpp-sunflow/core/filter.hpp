#ifndef CPP_SUNFLOW_CORE_FILTER_HPP
#define CPP_SUNFLOW_CORE_FILTER_HPP

namespace org { namespace sunflow { namespace core {

class Filter {
public:
    virtual ~Filter() = default;
    virtual float getSize() const = 0;
    virtual float get(float x, float y) const = 0;
};

}}}  // namespace org::sunflow::core

#endif

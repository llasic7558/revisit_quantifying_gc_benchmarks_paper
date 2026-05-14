#ifndef CPP_BIOJAVA_A3_COMPOUND_SET_HPP
#define CPP_BIOJAVA_A3_COMPOUND_SET_HPP

#include <memory>
#include <string>

template <typename C>
class CompoundSet {
public:
    virtual ~CompoundSet() = default;
    virtual std::shared_ptr<C> getCompoundForString(const std::string& s) const = 0;
};

#endif

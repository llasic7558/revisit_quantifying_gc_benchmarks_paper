#ifndef CPP_BIOJAVA_A3_SEQUENCE_HPP
#define CPP_BIOJAVA_A3_SEQUENCE_HPP

#include <memory>
#include <string>

template <typename C>
class AbstractSequence {
public:
    virtual ~AbstractSequence() = default;
    virtual std::size_t length() const = 0;
    virtual std::shared_ptr<C> compoundAt(std::size_t i) const = 0;
    virtual const std::string& header() const = 0;
};

#endif

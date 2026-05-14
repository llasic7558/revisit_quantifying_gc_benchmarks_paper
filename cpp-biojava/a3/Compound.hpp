#ifndef CPP_BIOJAVA_A3_COMPOUND_HPP
#define CPP_BIOJAVA_A3_COMPOUND_HPP

#include <string>

class Compound {
public:
    virtual ~Compound() = default;
    virtual std::string shortName() const = 0;
    virtual std::string longName()  const = 0;
    virtual double molecularWeight() const = 0;
};

#endif

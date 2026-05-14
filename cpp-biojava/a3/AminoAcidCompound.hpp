#ifndef CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_HPP
#define CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_HPP

#include "Compound.hpp"
#include <memory>
#include <string>

class AminoAcidCompound : public Compound {
public:
    AminoAcidCompound(char oneLetter, std::string shortName_, std::string longName_, double mw);

    std::string shortName() const override { return shortName_; }
    std::string longName()  const override { return longName_; }
    double molecularWeight() const override { return mw_; }

    char oneLetter() const { return oneLetter_; }

private:
    char oneLetter_;
    std::string shortName_;
    std::string longName_;
    double mw_;
};

using AminoAcidCompoundPtr = std::shared_ptr<AminoAcidCompound>;

#endif

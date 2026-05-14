#ifndef CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_SET_HPP
#define CPP_BIOJAVA_A3_AMINO_ACID_COMPOUND_SET_HPP

#include "AminoAcidCompound.hpp"
#include "CompoundSet.hpp"
#include <memory>
#include <string>
#include <unordered_map>

class AminoAcidCompoundSet : public CompoundSet<AminoAcidCompound> {
public:
    static const AminoAcidCompoundSet& instance();

    AminoAcidCompoundPtr getCompoundForString(const std::string& s) const override;

private:
    AminoAcidCompoundSet();
    std::unordered_map<std::string, AminoAcidCompoundPtr> by_short_;
};

#endif

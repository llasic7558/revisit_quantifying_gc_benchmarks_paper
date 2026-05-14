#ifndef CPP_BIOJAVA_A3_PROTEIN_SEQUENCE_HPP
#define CPP_BIOJAVA_A3_PROTEIN_SEQUENCE_HPP

#include "AminoAcidCompound.hpp"
#include "Sequence.hpp"
#include <memory>
#include <string>
#include <vector>

class ProteinSequence : public AbstractSequence<AminoAcidCompound> {
public:
    ProteinSequence(std::string header, std::string cleanedSequence);

    std::size_t length() const override { return compounds_.size(); }
    std::shared_ptr<AminoAcidCompound> compoundAt(std::size_t i) const override { return compounds_[i]; }
    const std::string& header() const override { return header_; }

    // For property calculations: the cleanedSequence INCLUDES gap '-' for non-canonical
    // positions, matching c-biojava's semantics (net-charge reads literal first/last chars).
    const std::string& cleanedSequence() const { return cleanedSequence_; }
    const std::vector<AminoAcidCompoundPtr>& compounds() const { return compounds_; }

private:
    std::string header_;
    std::string cleanedSequence_;
    std::vector<AminoAcidCompoundPtr> compounds_;
};

using ProteinSequencePtr = std::shared_ptr<ProteinSequence>;

// Mirrors c-biojava/fasta.c:fasta_clean_sequence semantics:
//   - strip whitespace
//   - uppercase
//   - replace non-canonical with '-'
void clean_sequence(std::string& residues);

#endif

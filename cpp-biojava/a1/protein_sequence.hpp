#ifndef CPP_BIOJAVA_A1_PROTEIN_SEQUENCE_HPP
#define CPP_BIOJAVA_A1_PROTEIN_SEQUENCE_HPP

#include <memory>
#include <string>

// A1 rule: this class is heap-allocated via make_shared, never on the stack.
// Matches Java's "every object is heap-allocated".
class ProteinSequence {
public:
    std::string name;
    std::string residues;  // cleaned, uppercase 1-letter codes (gaps kept as '-')

    std::size_t length() const { return residues.size(); }
};

using ProteinSequencePtr = std::shared_ptr<ProteinSequence>;

// Mirrors c-biojava/fasta.c:fasta_clean_sequence semantics:
//   - strip ASCII whitespace (space, tab, \r, \n, \v, \f)
//   - uppercase letters
//   - replace non-canonical chars with '-' (REPLACE, not strip; gaps matter
//     because net-charge uses literal first/last chars)
void clean_sequence(std::string& residues);

#endif

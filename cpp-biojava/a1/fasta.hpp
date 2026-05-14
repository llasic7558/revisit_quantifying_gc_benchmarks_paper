#ifndef CPP_BIOJAVA_A1_FASTA_HPP
#define CPP_BIOJAVA_A1_FASTA_HPP

#include "protein_sequence.hpp"
#include <cstdio>
#include <memory>
#include <string>

class FastaReader {
public:
    static std::shared_ptr<FastaReader> open(const std::string& path);
    ~FastaReader();

    // Returns nullptr on EOF. A1 rule: every record is its own heap object.
    ProteinSequencePtr next_sequence();

private:
    FastaReader() = default;
    std::FILE* fp_ = nullptr;
    std::string peeked_header_;
    bool has_peeked_ = false;
};

#endif

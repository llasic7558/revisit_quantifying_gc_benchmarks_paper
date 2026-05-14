#include "ProteinSequence.hpp"
#include "AminoAcidCompoundSet.hpp"
#include <cstring>

static const char canonical_20[] = "ARNDCEQGHILKMFPSTWYV";

static bool is_canonical(char c) {
    return std::strchr(canonical_20, c) != nullptr;
}

void clean_sequence(std::string& residues) {
    std::size_t write = 0;
    for (char raw : residues) {
        unsigned char c = static_cast<unsigned char>(raw);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
        if (!is_canonical(static_cast<char>(c))) c = '-';
        residues[write++] = static_cast<char>(c);
    }
    residues.resize(write);
}

ProteinSequence::ProteinSequence(std::string header, std::string cleanedSequence)
    : header_(std::move(header)), cleanedSequence_(std::move(cleanedSequence)) {
    // A3's characteristic allocation pattern: one interned shared_ptr<AminoAcidCompound>
    // per canonical residue. Gap '-' positions are NOT represented in compounds_ (matches
    // BioJava semantics where ProteinSequence only holds real amino acids).
    const auto& set = AminoAcidCompoundSet::instance();
    compounds_.reserve(cleanedSequence_.size());
    for (char c : cleanedSequence_) {
        if (c == '-') continue;
        std::string s(1, c);
        if (auto p = set.getCompoundForString(s)) compounds_.push_back(std::move(p));
    }
}

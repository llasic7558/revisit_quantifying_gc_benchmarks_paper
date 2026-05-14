#ifndef CPP_BIOJAVA_A3_FASTA_READER_HPP
#define CPP_BIOJAVA_A3_FASTA_READER_HPP

#include "ProteinSequence.hpp"
#include <cstdio>
#include <memory>
#include <string>

class AbstractSequenceReader {
public:
    virtual ~AbstractSequenceReader() = default;
    virtual ProteinSequencePtr nextSequence() = 0;
};

class FastaReader : public AbstractSequenceReader {
public:
    static std::shared_ptr<FastaReader> open(const std::string& path);
    ~FastaReader() override;

    ProteinSequencePtr nextSequence() override;

private:
    FastaReader() = default;
    std::FILE* fp_ = nullptr;
    std::string peeked_header_;
    bool has_peeked_ = false;
};

#endif

#include "fasta.hpp"
#include <cstdlib>
#include <cstring>

#include <sys/types.h>
// getline is POSIX, not standard C++; declared in <cstdio> via <stdio.h>
#include <stdio.h>

std::shared_ptr<FastaReader> FastaReader::open(const std::string& path) {
    auto r = std::shared_ptr<FastaReader>(new FastaReader);  // private ctor: can't make_shared directly
    r->fp_ = std::fopen(path.c_str(), "r");
    if (!r->fp_) return nullptr;
    return r;
}

FastaReader::~FastaReader() {
    if (fp_) std::fclose(fp_);
}

ProteinSequencePtr FastaReader::next_sequence() {
    if (!fp_) return nullptr;

    auto seq = std::make_shared<ProteinSequence>();

again:
    seq->name.clear();
    seq->residues.clear();

    if (!has_peeked_) {
        char* line = nullptr;
        std::size_t cap = 0;
        ssize_t got;
        while ((got = getline(&line, &cap, fp_)) != -1) {
            if (line[0] == '>') {
                peeked_header_.assign(line, static_cast<std::size_t>(got));
                break;
            }
        }
        std::free(line);
        if (got == -1) return nullptr;  // EOF
    }
    has_peeked_ = false;

    // Extract name: header minus '>' and trailing \r\n
    const char* p = peeked_header_.c_str() + 1;
    const char* end = p;
    while (*end && *end != '\r' && *end != '\n') end++;
    seq->name.assign(p, static_cast<std::size_t>(end - p));

    // Read body lines until next '>' or EOF
    char* line = nullptr;
    std::size_t cap = 0;
    ssize_t got;
    while ((got = getline(&line, &cap, fp_)) != -1) {
        if (line[0] == '>') {
            peeked_header_.assign(line, static_cast<std::size_t>(got));
            has_peeked_ = true;
            break;
        }
        seq->residues.append(line, static_cast<std::size_t>(got));
    }
    std::free(line);

    clean_sequence(seq->residues);
    if (seq->residues.empty()) goto again;
    return seq;
}

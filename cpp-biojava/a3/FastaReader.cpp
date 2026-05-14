#include "FastaReader.hpp"
#include <cstdlib>
#include <cstring>
#include <stdio.h>  // POSIX getline

std::shared_ptr<FastaReader> FastaReader::open(const std::string& path) {
    auto r = std::shared_ptr<FastaReader>(new FastaReader);
    r->fp_ = std::fopen(path.c_str(), "r");
    if (!r->fp_) return nullptr;
    return r;
}

FastaReader::~FastaReader() { if (fp_) std::fclose(fp_); }

ProteinSequencePtr FastaReader::nextSequence() {
    if (!fp_) return nullptr;

    std::string header;
    std::string residues;

again:
    header.clear();
    residues.clear();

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
        if (got == -1) return nullptr;
    }
    has_peeked_ = false;

    {
        const char* p = peeked_header_.c_str() + 1;
        const char* end = p;
        while (*end && *end != '\r' && *end != '\n') end++;
        header.assign(p, static_cast<std::size_t>(end - p));
    }

    char* line = nullptr;
    std::size_t cap = 0;
    ssize_t got;
    while ((got = getline(&line, &cap, fp_)) != -1) {
        if (line[0] == '>') {
            peeked_header_.assign(line, static_cast<std::size_t>(got));
            has_peeked_ = true;
            break;
        }
        residues.append(line, static_cast<std::size_t>(got));
    }
    std::free(line);

    clean_sequence(residues);
    if (residues.empty()) goto again;

    return std::make_shared<ProteinSequence>(std::move(header), std::move(residues));
}

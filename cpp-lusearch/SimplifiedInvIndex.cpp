// Gated behind CPP_LUSEARCH_LEGACY_FORMAT (Phase 3 Task 13).
#include "SimplifiedInvIndex.hpp"

#ifdef CPP_LUSEARCH_LEGACY_FORMAT

#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <memory>
#include <utility>

namespace cpplusearch {

namespace {

template <typename T>
T read_scalar(std::ifstream& f, const std::string& path) {
    T v;
    f.read(reinterpret_cast<char*>(&v), sizeof(T));
    if (!f) throw std::runtime_error("short read at " + path);
    return v;
}

}  // namespace

std::shared_ptr<SimplifiedInvIndex>
SimplifiedInvIndex::load(const std::string& dir) {
    auto idx = std::shared_ptr<SimplifiedInvIndex>(new SimplifiedInvIndex());

    const std::string ipath = dir + "/index.bin";
    std::ifstream f(ipath, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + ipath);

    uint32_t num_terms = read_scalar<uint32_t>(f, ipath);
    idx->numDocs_      = static_cast<int>(read_scalar<uint32_t>(f, ipath));

    idx->terms_.reserve(num_terms);
    for (uint32_t i = 0; i < num_terms; i++) {
        uint16_t tlen = read_scalar<uint16_t>(f, ipath);
        std::vector<uint8_t> tbytes(tlen);
        if (tlen > 0) {
            f.read(reinterpret_cast<char*>(tbytes.data()), tlen);
            if (!f) throw std::runtime_error("short read (term bytes) in " + ipath);
        }
        uint32_t doc_count = read_scalar<uint32_t>(f, ipath);

        TermEntry entry;
        entry.term = std::make_shared<lucene::BytesRef>(tbytes);
        entry.postings.resize(doc_count);
        for (uint32_t j = 0; j < doc_count; j++) {
            entry.postings[j].docId    = read_scalar<uint32_t>(f, ipath);
            entry.postings[j].termFreq = read_scalar<uint32_t>(f, ipath);
        }
        idx->terms_.push_back(std::move(entry));
    }
    f.close();

    // Derived
    int64_t sum = 0;
    for (const auto& te : idx->terms_) {
        for (const auto& p : te.postings) {
            sum += p.termFreq;
        }
    }
    idx->sumTotalTermFreq_ = sum;
    idx->avgDocLength_ = idx->numDocs_ > 0
        ? static_cast<float>(static_cast<double>(sum) / static_cast<double>(idx->numDocs_))
        : 0.0f;

    // Optional norms.bin
    const std::string npath = dir + "/norms.bin";
    std::ifstream nf(npath, std::ios::binary);
    if (nf) {
        uint32_t n_docs = read_scalar<uint32_t>(nf, npath);
        if (static_cast<int>(n_docs) != idx->numDocs_) {
            throw std::runtime_error("norms.bin num_docs mismatch in " + npath);
        }
        auto buf = std::make_shared<std::vector<uint8_t>>(n_docs);
        nf.read(reinterpret_cast<char*>(buf->data()), n_docs);
        if (!nf) throw std::runtime_error("short read (norms) in " + npath);
        idx->norms_ = std::move(buf);
    }

    return idx;
}

int SimplifiedInvIndex::numTerms() const { return static_cast<int>(terms_.size()); }
int SimplifiedInvIndex::numDocs() const { return numDocs_; }
int64_t SimplifiedInvIndex::sumTotalTermFreq() const { return sumTotalTermFreq_; }
float SimplifiedInvIndex::avgDocLength() const { return avgDocLength_; }

const TermEntry* SimplifiedInvIndex::lookup(const lucene::BytesRef& term) const {
    // Binary search — terms are lexicographically sorted per INDEX_FORMAT.md.
    int lo = 0, hi = static_cast<int>(terms_.size()) - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = terms_[static_cast<std::size_t>(mid)].term->compareTo(term);
        if (cmp == 0) return &terms_[static_cast<std::size_t>(mid)];
        if (cmp < 0)  lo = mid + 1;
        else          hi = mid - 1;
    }
    return nullptr;
}

const std::vector<uint8_t>* SimplifiedInvIndex::norms() const {
    return norms_ ? norms_.get() : nullptr;
}

const std::vector<TermEntry>& SimplifiedInvIndex::allTerms() const {
    return terms_;
}

}  // namespace cpplusearch

#endif  // CPP_LUSEARCH_LEGACY_FORMAT

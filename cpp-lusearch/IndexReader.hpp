#ifndef CPP_LUSEARCH_INDEX_READER_HPP
#define CPP_LUSEARCH_INDEX_READER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.IndexReader,
// narrowed to what cpp-lusearch's search path needs (per REACHABLE_SET.md).

#include "Term.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace cpplusearch {

class IndexReader {
public:
    virtual ~IndexReader() = default;

    // Number of undeleted docs. cpp-lusearch has no deletions, so == maxDoc().
    virtual int numDocs() const = 0;

    // Total doc slots (including deleted in a fuller Lucene; same as numDocs for us).
    virtual int maxDoc() const = 0;

    // Number of docs containing the given term.
    virtual int64_t docFreq(const lucene::Term& term) const = 0;

    // Sum of term_freq for term across all docs.
    virtual int64_t totalTermFreq(const lucene::Term& term) const = 0;

    // Retrieve stored field value for a document.
    // Returns std::nullopt if the reader has no stored fields (e.g. SimplifiedInvIndex).
    virtual std::optional<std::string> storedField(int docId, const std::string& field) const = 0;

    // No-op for in-memory readers; virtual for future file-backed impls.
    virtual void close() {}
};

}  // namespace cpplusearch

#endif

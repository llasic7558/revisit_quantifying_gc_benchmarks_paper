#ifndef CPP_LUSEARCH_LEAF_READER_HPP
#define CPP_LUSEARCH_LEAF_READER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.LeafReader.
// Abstract — a single segment's IndexReader. SegmentReader is the concrete.

#include "IndexReader.hpp"
#include "Terms.hpp"
#include <memory>
#include <string>

namespace cpplusearch {

class LeafReader : public IndexReader {
public:
    // Per-field Terms accessor. Returns nullptr if the field isn't indexed.
    virtual std::shared_ptr<Terms> terms(const std::string& field) const = 0;

    // Per-field, per-doc norm byte for BM25 scoring. Returns 0 if the field
    // has no norms or docId is out of range.
    virtual uint8_t normForDoc(const std::string& field, int docId) const = 0;
};

}  // namespace cpplusearch

#endif

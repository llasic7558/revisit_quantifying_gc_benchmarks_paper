#ifndef CPP_COMMON_LUCENE_TOP_DOCS_HPP
#define CPP_COMMON_LUCENE_TOP_DOCS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TopDocs.
// Plain result container: TotalHits + an ordered array of ScoreDoc.
// TopDocs::merge (multi-shard result merging) is Rule 4 — Phase δ is single-
// segment. scoreDocs[] is stored as std::vector<ScoreDoc> instead of a raw
// C-style array because the vector's owned storage simplifies lifetime
// management across thread boundaries in Phase δ's main.cpp.

#include "ScoreDoc.hpp"
#include "TotalHits.hpp"
#include <vector>
#include <utility>

namespace lucene {

class TopDocs {
public:
    TotalHits                totalHits;
    std::vector<ScoreDoc>    scoreDocs;  // owned; sorted by score desc, docID asc

    TopDocs() = default;
    TopDocs(TotalHits th, std::vector<ScoreDoc> docs)
        : totalHits(th), scoreDocs(std::move(docs)) {}
};

}  // namespace lucene

#endif

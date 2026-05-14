#ifndef CPP_LUSEARCH_INDEX_SEARCHER_HPP
#define CPP_LUSEARCH_INDEX_SEARCHER_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.IndexSearcher,
// narrowed to the Phase γ search path. Rewrite, caching, executor, and
// Collector-based search are NOT ported (Rule 4). Phase δ adds the
// Collector-based search(Query, int N) → TopDocs.

#include "IndexReader.hpp"
#include "SegmentReader.hpp"
#include "CollectionStatistics.hpp"
#include "Query.hpp"
#include "ScoreMode.hpp"
#include "TermStatistics.hpp"
#include "Term.hpp"
#include "TopDocs.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace lucene {
class LeafCollector;    // full include in IndexSearcher.cpp only
class Similarity;       // same
class Weight;           // already referenced via shared_ptr return types
}  // namespace lucene

namespace cpplusearch {
class DirectoryReader;  // forward — multi-segment ctor (Phase 3 Task 9)

class IndexSearcher {
public:
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    // Legacy single-segment ctor. Gated behind CPP_LUSEARCH_LEGACY_FORMAT
    // (Phase 3 Task 13). Production code uses DirectoryReader ctor below.
    explicit IndexSearcher(std::shared_ptr<SegmentReader> reader);
#endif

    // Multi-segment ctor backed by DirectoryReader (Phase 3 Task 9).
    explicit IndexSearcher(std::shared_ptr<DirectoryReader> reader);

    // Returns the top-level IndexReader (DirectoryReader in production;
    // SegmentReader when CPP_LUSEARCH_LEGACY_FORMAT is set).
    IndexReader& getIndexReader() const;
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    SegmentReader& getLeafReader() const { return *reader_; }
#endif

    void setSimilarity(std::shared_ptr<lucene::Similarity> sim) {
        similarity_ = std::move(sim);
    }
    lucene::Similarity& getSimilarity() const { return *similarity_; }

    // HOT — 1 sample at .collectionStatistics in profile.
    lucene::CollectionStatistics collectionStatistics(const std::string& field) const;

    // HOT — called by every TermWeight construction.
    lucene::TermStatistics termStatistics(
        const lucene::Term& term,
        int64_t docFreq,
        int64_t totalTermFreq) const;

    // Core entry point for Phase γ. Parses Query into Weight into Scorer,
    // feeds every matching doc into `collector`.
    void search(std::shared_ptr<lucene::Query> query,
                lucene::LeafCollector& collector,
                lucene::ScoreMode scoreMode = lucene::ScoreMode::COMPLETE);

    // Convenience overload matching Java's IndexSearcher.search(Query, int):
    // runs the query through a TopScoreDocCollector sized to `topN` and
    // returns the resulting TopDocs. Used by main.cpp + by tests.
    lucene::TopDocs search(std::shared_ptr<lucene::Query> query, int topN,
                           lucene::ScoreMode scoreMode = lucene::ScoreMode::COMPLETE);

    std::shared_ptr<lucene::Weight> createWeight(
        std::shared_ptr<lucene::Query> query,
        lucene::ScoreMode scoreMode,
        float boost);

private:
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    // Single-segment path (legacy). Null when dirReader_ is set.
    std::shared_ptr<SegmentReader>          reader_;
#endif
    // Multi-segment path. Non-null when constructed via DirectoryReader ctor.
    std::shared_ptr<DirectoryReader>        dirReader_;
    std::shared_ptr<lucene::Similarity>     similarity_;
};

}  // namespace cpplusearch

#endif

#include "IndexSearcher.hpp"
#include "BM25Similarity.hpp"
#include "BulkScorer.hpp"
#include "DirectoryReader.hpp"
#include "LeafCollector.hpp"
#include "LuceneSegmentReader.hpp"
#include "Scorer.hpp"
#include "Similarity.hpp"
#include "TopScoreDocCollector.hpp"
#include "Weight.hpp"
#include <memory>
#include <utility>

namespace cpplusearch {

#ifdef CPP_LUSEARCH_LEGACY_FORMAT
IndexSearcher::IndexSearcher(std::shared_ptr<SegmentReader> reader)
    : reader_(std::move(reader)),
      dirReader_(nullptr),
      similarity_(std::make_shared<lucene::BM25Similarity>()) {}
#endif

IndexSearcher::IndexSearcher(std::shared_ptr<DirectoryReader> reader)
    : dirReader_(std::move(reader)),
      similarity_(std::make_shared<lucene::BM25Similarity>()) {}

IndexReader& IndexSearcher::getIndexReader() const {
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    if (!dirReader_) return static_cast<IndexReader&>(*reader_);
#endif
    return static_cast<IndexReader&>(*dirReader_);
}

lucene::CollectionStatistics IndexSearcher::collectionStatistics(
        const std::string& field) const {
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    if (!dirReader_) {
        // Legacy single-segment path.
        const auto& idx = reader_->rawIndex();
        int64_t maxDoc   = reader_->maxDoc();
        int64_t docCount = reader_->numDocs();
        int64_t sumTTF   = idx.sumTotalTermFreq();
        // BM25Similarity::scorer reads only docCount + sumTotalTermFreq for the
        // avgDocLength / IDF calculation; sumDocFreq is not consulted for scoring
        // at Phase δ. Approximating sumDocFreq = sumTTF has no effect on scores.
        int64_t sumDocFreq = sumTTF;
        return lucene::CollectionStatistics(field, maxDoc, docCount, sumTTF, sumDocFreq);
    }
#endif
    // Multi-segment path: sum stats across all leaves.
    int64_t maxDoc   = dirReader_->maxDoc();
    int64_t docCount = 0;
    int64_t sumTTF   = 0;
    for (const auto& leaf : dirReader_->leaves()) {
        auto t = leaf->terms(field);
        if (t) {
            docCount += t->getDocCount();
            sumTTF   += t->getSumTotalTermFreq();
        }
    }
    int64_t sumDocFreq = sumTTF;
    return lucene::CollectionStatistics(field, maxDoc, docCount, sumTTF, sumDocFreq);
}

lucene::TermStatistics IndexSearcher::termStatistics(
        const lucene::Term& term,
        int64_t docFreq,
        int64_t totalTermFreq) const {
    return lucene::TermStatistics(term.bytes, docFreq, totalTermFreq);
}

std::shared_ptr<lucene::Weight> IndexSearcher::createWeight(
        std::shared_ptr<lucene::Query> query,
        lucene::ScoreMode scoreMode,
        float boost) {
    return query->createWeight(*this, scoreMode, boost);
}

void IndexSearcher::search(
        std::shared_ptr<lucene::Query> query,
        lucene::LeafCollector& collector,
        lucene::ScoreMode scoreMode) {
    auto weight = createWeight(std::move(query), scoreMode, 1.0f);
#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    if (!dirReader_) {
        // Legacy single-segment path.
        auto bulk = weight->bulkScorer(*reader_);
        if (!bulk) return;
        bulk->scoreAll(collector);
        return;
    }
#endif
    // Multi-segment path: score each leaf into the shared collector.
    for (const auto& leaf : dirReader_->leaves()) {
        auto bulk = weight->bulkScorer(*leaf);
        if (!bulk) continue;
        bulk->scoreAll(collector);
    }
}

lucene::TopDocs IndexSearcher::search(
        std::shared_ptr<lucene::Query> query,
        int topN,
        lucene::ScoreMode scoreMode) {
    auto collector = lucene::TopScoreDocCollector::create(topN);
    auto weight = createWeight(std::move(query), scoreMode, 1.0f);

#ifdef CPP_LUSEARCH_LEGACY_FORMAT
    if (!dirReader_) {
        // Legacy single-segment path (Collector::getLeafCollector + scoreAll).
        // Java's IndexSearcher does this inside search(Query, Collector); ours
        // inlines because we have one leaf.
        auto leafCol = collector->getLeafCollector(*reader_);
        auto bulk    = weight->bulkScorer(*reader_);
        if (bulk) {
            bulk->scoreAll(*leafCol);
        }
        return collector->topDocs();
    }
#endif
    // Multi-segment path: iterate leaves, pass docBase for global-docID rebasing.
    const auto& leaves   = dirReader_->leaves();
    const auto& docBases = dirReader_->docBases();
    for (size_t i = 0; i < leaves.size(); ++i) {
        auto& leaf      = *leaves[i];
        int   docBase   = docBases[i];
        auto  leafCol   = collector->getLeafCollector(leaf, docBase);
        auto  bulk      = weight->bulkScorer(leaf);
        if (bulk) {
            bulk->scoreAll(*leafCol);
        }
    }
    return collector->topDocs();
}

}  // namespace cpplusearch

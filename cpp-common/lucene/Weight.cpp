#include "Weight.hpp"
#include "Scorer.hpp"
#include "LeafCollector.hpp"
#include <memory>
#include <utility>

namespace lucene {

std::shared_ptr<BulkScorer> Weight::bulkScorer(cpplusearch::LeafReader& reader) {
    auto s = scorer(reader);
    if (!s) return nullptr;
    return std::make_shared<DefaultBulkScorer>(std::move(s));
}

DefaultBulkScorer::DefaultBulkScorer(std::shared_ptr<Scorer> scorer)
    : scorer_(std::move(scorer)), iterator_(&scorer_->iterator()) {}

// Transliterated from Lucene's Weight.DefaultBulkScorer.scoreAll / scoreRange.
// HOT: ~10 samples at scoreAll in the JFR profile (REACHABLE_SET §2).
int DefaultBulkScorer::score(LeafCollector& collector, int min, int max) {
    collector.setScorer(*scorer_);
    int doc = iterator_->docID();
    if (doc < min) {
        doc = iterator_->advance(min);
    }
    scoreRange(collector, *iterator_, doc, max);
    return iterator_->docID();
}

void DefaultBulkScorer::scoreRange(
        LeafCollector& collector,
        DocIdSetIterator& iterator,
        int currentDoc,
        int end) {
    while (currentDoc < end) {
        collector.collect(currentDoc);
        currentDoc = iterator.nextDoc();
    }
}

int64_t DefaultBulkScorer::cost() const {
    return iterator_->cost();
}

}  // namespace lucene

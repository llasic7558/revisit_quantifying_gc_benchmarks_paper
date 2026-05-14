#include "TopScoreDocCollector.hpp"
#include "HitQueue.hpp"
#include "LeafCollector.hpp"
#include "Scorer.hpp"
#include <stdexcept>
#include <memory>

namespace lucene {

// Nested LeafCollector — defined in .cpp since it has no callers outside.
class SimpleTopScoreDocLeafCollector : public LeafCollector {
public:
    explicit SimpleTopScoreDocLeafCollector(TopScoreDocCollector& parent)
        : parent_(parent), scorer_(nullptr) {}

    void setScorer(Scorer& scorer) override {
        scorer_ = &scorer;
    }

    // HOT — the .collect site that appears as
    // `TopScoreDocCollector$SimpleTopScoreDocCollector$1.collect` in the JFR
    // profile (4 samples).
    void collect(int doc) override {
        float score = scorer_->score();

        // Lucene asserts score >= 0 in debug builds. Skip NaN check — our
        // BM25Scorer never produces NaN on real inputs.

        parent_.totalHits_++;

        // The HOT inner loop, transliterated from Java:
        //   if (score <= pqTop.score) return;
        //   pqTop.doc = doc + docBase;
        //   pqTop.score = score;
        //   pqTop = pq.updateTop();
        //
        // Because pq_ was pre-populated with sentinel ScoreDocs whose score
        // is -inf, the first `numHits` real hits always beat the sentinel.
        if (score <= parent_.pqTop_->score) {
            return;
        }
        parent_.pqTop_->doc = doc + parent_.docBase_;
        parent_.pqTop_->score = score;

        // HitQueue::updateTop requires the downcast — pq_ is declared as
        // PriorityQueue<shared_ptr<ScoreDoc>>* here, but we know it's a
        // HitQueue. Cast once.
        auto* hq = static_cast<HitQueue*>(parent_.pq_.get());
        parent_.pqTop_ = hq->updateTop();
    }

private:
    TopScoreDocCollector& parent_;
    Scorer*               scorer_;  // non-owning; lifetime bounded by search
};

TopScoreDocCollector::TopScoreDocCollector(int numHits)
    : TopDocsCollector(std::make_shared<HitQueue>(numHits, /*prePopulate*/ true)),
      pqTop_(nullptr),
      docBase_(0),
      minCompetitiveScore_(0.0f) {}

std::shared_ptr<TopScoreDocCollector>
TopScoreDocCollector::create(int numHits) {
    if (numHits <= 0) {
        throw std::invalid_argument(
            "TopScoreDocCollector::create: numHits must be > 0");
    }
    // Cannot std::make_shared on a protected ctor; use new + shared_ptr.
    return std::shared_ptr<TopScoreDocCollector>(
        new TopScoreDocCollector(numHits));
}

std::shared_ptr<LeafCollector> TopScoreDocCollector::getLeafCollector(
        cpplusearch::LeafReader& /*leaf*/, int docBase) {
    // Cache pqTop for the per-doc fast path. Set docBase for multi-segment
    // global-docID rebasing (0 for single-segment legacy path).
    docBase_ = docBase;
    minCompetitiveScore_ = 0.0f;
    pqTop_ = pq_->top();
    return std::make_shared<SimpleTopScoreDocLeafCollector>(*this);
}

}  // namespace lucene

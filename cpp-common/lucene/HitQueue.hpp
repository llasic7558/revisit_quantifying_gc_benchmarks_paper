#ifndef CPP_COMMON_LUCENE_HIT_QUEUE_HPP
#define CPP_COMMON_LUCENE_HIT_QUEUE_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.HitQueue.
// Concrete PriorityQueue<shared_ptr<ScoreDoc>> — min-heap ordered by score
// ascending, docID descending (so that pop() removes the *lowest*-scoring
// / highest-docID entry; the top element is the one most easily displaced
// by a better hit during collection).
//
// When constructed with prePopulate=true the heap is filled with sentinel
// ScoreDocs (doc=INT_MAX, score=-infinity) so TopScoreDocCollector can treat
// the queue as always-full and call updateTop() instead of add() on every
// incoming doc — this avoids a size() + capacity check in the HOT collect path.

#include "PriorityQueue.hpp"
#include "ScoreDoc.hpp"
#include <memory>

namespace lucene {

class HitQueue : public PriorityQueue<std::shared_ptr<ScoreDoc>> {
public:
    // size: maximum number of hits retained.
    // prePopulate: if true, fill with sentinels (see class doc).
    explicit HitQueue(int size, bool prePopulate);

    // Equivalent to Lucene's updateTop(): caller mutated top()->doc/score
    // in place, now re-sift. Returns the (possibly new) top.
    std::shared_ptr<ScoreDoc> updateTop();

protected:
    // Transliterated from Lucene's HitQueue.lessThan:
    //   return a.score == b.score ? a.doc > b.doc : a.score < b.score;
    bool lessThan(const std::shared_ptr<ScoreDoc>& a,
                  const std::shared_ptr<ScoreDoc>& b) const override;
};

}  // namespace lucene

#endif

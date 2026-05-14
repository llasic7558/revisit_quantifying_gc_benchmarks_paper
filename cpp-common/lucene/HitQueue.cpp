#include "HitQueue.hpp"
#include <climits>
#include <limits>
#include <memory>

namespace lucene {

HitQueue::HitQueue(int size, bool prePopulate)
    : PriorityQueue<std::shared_ptr<ScoreDoc>>(size) {
    if (prePopulate) {
        // Pre-fill with sentinels. The sentinel score is -infinity and doc
        // is INT_MAX so any real hit will beat the sentinel under lessThan
        // (sentinel.score < real.score => sentinel is "less"; or, on score
        // tie which won't happen with -inf, sentinel.doc > real.doc =>
        // sentinel wins "less" and gets replaced).
        for (int i = 0; i < size; i++) {
            auto sentinel = std::make_shared<ScoreDoc>(
                /*doc*/ INT_MAX,
                /*score*/ -std::numeric_limits<float>::infinity());
            // Use add() directly so size_ is incremented by the PQ base.
            add(sentinel);
        }
    }
}

bool HitQueue::lessThan(const std::shared_ptr<ScoreDoc>& a,
                        const std::shared_ptr<ScoreDoc>& b) const {
    if (a->score == b->score) {
        return a->doc > b->doc;
    }
    return a->score < b->score;
}

// Transliterated from Lucene's PriorityQueue.updateTop: assume the top
// element's fields were mutated in place; re-sift it down.
std::shared_ptr<ScoreDoc> HitQueue::updateTop() {
    downHeap(1);
    return heap_[1];
}

}  // namespace lucene

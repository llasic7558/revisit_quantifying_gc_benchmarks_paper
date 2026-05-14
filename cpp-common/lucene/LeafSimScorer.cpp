#include "LeafSimScorer.hpp"
#include <functional>
#include <memory>
#include <utility>

namespace lucene {

LeafSimScorer::LeafSimScorer(
        std::shared_ptr<SimScorer> simScorer,
        std::function<uint8_t(int)> normsProvider,
        bool needsScores)
    : simScorer_(std::move(simScorer)),
      normsProvider_(std::move(normsProvider)),
      needsScores_(needsScores) {}

float LeafSimScorer::score(int doc, float freq) {
    if (!needsScores_) return 0.0f;
    uint8_t norm = normsProvider_ ? normsProvider_(doc) : 0;
    // Java signature: score(float freq, long norm). Widen the byte.
    return simScorer_->score(freq, static_cast<int64_t>(norm));
}

}  // namespace lucene

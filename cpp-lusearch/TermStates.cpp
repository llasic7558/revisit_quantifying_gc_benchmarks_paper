#include "TermStates.hpp"
#include "IndexReader.hpp"
#include <memory>

namespace cpplusearch {

TermStates::TermStates(int64_t docFreq, int64_t totalTermFreq)
    : docFreq_(docFreq), totalTermFreq_(totalTermFreq) {}

std::shared_ptr<TermStates> TermStates::build(
        IndexReader& topReader,
        const lucene::Term& term,
        bool /*needsScores*/) {
    // cpp-lusearch has a single-segment reader. Aggregation is just "read
    // from the one leaf". Java's version walks every LeafReaderContext.
    int64_t df  = topReader.docFreq(term);
    int64_t ttf = topReader.totalTermFreq(term);
    return std::make_shared<TermStates>(df, ttf);
}

}  // namespace cpplusearch

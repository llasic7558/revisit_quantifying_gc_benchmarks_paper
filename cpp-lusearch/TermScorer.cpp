#include "TermScorer.hpp"
#include <memory>
#include <utility>

namespace cpplusearch {

TermScorer::TermScorer(
        std::shared_ptr<lucene::Weight> weight,
        std::shared_ptr<PostingsEnum> postings,
        std::shared_ptr<lucene::LeafSimScorer> docScorer)
    : lucene::Scorer(std::move(weight)),
      postings_(std::move(postings)),
      docScorer_(std::move(docScorer)),
      iter_(postings_) {}

int TermScorer::docID() const {
    return postings_->docId();
}

int TermScorer::freq() const {
    return postings_->freq();
}

// Transliterated from Lucene's TermScorer.score():
//   return docScorer.score(postingsEnum.docID(), postingsEnum.freq());
float TermScorer::score() {
    return docScorer_->score(postings_->docId(), static_cast<float>(postings_->freq()));
}

lucene::DocIdSetIterator& TermScorer::iterator() {
    return iter_;
}

}  // namespace cpplusearch

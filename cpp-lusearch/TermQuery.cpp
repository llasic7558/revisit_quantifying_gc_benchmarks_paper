#include "TermQuery.hpp"
#include "IndexSearcher.hpp"
#include "LeafReader.hpp"
#include "TermScorer.hpp"
#include "PostingsEnum.hpp"
#include "Terms.hpp"
#include "CollectionStatistics.hpp"
#include "TermStatistics.hpp"
#include "Similarity.hpp"
#include <sstream>
#include <stdexcept>
#include <memory>
#include <utility>

namespace cpplusearch {

TermQuery::TermQuery(lucene::Term term)
    : term_(std::move(term)), perReaderTermState_(nullptr) {}

TermQuery::TermQuery(lucene::Term term, std::shared_ptr<TermStates> states)
    : term_(std::move(term)), perReaderTermState_(std::move(states)) {}

// Transliterated from Java TermQuery.createWeight:
//   final TermStates termState = perReaderTermState == null
//       ? TermStates.build(context, term, scoreMode.needsScores())
//       : perReaderTermState;
//   return new TermWeight(searcher, scoreMode, boost, termState);
std::shared_ptr<lucene::Weight> TermQuery::createWeight(
        IndexSearcher& searcher,
        lucene::ScoreMode scoreMode,
        float boost) {
    std::shared_ptr<TermStates> ts = perReaderTermState_;
    if (!ts) {
        ts = TermStates::build(searcher.getIndexReader(), term_,
                                lucene::needsScores(scoreMode));
    }
    return std::make_shared<TermWeight>(
        shared_from_this(), searcher, scoreMode, boost, ts);
}

std::string TermQuery::toString(const std::string& field) const {
    std::ostringstream oss;
    if (term_.field != field) {
        oss << term_.field << ":";
    }
    oss << term_.text();
    return oss.str();
}

// ── TermWeight ─────────────────────────────────────────────────────────

TermWeight::TermWeight(
        std::shared_ptr<TermQuery> parent,
        IndexSearcher& searcher,
        lucene::ScoreMode scoreMode,
        float boost,
        std::shared_ptr<TermStates> termStates)
    : lucene::Weight(parent),
      term_(parent->term()),
      termStates_(std::move(termStates)),
      simScorer_(nullptr),
      scoreMode_(scoreMode) {

    if (!lucene::needsScores(scoreMode_)) {
        // Fake stats path in Java; we still build a scorer with docFreq=1,
        // maxDoc=1, ttf=1 because our BM25 formula tolerates it.
        lucene::CollectionStatistics fakeCol(term_.field, 1, 1, 1, 1);
        lucene::TermStatistics       fakeTerm(term_.bytes, 1, 1);
        simScorer_ = searcher.getSimilarity().scorer(boost, fakeCol, {fakeTerm});
        return;
    }

    lucene::CollectionStatistics col = searcher.collectionStatistics(term_.field);
    if (termStates_->docFreq() > 0) {
        lucene::TermStatistics    term = searcher.termStatistics(
            term_, termStates_->docFreq(), termStates_->totalTermFreq());
        simScorer_ = searcher.getSimilarity().scorer(boost, col, {term});
    } else {
        simScorer_ = nullptr;  // no hits — no scorer
    }
}

// Transliterated from Java TermWeight.scorer(context), non-impacts branch.
std::shared_ptr<lucene::Scorer> TermWeight::scorer(LeafReader& reader) {
    if (!simScorer_) return nullptr;

    auto termsAccess = reader.terms(term_.field);
    if (!termsAccess) return nullptr;

    auto postings = termsAccess->postings(*term_.bytes);
    if (!postings) return nullptr;

    // Bind the LeafSimScorer's norm provider to LeafReader::normForDoc.
    // Capture the term field and a pointer to the reader for the closure.
    // LeafReader::normForDoc(field, doc) is virtual — works for both
    // SegmentReader (single-field) and LuceneSegmentReader (Lucene codec).
    const std::string field = term_.field;
    auto leafScorer = std::make_shared<lucene::LeafSimScorer>(
        simScorer_,
        [&reader, field](int doc) -> uint8_t {
            return reader.normForDoc(field, doc);
        },
        lucene::needsScores(scoreMode_));

    return std::make_shared<TermScorer>(shared_from_this(), postings, leafScorer);
}

}  // namespace cpplusearch

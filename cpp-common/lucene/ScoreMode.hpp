#ifndef CPP_COMMON_LUCENE_SCORE_MODE_HPP
#define CPP_COMMON_LUCENE_SCORE_MODE_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.ScoreMode.
// A subset — we only emit COMPLETE from the Phase γ IndexSearcher, but the
// enum is kept complete so Query::createWeight signatures match Lucene.

namespace lucene {

enum class ScoreMode {
    COMPLETE,             // need scores + all hits
    COMPLETE_NO_SCORES,   // need all hits but no scores
    TOP_SCORES            // need scores; may prune non-competitive hits
};

inline bool needsScores(ScoreMode m) {
    return m != ScoreMode::COMPLETE_NO_SCORES;
}

}  // namespace lucene

#endif

#ifndef CPP_COMMON_LUCENE_SCORE_DOC_HPP
#define CPP_COMMON_LUCENE_SCORE_DOC_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.ScoreDoc.
// POD-ish value type: a single scored hit.

namespace lucene {

class ScoreDoc {
public:
    int   doc;
    float score;
    int   shardIndex;  // only set by TopDocs::merge in Phase δ; default -1

    ScoreDoc() : doc(0), score(0.0f), shardIndex(-1) {}
    ScoreDoc(int d, float s) : doc(d), score(s), shardIndex(-1) {}
    ScoreDoc(int d, float s, int sh) : doc(d), score(s), shardIndex(sh) {}
};

}  // namespace lucene

#endif

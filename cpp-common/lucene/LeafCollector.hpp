#ifndef CPP_COMMON_LUCENE_LEAF_COLLECTOR_HPP
#define CPP_COMMON_LUCENE_LEAF_COLLECTOR_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.LeafCollector.
// Abstract — receives collected doc ids within a single leaf. Phase γ uses
// this minimally (DefaultBulkScorer calls setScorer + collect); Phase δ adds
// the full Collector hierarchy on top.

namespace lucene {

class Scorer;

class LeafCollector {
public:
    virtual ~LeafCollector() = default;

    // Called once before the first collect() with the scorer driving this
    // leaf. Implementations typically stash the reference to call score()
    // inside collect().
    virtual void setScorer(Scorer& scorer) = 0;

    // A doc has matched; called in doc-id-ascending order.
    virtual void collect(int doc) = 0;
};

}  // namespace lucene

#endif

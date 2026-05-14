#ifndef CPP_COMMON_LUCENE_TOTAL_HITS_HPP
#define CPP_COMMON_LUCENE_TOTAL_HITS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.TotalHits.
// Plain value type: total hit count + an enum indicating whether the count
// is exact or a lower bound. Phase δ's TopScoreDocCollector always produces
// EQUAL_TO (it does not apply a hits threshold cutoff — see Task 5 PORT_POLICY).

#include <cstdint>

namespace lucene {

class TotalHits {
public:
    enum class Relation {
        EQUAL_TO,               // count is exact
        GREATER_THAN_OR_EQUAL_TO // count is a lower bound (Phase δ: unused)
    };

    int64_t  value;
    Relation relation;

    TotalHits() : value(0), relation(Relation::EQUAL_TO) {}
    TotalHits(int64_t v, Relation r) : value(v), relation(r) {}
};

}  // namespace lucene

#endif

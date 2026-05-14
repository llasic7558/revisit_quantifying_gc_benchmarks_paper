#ifndef CPP_COMMON_LUCENE_COLLECTION_STATISTICS_HPP
#define CPP_COMMON_LUCENE_COLLECTION_STATISTICS_HPP

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.search.CollectionStatistics.
// Plain data class — field-level stats for a single indexed field.

#include <cstdint>
#include <string>
#include <utility>

namespace lucene {

class CollectionStatistics {
public:
    std::string field;
    int64_t maxDoc;
    int64_t docCount;
    int64_t sumTotalTermFreq;
    int64_t sumDocFreq;

    CollectionStatistics(std::string f, int64_t md, int64_t dc,
                          int64_t sttf, int64_t sdf)
        : field(std::move(f)), maxDoc(md), docCount(dc),
          sumTotalTermFreq(sttf), sumDocFreq(sdf) {}
};

}  // namespace lucene

#endif

#ifndef CPP_COMMON_LUCENE_INTSREF_HPP
#define CPP_COMMON_LUCENE_INTSREF_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/IntsRef.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <cstdint>
#include <vector>

namespace lucene {

class IntsRef {
public:
    std::vector<int32_t> ints;
    int offset;
    int length;

    IntsRef();
    explicit IntsRef(int capacity);
    IntsRef(const std::vector<int32_t>& v);
    IntsRef(const std::vector<int32_t>& v, int off, int len);
    IntsRef(std::initializer_list<int32_t> list);

    bool intsEquals(const IntsRef& other) const;
    int  compareTo(const IntsRef& other) const;
};

}  // namespace lucene

#endif

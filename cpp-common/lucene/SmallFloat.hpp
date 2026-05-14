#ifndef CPP_COMMON_LUCENE_SMALL_FLOAT_HPP
#define CPP_COMMON_LUCENE_SMALL_FLOAT_HPP

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/SmallFloat.java
// Byte-identical vs benchmarks/c-lusearch/norms.c (proven against Java).
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include <cstdint>

namespace lucene {
namespace SmallFloat {

uint8_t intToByte4(int32_t i);
int32_t byte4ToInt(uint8_t b);

}  // namespace SmallFloat
}  // namespace lucene

#endif

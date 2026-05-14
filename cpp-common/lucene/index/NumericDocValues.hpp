#pragma once

#include <cstdint>

#include "DocValuesIterator.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.NumericDocValues.
// Extends DocValuesIterator (which extends DocIdSetIterator) with longValue().
// Abstract base — concrete iterators are defined inside Lucene90NormsProducer.cpp.

namespace lucene::index {

class NumericDocValues : public DocValuesIterator {
 public:
  virtual ~NumericDocValues() = default;

  /**
   * Returns the numeric value for the current document ID.
   * It is illegal to call this method after advanceExact() returned false.
   */
  virtual int64_t longValue() = 0;
};

}  // namespace lucene::index

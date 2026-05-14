#pragma once

#include "../DocIdSetIterator.hpp"

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.DocValuesIterator.
// Extends DocIdSetIterator with advanceExact for exact-position iteration.

namespace lucene::index {

class DocValuesIterator : public ::lucene::DocIdSetIterator {
 public:
  virtual ~DocValuesIterator() = default;

  /**
   * Advance the iterator to exactly target and return whether target has a value.
   * target must be >= current docID() and a valid doc ID (>= 0).
   * After this method returns, docID() returns target.
   */
  virtual bool advanceExact(int target) = 0;
};

}  // namespace lucene::index

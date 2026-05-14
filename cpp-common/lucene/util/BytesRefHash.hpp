#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "../BytesRef.hpp"
#include "ByteBlockPool.hpp"

namespace lucene::util {

class BytesRefHash {
 public:
  explicit BytesRefHash(std::shared_ptr<ByteBlockPool> pool);

  int add(const lucene::BytesRef& bytes);
  int find(const lucene::BytesRef& bytes) const;
  int size() const { return count_; }

  lucene::BytesRef get(int id) const;

  /**
   * Returns the pool offset of the last term written by add().
   * Valid only immediately after add() returns a non-negative termID.
   * Used by TermsHashPerField to populate postingsArray.textStarts.
   */
  int32_t getLastTermStartOffset() const { return static_cast<int32_t>(lastTermStart_); }

  /**
   * Returns the pool offset of term `id` (the offset written at add() time).
   * Used for textStarts population.
   */
  int32_t getTermStartOffset(int id) const {
    return static_cast<int32_t>(byteStarts_[id]);
  }

  /**
   * Secondary add: intern a term that is already present in the pool at the
   * given pool offset. Returns the termID (>= 0) if new, or -(termID+1) if
   * already present (same semantics as add()).
   * Used by term-vector secondary TermsHashPerField chains.
   */
  int addByPoolOffset(int32_t textStart);

  /**
   * Reset the hash without clearing the underlying byte pool.
   * After this call, all terms are forgotten but the pool data is intact.
   */
  void clear(bool resetPool);

  /**
   * Reinitialize for reuse (clear without resetting pool).
   */
  void reinit();

  /**
   * Sort the term IDs in lexicographic order and return the sorted array.
   * Used by TermsHashPerField::sortTerms().
   */
  std::vector<int32_t> sort();

 private:
  static constexpr int DEFAULT_CAPACITY = 16;

  std::shared_ptr<ByteBlockPool> pool_;
  std::vector<int32_t> ids_;
  std::vector<int64_t> byteStarts_;
  int count_ = 0;
  int hashSize_;
  int hashHalfSize_;
  int hashMask_;
  int64_t lastTermStart_ = 0;

  int doHash(const lucene::BytesRef& bytes) const;
  int findHash(const lucene::BytesRef& bytes, int hashCode) const;
  void rehash(int newSize);
  int64_t writeToPool(const lucene::BytesRef& bytes);
  bool equalsAt(int64_t offset, const lucene::BytesRef& bytes) const;
  bool equalsAtPoolOffset(int64_t poolOffset, int64_t textStart) const;
};

}  // namespace lucene::util

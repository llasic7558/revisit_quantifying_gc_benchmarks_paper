#pragma once

// Minimal stub for org.apache.lucene.util.FixedBitSet.
// Provides only the interface needed by PushPostingsWriterBase::writeTerm().
// Full implementation deferred to a later phase.
//
// Phase 4 Task 4 (stub).

#include <cstdint>
#include <stdexcept>
#include <vector>

namespace lucene::util {

/**
 * BitSet of fixed length backed by a long[] array.
 * Only set() is implemented; all other operations throw.
 *
 * Mirrors org.apache.lucene.util.FixedBitSet.
 */
class FixedBitSet {
 public:
  explicit FixedBitSet(int numBits)
      : numBits_(numBits),
        bits_((static_cast<std::size_t>(numBits) + 63) / 64, 0ULL) {}

  /** Set the bit at index i. */
  void set(int i) {
    if (i < 0 || i >= numBits_) {
      throw std::out_of_range("FixedBitSet::set index out of range");
    }
    bits_[static_cast<std::size_t>(i) >> 6] |=
        (1ULL << (static_cast<unsigned>(i) & 63U));
  }

  /** Returns true if the bit at index i is set. */
  bool get(int i) const {
    if (i < 0 || i >= numBits_) {
      throw std::out_of_range("FixedBitSet::get index out of range");
    }
    return (bits_[static_cast<std::size_t>(i) >> 6] >>
            (static_cast<unsigned>(i) & 63U)) &
           1ULL;
  }

  int length() const { return numBits_; }

  /** Returns the number of set bits. */
  int cardinality() const {
    int count = 0;
    for (uint64_t w : bits_) {
      count += static_cast<int>(__builtin_popcountll(w));
    }
    return count;
  }

 private:
  int numBits_;
  std::vector<uint64_t> bits_;
};

}  // namespace lucene::util

#pragma once

#include <cstdint>
#include <memory>
#include <stdexcept>

#include "../../DocIdSetIterator.hpp"

// Stub for Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.IndexedDISI.
//
// IndexedDISI is a disk-based DocIdSetIterator returning the index (ordinal)
// of the current document among all documents that have a value. It underpins
// the sparse path in Lucene90NormsProducer (and sparse doc-values in general).
//
// Full port is deferred: DaCapo lusearch norms fields are dense (docsWithField
// offset == -1), so the sparse path is never exercised in practice.
// Any call to the sparse path will throw std::runtime_error at runtime.
//
// TODO(Phase 2 Task 24): full port of IndexedDISI.

namespace lucene::store {
class IndexInput;
class RandomAccessInput;
}  // namespace lucene::store

namespace lucene::codecs::lucene90 {

/**
 * Disk-based DocIdSetIterator for sparse doc-value fields.
 *
 * Stub: construction throws unconditionally.  The dense path in
 * Lucene90NormsProducer never instantiates this class for DaCapo workloads.
 */
class IndexedDISI : public lucene::DocIdSetIterator {
 public:
  /**
   * Construct from pre-sliced inputs.
   * Throws std::runtime_error — full implementation deferred.
   */
  IndexedDISI(std::shared_ptr<lucene::store::IndexInput> /*disiInput*/,
              std::shared_ptr<lucene::store::RandomAccessInput> /*jumpTable*/,
              int16_t /*jumpTableEntryCount*/,
              int8_t /*denseRankPower*/,
              int /*cost*/) {
    throw std::runtime_error(
        "IndexedDISI: sparse path not yet implemented "
        "(TODO Phase 2 Task 24); only dense norms are supported");
  }

  // DocIdSetIterator interface — never reached (ctor always throws).
  int docID() const override { return -1; }
  int nextDoc() override { return NO_MORE_DOCS; }
  int advance(int /*target*/) override { return NO_MORE_DOCS; }
  int64_t cost() const override { return 0; }

  /** advanceExact — required by DocValuesIterator contract. */
  bool advanceExact(int /*target*/) { return false; }

  /** Returns the ordinal (0-based index) of the current document. */
  int index() const { return index_; }

  // -------------------------------------------------------------------------
  // Static factory helpers mirroring Java's static methods.
  // These are called from Lucene90NormsProducer to create slices.
  // Both throw unconditionally until the full port lands.
  // -------------------------------------------------------------------------

  /**
   * Create a block slice from the data file.
   * Throws std::runtime_error — deferred.
   */
  static std::shared_ptr<lucene::store::IndexInput> createBlockSlice(
      std::shared_ptr<lucene::store::IndexInput> /*data*/,
      const std::string& /*sliceDesc*/,
      int64_t /*docsWithFieldOffset*/,
      int64_t /*docsWithFieldLength*/,
      int16_t /*jumpTableEntryCount*/) {
    throw std::runtime_error(
        "IndexedDISI::createBlockSlice: sparse path not yet implemented "
        "(TODO Phase 2 Task 24)");
  }

  /**
   * Create the jump-table slice from the data file.
   * Throws std::runtime_error — deferred.
   */
  static std::shared_ptr<lucene::store::RandomAccessInput> createJumpTable(
      std::shared_ptr<lucene::store::IndexInput> /*data*/,
      int64_t /*docsWithFieldOffset*/,
      int64_t /*docsWithFieldLength*/,
      int16_t /*jumpTableEntryCount*/) {
    throw std::runtime_error(
        "IndexedDISI::createJumpTable: sparse path not yet implemented "
        "(TODO Phase 2 Task 24)");
  }

 private:
  int index_ = -1;
};

}  // namespace lucene::codecs::lucene90

#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/NodeHash.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Used to dedup (suffix-share) states during FST construction.

#include "FST.hpp"
#include "FSTCompiler.hpp"
#include "BytesReader.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util::fst {

/**
 * Hash table for deduplicating frozen FST nodes (suffix sharing).
 *
 * Java: NodeHash<T> — specialised for T = BytesRef.
 */
class NodeHash {
 public:
  NodeHash(std::shared_ptr<FST> fst, std::unique_ptr<BytesReader> in);

  /**
   * Look up nodeIn in the hash table.  If an identical frozen node already
   * exists, return its address.  Otherwise freeze nodeIn into the FST,
   * store its address, and return it.
   */
  int64_t add(FSTCompiler& compiler, FSTCompiler::UnCompiledNode& nodeIn);

  size_t count() const { return count_; }

 private:
  // Hash table: stores node addresses (0 = empty slot).
  std::vector<int64_t> table_;
  int64_t count_ = 0;
  int64_t mask_ = 15;

  std::shared_ptr<FST> fst_;
  std::unique_ptr<BytesReader> in_;
  FST::Arc scratchArc_;

  /** Hash an uncompiled (pending) node. */
  int64_t hash(const FSTCompiler::UnCompiledNode& node) const;

  /** Hash a frozen node given its byte address. */
  int64_t hashFrozen(int64_t nodeAddress);

  /** Compare an uncompiled node against a frozen node at `address`. */
  bool nodesEqual(const FSTCompiler::UnCompiledNode& node, int64_t address);

  /** Insert a frozen address during rehash. */
  void addNew(int64_t address);

  /** Grow the table when load factor exceeds 2/3. */
  void rehash();
};

}  // namespace lucene::util::fst

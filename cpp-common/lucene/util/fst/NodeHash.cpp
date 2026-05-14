// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/NodeHash.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "NodeHash.hpp"
#include "FSTCompiler.hpp"

#include <cassert>
#include <cstdint>
#include <memory>
#include <utility>

namespace lucene::util::fst {

NodeHash::NodeHash(std::shared_ptr<FST> fst, std::unique_ptr<BytesReader> in)
    : fst_(std::move(fst)), in_(std::move(in)) {
  table_.assign(16, 0);
  mask_ = 15;
  count_ = 0;
}

// ---------------------------------------------------------------------------
// hash (unfrozen node)
// ---------------------------------------------------------------------------

int64_t NodeHash::hash(const FSTCompiler::UnCompiledNode& node) const {
  constexpr int PRIME = 31;
  int64_t h = 0;
  for (int arcIdx = 0; arcIdx < node.numArcs; arcIdx++) {
    const FSTCompiler::Arc& arc = node.arcs[static_cast<size_t>(arcIdx)];
    h = PRIME * h + arc.label;
    assert(arc.targetCompiled);
    int64_t n = arc.compiledTarget->node;
    h = PRIME * h + static_cast<int32_t>(n ^ (n >> 32));
    h = PRIME * h + static_cast<int64_t>(arc.output.hashCode());
    h = PRIME * h + static_cast<int64_t>(arc.nextFinalOutput.hashCode());
    if (arc.isFinal) {
      h += 17;
    }
  }
  return h & INT64_MAX;
}

// ---------------------------------------------------------------------------
// hash (frozen node)
// ---------------------------------------------------------------------------

int64_t NodeHash::hashFrozen(int64_t nodeAddress) {
  constexpr int PRIME = 31;
  int64_t h = 0;
  fst_->readFirstRealTargetArc(nodeAddress, scratchArc_, *in_);
  while (true) {
    h = PRIME * h + scratchArc_.label;
    int64_t t = scratchArc_.target;
    h = PRIME * h + static_cast<int32_t>(t ^ (t >> 32));
    h = PRIME * h + static_cast<int64_t>(scratchArc_.output.hashCode());
    h = PRIME * h + static_cast<int64_t>(scratchArc_.nextFinalOutput.hashCode());
    if (scratchArc_.isFinal()) {
      h += 17;
    }
    if (scratchArc_.isLast()) {
      break;
    }
    fst_->readNextRealArc(scratchArc_, *in_);
  }
  return h & INT64_MAX;
}

// ---------------------------------------------------------------------------
// nodesEqual
// ---------------------------------------------------------------------------

bool NodeHash::nodesEqual(const FSTCompiler::UnCompiledNode& node, int64_t address) {
  fst_->readFirstRealTargetArc(address, scratchArc_, *in_);

  // Fail fast for fixed-length-arc nodes.
  if (scratchArc_.bytesPerArc != 0) {
    if (scratchArc_.nodeFlags == FST::ARCS_FOR_BINARY_SEARCH) {
      if (node.numArcs != scratchArc_.numArcs) {
        return false;
      }
    } else {
      // ARCS_FOR_DIRECT_ADDRESSING: check label range and count
      assert(scratchArc_.nodeFlags == FST::ARCS_FOR_DIRECT_ADDRESSING);
      if (node.numArcs > 0) {
        int labelRange = node.arcs[static_cast<size_t>(node.numArcs - 1)].label
                       - node.arcs[0].label + 1;
        if (labelRange != scratchArc_.numArcs) {
          return false;
        }
      }
      // Count present bits and compare with node.numArcs
      in_->setPosition(scratchArc_.bitTableStart);
      int numPresenceBytes = (scratchArc_.numArcs + 7) >> 3;
      int presentCount = 0;
      for (int i = 0; i < numPresenceBytes; ++i) {
        uint8_t b = static_cast<uint8_t>(in_->readByte());
        for (int bit = 0; bit < 8; ++bit) {
          if (b & (1 << bit)) presentCount++;
        }
      }
      if (node.numArcs != presentCount) {
        return false;
      }
    }
  }

  for (int arcUpto = 0; arcUpto < node.numArcs; arcUpto++) {
    const FSTCompiler::Arc& arc = node.arcs[static_cast<size_t>(arcUpto)];
    assert(arc.targetCompiled);
    if (arc.label != scratchArc_.label
        || !(arc.output == scratchArc_.output)
        || arc.compiledTarget->node != scratchArc_.target
        || !(arc.nextFinalOutput == scratchArc_.nextFinalOutput)
        || arc.isFinal != scratchArc_.isFinal()) {
      return false;
    }

    if (scratchArc_.isLast()) {
      return arcUpto == node.numArcs - 1;
    }
    fst_->readNextRealArc(scratchArc_, *in_);
  }

  return false;
}

// ---------------------------------------------------------------------------
// add
// ---------------------------------------------------------------------------

int64_t NodeHash::add(FSTCompiler& compiler, FSTCompiler::UnCompiledNode& nodeIn) {
  const int64_t h = hash(nodeIn);
  int64_t pos = h & mask_;
  int c = 0;
  while (true) {
    const int64_t v = table_[static_cast<size_t>(pos)];
    if (v == 0) {
      // Freeze and add
      const int64_t node = compiler.addNodeToFST(nodeIn);
      count_++;
      table_[static_cast<size_t>(pos)] = node;
      // Rehash at 2/3 occupancy
      if (count_ > 2 * static_cast<int64_t>(table_.size()) / 3) {
        rehash();
      }
      return node;
    } else if (nodesEqual(nodeIn, v)) {
      // Already exists
      nodeIn.clear();
      return v;
    }
    // Quadratic probe
    pos = (pos + (++c)) & mask_;
  }
}

// ---------------------------------------------------------------------------
// addNew (for rehash)
// ---------------------------------------------------------------------------

void NodeHash::addNew(int64_t address) {
  int64_t pos = hashFrozen(address) & mask_;
  int c = 0;
  while (true) {
    if (table_[static_cast<size_t>(pos)] == 0) {
      table_[static_cast<size_t>(pos)] = address;
      break;
    }
    pos = (pos + (++c)) & mask_;
  }
}

// ---------------------------------------------------------------------------
// rehash
// ---------------------------------------------------------------------------

void NodeHash::rehash() {
  std::vector<int64_t> oldTable = std::move(table_);
  int64_t newSize = static_cast<int64_t>(oldTable.size()) * 2;
  table_.assign(static_cast<size_t>(newSize), 0);
  mask_ = newSize - 1;
  for (int64_t idx = 0; idx < static_cast<int64_t>(oldTable.size()); idx++) {
    int64_t address = oldTable[static_cast<size_t>(idx)];
    if (address != 0) {
      addNew(address);
    }
  }
}

}  // namespace lucene::util::fst

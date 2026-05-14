#pragma once

// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FSTCompiler.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Specialised for output type = lucene::BytesRef.

#include "FST.hpp"
#include "ByteSequenceOutputs.hpp"
#include "BytesStore.hpp"
#include "../../BytesRef.hpp"
#include "../../IntsRef.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace lucene::util::fst {

// Forward declaration for NodeHash (defined in NodeHash.hpp).
class NodeHash;

/**
 * Builds a minimal FST (maps IntsRef -> BytesRef) from pre-sorted terms with outputs.
 * Specialised for output type = BytesRef (ByteSequenceOutputs).
 *
 * Java: FSTCompiler<T> — here T is fixed to BytesRef.
 */
class FSTCompiler {
 public:
  // -------------------------------------------------------------------------
  // Forward declarations for inner types
  // -------------------------------------------------------------------------
  class UnCompiledNode;
  struct CompiledNode;  // defined below as struct
  struct Arc;

  // -------------------------------------------------------------------------
  // Constants (mirrored from Java FST)
  // -------------------------------------------------------------------------
  static constexpr float DIRECT_ADDRESSING_MAX_OVERSIZING_FACTOR = 1.0f;

  // -------------------------------------------------------------------------
  // Node interface
  // -------------------------------------------------------------------------
  struct Node {
    virtual bool isCompiled() const = 0;
    virtual ~Node() = default;
  };

  // -------------------------------------------------------------------------
  // CompiledNode — a frozen node already written into BytesStore
  // -------------------------------------------------------------------------
  struct CompiledNode : public Node {
    int64_t node = 0;
    bool isCompiled() const override { return true; }
  };

  // -------------------------------------------------------------------------
  // Arc — a pending (not yet serialized) arc
  // -------------------------------------------------------------------------
  struct Arc {
    int label = 0;
    // target is either a CompiledNode* or an UnCompiledNode*.
    // We use a raw pointer + a bool to avoid owning it (lifetime managed by frontier[]).
    // When compiled == true, compiledTarget is valid; otherwise uncompTarget.
    bool targetCompiled = false;
    CompiledNode* compiledTarget = nullptr;   // valid when targetCompiled == true
    UnCompiledNode* uncompTarget  = nullptr;  // valid when targetCompiled == false

    lucene::BytesRef output;
    lucene::BytesRef nextFinalOutput;
    bool isFinal = false;

    // Helper: return the target as a Node*
    Node* target() const {
      return targetCompiled
          ? static_cast<Node*>(compiledTarget)
          : static_cast<Node*>(uncompTarget);
    }
    bool targetIsCompiled() const { return targetCompiled; }
    int64_t compiledNode() const { return compiledTarget->node; }
  };

  // -------------------------------------------------------------------------
  // UnCompiledNode — a pending (not yet serialized) node
  // -------------------------------------------------------------------------
  class UnCompiledNode : public Node {
   public:
    FSTCompiler* owner;
    int numArcs = 0;
    std::vector<Arc> arcs;
    lucene::BytesRef output;
    bool isFinal = false;
    int64_t inputCount = 0;
    int depth = 0;

    UnCompiledNode(FSTCompiler* owner, int depth);

    bool isCompiled() const override { return false; }

    void clear();

    const lucene::BytesRef& getLastOutput(int labelToMatch) const;
    void addArc(int label, UnCompiledNode* target);
    void addCompiledArc(int label, CompiledNode* target);
    void replaceLast(int labelToMatch, CompiledNode* target,
                     const lucene::BytesRef& nextFinalOutput, bool isFinal);
    void replaceLast(int labelToMatch, UnCompiledNode* target,
                     const lucene::BytesRef& nextFinalOutput, bool isFinal);
    void deleteLast(int label, UnCompiledNode* target);
    void setLastOutput(int labelToMatch, const lucene::BytesRef& newOutput);
    void prependOutput(const lucene::BytesRef& outputPrefix);
  };

  // -------------------------------------------------------------------------
  // FixedLengthArcsBuffer — reusable scratch buffer for fixed-length arc encoding
  // -------------------------------------------------------------------------
  class FixedLengthArcsBuffer {
   public:
    FixedLengthArcsBuffer();
    FixedLengthArcsBuffer& ensureCapacity(int capacity);
    FixedLengthArcsBuffer& resetPosition();
    FixedLengthArcsBuffer& writeByte(uint8_t b);
    FixedLengthArcsBuffer& writeVInt(int32_t v);
    int getPosition() const { return pos_; }
    uint8_t* getBytes() { return bytes_.data(); }
   private:
    std::vector<uint8_t> bytes_;
    int pos_ = 0;
  };

  // -------------------------------------------------------------------------
  // Builder — fluent constructor
  // -------------------------------------------------------------------------
  class Builder {
   public:
    Builder(FST::InputType inputType, std::shared_ptr<Outputs> outputs);
    Builder& shouldShareSuffix(bool b) { shouldShareSuffix_ = b; return *this; }
    Builder& shouldShareNonSingletonNodes(bool b) { shouldShareNonSingletonNodes_ = b; return *this; }
    Builder& shareMaxTailLength(int n) { shareMaxTailLength_ = n; return *this; }
    Builder& minSuffixCount1(int n) { minSuffixCount1_ = n; return *this; }
    Builder& minSuffixCount2(int n) { minSuffixCount2_ = n; return *this; }
    Builder& allowFixedLengthArcs(bool b) { allowFixedLengthArcs_ = b; return *this; }
    Builder& bytesPageBits(int n) { bytesPageBits_ = n; return *this; }
    Builder& directAddressingMaxOversizingFactor(float f) { directAddressingMaxOversizingFactor_ = f; return *this; }
    std::unique_ptr<FSTCompiler> build();
   private:
    FST::InputType inputType_;
    std::shared_ptr<Outputs> outputs_;
    int minSuffixCount1_ = 0;
    int minSuffixCount2_ = 0;
    bool shouldShareSuffix_ = true;
    bool shouldShareNonSingletonNodes_ = true;
    int shareMaxTailLength_ = INT32_MAX;
    bool allowFixedLengthArcs_ = true;
    int bytesPageBits_ = 15;
    float directAddressingMaxOversizingFactor_ = DIRECT_ADDRESSING_MAX_OVERSIZING_FACTOR;
  };

  // -------------------------------------------------------------------------
  // Public API
  // -------------------------------------------------------------------------

  /**
   * Simple constructor: defaults matching Java's FSTCompiler(inputType, outputs).
   */
  FSTCompiler(FST::InputType inputType, std::shared_ptr<Outputs> outputs);

  /** Destructor declared here so unique_ptr<NodeHash> is destructed in FSTCompiler.cpp. */
  ~FSTCompiler();

  /**
   * Add the next (input, output) pair. Input must be lex-sorted.
   */
  void add(const lucene::IntsRef& input, const lucene::BytesRef& output);

  /**
   * Serialize an UnCompiledNode into the FST BytesStore and return its address.
   * Used by NodeHash after dedup check fails (need to freeze a new node).
   * Implemented in FSTCompiler.cpp.
   */
  int64_t addNodeToFST(UnCompiledNode& nodeIn);

  /**
   * Low-level: serialize nodeIn into fst and return its address.
   * Defined in FSTCompiler.cpp; accesses FST private members via friendship.
   */
  static int64_t addNodeImpl(FST& fst, FSTCompiler& compiler, UnCompiledNode& nodeIn);

  /**
   * Finalize and return the FST. Returns nullptr if nothing was accepted.
   */
  std::shared_ptr<FST> compile();

  float getDirectAddressingMaxOversizingFactor() const { return directAddressingMaxOversizingFactor_; }
  int64_t getTermCount() const { return frontier_[0]->inputCount; }
  int64_t getNodeCount() const { return 1 + nodeCount_; }
  int64_t getArcCount() const { return arcCount_; }

  // -------------------------------------------------------------------------
  // Internal state — accessible to FST::addNode and NodeHash
  // -------------------------------------------------------------------------

  int64_t lastFrozenNode = 0;

  // Arc-size accounting for fixed-length arc encoding (used by FST::addNode)
  std::vector<int> numBytesPerArc;
  std::vector<int> numLabelBytesPerArc;
  FixedLengthArcsBuffer fixedLengthArcsBuffer;

  int64_t arcCount_ = 0;
  int64_t nodeCount_ = 0;
  int64_t binarySearchNodeCount_ = 0;
  int64_t directAddressingNodeCount_ = 0;

  bool allowFixedLengthArcs_ = true;
  float directAddressingMaxOversizingFactor_ = DIRECT_ADDRESSING_MAX_OVERSIZING_FACTOR;
  int64_t directAddressingExpansionCredit_ = 0;

  // The FST being built (also owns BytesStore)
  std::shared_ptr<FST> fst_;
  BytesStore* bytes_ = nullptr;  // alias into fst_ (never null after construction)

  // Outputs singleton
  std::shared_ptr<Outputs> outputs_;
  const lucene::BytesRef* NO_OUTPUT_ = nullptr;  // pointer into outputs_->getNoOutput()

 private:
  // -------------------------------------------------------------------------
  // Private constructor (used by Builder)
  // -------------------------------------------------------------------------
  FSTCompiler(FST::InputType inputType,
              int minSuffixCount1,
              int minSuffixCount2,
              bool doShareSuffix,
              bool doShareNonSingletonNodes,
              int shareMaxTailLength,
              std::shared_ptr<Outputs> outputs,
              bool allowFixedLengthArcs,
              int bytesPageBits,
              float directAddressingMaxOversizingFactor);

  // -------------------------------------------------------------------------
  // Private helpers
  // -------------------------------------------------------------------------

  bool validOutput(const lucene::BytesRef& output) const;

  /** Compile (freeze) a single UnCompiledNode, updating frontier. */
  std::unique_ptr<CompiledNode> compileNode(UnCompiledNode* nodeIn, int tailLength);

  /** Freeze the suffix of the last input from depth prefixLenPlus1 down to 1. */
  void freezeTail(int prefixLenPlus1);

  /** Compile all still-uncompiled arc targets in a node. */
  void compileAllTargets(UnCompiledNode* node, int tailLength);

  // -------------------------------------------------------------------------
  // Private state
  // -------------------------------------------------------------------------

  int minSuffixCount1_ = 0;
  int minSuffixCount2_ = 0;
  bool doShareNonSingletonNodes_ = true;
  int shareMaxTailLength_ = INT32_MAX;

  // Frontier: array of UnCompiledNode for the current path from root to tail
  std::vector<std::unique_ptr<UnCompiledNode>> frontier_;

  // Last input added (for lex-order checking)
  lucene::IntsRef lastInput_;

  // NodeHash (only non-null when doShareSuffix == true)
  std::unique_ptr<NodeHash> dedupHash_;

  // Pool of compiled nodes created during freezeTail / compileAllTargets.
  // Keeps them alive while arcs reference them.
  std::vector<std::unique_ptr<CompiledNode>> compiledNodes_;

  friend class FST;   // FST::addNode needs access to internals
  friend class NodeHash;
};

}  // namespace lucene::util::fst

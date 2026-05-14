// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/FSTCompiler.java
//   lucene/core/src/java/org/apache/lucene/util/fst/FST.java (addNode etc.)
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "FSTCompiler.hpp"
#include "NodeHash.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>
#include <utility>

namespace lucene::util::fst {

// Destructor defined here so unique_ptr<NodeHash> is destructed where NodeHash is complete.
FSTCompiler::~FSTCompiler() = default;

// Forward declarations for FST write helpers.
static void fst_writeLabelImpl(BytesStore& bytes, FST::InputType inputType, int v);
static bool fst_shouldExpandFixedLength(FSTCompiler& c, FSTCompiler::UnCompiledNode& node);
static bool fst_shouldExpandDirectAddressing(FSTCompiler& c,
                                              FSTCompiler::UnCompiledNode& nodeIn,
                                              int maxBytesPerArc,
                                              int maxBytesPerArcWithoutLabel,
                                              int labelRange);
static void fst_writeNodeForBinarySearch(FSTCompiler& c,
                                          FSTCompiler::UnCompiledNode& nodeIn,
                                          int64_t startAddress,
                                          int maxBytesPerArc,
                                          BytesStore& bytes);
static void fst_writePresenceBits(FSTCompiler::UnCompiledNode& nodeIn,
                                   int64_t dest, int numPresenceBytes, BytesStore& bytes);
static void fst_writeNodeForDirectAddressing(FSTCompiler& c,
                                              FSTCompiler::UnCompiledNode& nodeIn,
                                              int64_t startAddress,
                                              int maxBytesPerArcWithoutLabel,
                                              int labelRange, BytesStore& bytes);

// =============================================================================
// FixedLengthArcsBuffer
// =============================================================================

FSTCompiler::FixedLengthArcsBuffer::FixedLengthArcsBuffer() {
  bytes_.resize(11);  // initial capacity: header for node with fixed-length arcs
}

FSTCompiler::FixedLengthArcsBuffer&
FSTCompiler::FixedLengthArcsBuffer::ensureCapacity(int capacity) {
  if (static_cast<int>(bytes_.size()) < capacity) {
    // Oversize to reduce re-allocations.
    int newSize = capacity + capacity / 2 + 16;
    bytes_.resize(static_cast<size_t>(newSize));
  }
  return *this;
}

FSTCompiler::FixedLengthArcsBuffer&
FSTCompiler::FixedLengthArcsBuffer::resetPosition() {
  pos_ = 0;
  return *this;
}

FSTCompiler::FixedLengthArcsBuffer&
FSTCompiler::FixedLengthArcsBuffer::writeByte(uint8_t b) {
  ensureCapacity(pos_ + 1);
  bytes_[static_cast<size_t>(pos_++)] = b;
  return *this;
}

FSTCompiler::FixedLengthArcsBuffer&
FSTCompiler::FixedLengthArcsBuffer::writeVInt(int32_t v) {
  // VInt encoding: 7 bits per byte, MSB = continuation bit.
  while ((v & ~0x7F) != 0) {
    ensureCapacity(pos_ + 1);
    bytes_[static_cast<size_t>(pos_++)] = static_cast<uint8_t>((v & 0x7F) | 0x80);
    v = static_cast<int32_t>(static_cast<uint32_t>(v) >> 7);
  }
  ensureCapacity(pos_ + 1);
  bytes_[static_cast<size_t>(pos_++)] = static_cast<uint8_t>(v);
  return *this;
}

// =============================================================================
// UnCompiledNode
// =============================================================================

FSTCompiler::UnCompiledNode::UnCompiledNode(FSTCompiler* owner, int depth)
    : owner(owner), depth(depth) {
  arcs.resize(1);
  output = owner->outputs_->getNoOutput();
}

void FSTCompiler::UnCompiledNode::clear() {
  numArcs = 0;
  isFinal = false;
  output = owner->outputs_->getNoOutput();
  inputCount = 0;
  // depth never changes for frontier nodes
}

const lucene::BytesRef& FSTCompiler::UnCompiledNode::getLastOutput(int labelToMatch) const {
  assert(numArcs > 0);
  assert(arcs[static_cast<size_t>(numArcs - 1)].label == labelToMatch);
  return arcs[static_cast<size_t>(numArcs - 1)].output;
}

void FSTCompiler::UnCompiledNode::addArc(int label, UnCompiledNode* target) {
  assert(label >= 0);
  assert(numArcs == 0 || label > arcs[static_cast<size_t>(numArcs - 1)].label);
  if (numArcs == static_cast<int>(arcs.size())) {
    arcs.emplace_back();
  }
  Arc& arc = arcs[static_cast<size_t>(numArcs++)];
  arc.label = label;
  arc.targetCompiled = false;
  arc.uncompTarget = target;
  arc.compiledTarget = nullptr;
  arc.output = owner->outputs_->getNoOutput();
  arc.nextFinalOutput = owner->outputs_->getNoOutput();
  arc.isFinal = false;
}

void FSTCompiler::UnCompiledNode::addCompiledArc(int label, CompiledNode* target) {
  assert(label >= 0);
  if (numArcs == static_cast<int>(arcs.size())) {
    arcs.emplace_back();
  }
  Arc& arc = arcs[static_cast<size_t>(numArcs++)];
  arc.label = label;
  arc.targetCompiled = true;
  arc.compiledTarget = target;
  arc.uncompTarget = nullptr;
  arc.output = owner->outputs_->getNoOutput();
  arc.nextFinalOutput = owner->outputs_->getNoOutput();
  arc.isFinal = false;
}

void FSTCompiler::UnCompiledNode::replaceLast(int labelToMatch, CompiledNode* target,
                                               const lucene::BytesRef& nextFinalOutput,
                                               bool isFinal) {
  assert(numArcs > 0);
  Arc& arc = arcs[static_cast<size_t>(numArcs - 1)];
  assert(arc.label == labelToMatch);
  arc.targetCompiled = true;
  arc.compiledTarget = target;
  arc.uncompTarget = nullptr;
  arc.nextFinalOutput = nextFinalOutput;
  arc.isFinal = isFinal;
}

void FSTCompiler::UnCompiledNode::replaceLast(int labelToMatch, UnCompiledNode* target,
                                               const lucene::BytesRef& nextFinalOutput,
                                               bool isFinal) {
  assert(numArcs > 0);
  Arc& arc = arcs[static_cast<size_t>(numArcs - 1)];
  assert(arc.label == labelToMatch);
  arc.targetCompiled = false;
  arc.compiledTarget = nullptr;
  arc.uncompTarget = target;
  arc.nextFinalOutput = nextFinalOutput;
  arc.isFinal = isFinal;
}

void FSTCompiler::UnCompiledNode::deleteLast(int label, UnCompiledNode* target) {
  assert(numArcs > 0);
  assert(label == arcs[static_cast<size_t>(numArcs - 1)].label);
  assert(!arcs[static_cast<size_t>(numArcs - 1)].targetCompiled &&
         arcs[static_cast<size_t>(numArcs - 1)].uncompTarget == target);
  numArcs--;
}

void FSTCompiler::UnCompiledNode::setLastOutput(int labelToMatch,
                                                 const lucene::BytesRef& newOutput) {
  assert(numArcs > 0);
  Arc& arc = arcs[static_cast<size_t>(numArcs - 1)];
  assert(arc.label == labelToMatch);
  arc.output = newOutput;
}

void FSTCompiler::UnCompiledNode::prependOutput(const lucene::BytesRef& outputPrefix) {
  for (int i = 0; i < numArcs; ++i) {
    arcs[static_cast<size_t>(i)].output =
        owner->outputs_->add(outputPrefix, arcs[static_cast<size_t>(i)].output);
  }
  if (isFinal) {
    output = owner->outputs_->add(outputPrefix, output);
  }
}

// =============================================================================
// Builder
// =============================================================================

FSTCompiler::Builder::Builder(FST::InputType inputType, std::shared_ptr<Outputs> outputs)
    : inputType_(inputType), outputs_(std::move(outputs)) {}

std::unique_ptr<FSTCompiler> FSTCompiler::Builder::build() {
  return std::unique_ptr<FSTCompiler>(new FSTCompiler(
      inputType_,
      minSuffixCount1_,
      minSuffixCount2_,
      shouldShareSuffix_,
      shouldShareNonSingletonNodes_,
      shareMaxTailLength_,
      outputs_,
      allowFixedLengthArcs_,
      bytesPageBits_,
      directAddressingMaxOversizingFactor_));
}

// =============================================================================
// FSTCompiler constructors
// =============================================================================

FSTCompiler::FSTCompiler(FST::InputType inputType, std::shared_ptr<Outputs> outputs)
    : FSTCompiler(inputType, 0, 0, true, true, INT32_MAX,
                  std::move(outputs), true, 15, DIRECT_ADDRESSING_MAX_OVERSIZING_FACTOR) {}

FSTCompiler::FSTCompiler(FST::InputType inputType,
                          int minSuffixCount1,
                          int minSuffixCount2,
                          bool doShareSuffix,
                          bool doShareNonSingletonNodes,
                          int shareMaxTailLength,
                          std::shared_ptr<Outputs> outputs,
                          bool allowFixedLengthArcs,
                          int bytesPageBits,
                          float directAddressingMaxOversizingFactor)
    : minSuffixCount1_(minSuffixCount1),
      minSuffixCount2_(minSuffixCount2),
      doShareNonSingletonNodes_(doShareNonSingletonNodes),
      shareMaxTailLength_(shareMaxTailLength),
      allowFixedLengthArcs_(allowFixedLengthArcs),
      directAddressingMaxOversizingFactor_(directAddressingMaxOversizingFactor),
      outputs_(std::move(outputs)) {

  numBytesPerArc.resize(4);
  numLabelBytesPerArc.resize(4);

  // Build empty FST for writing
  fst_ = std::make_shared<FST>(inputType, outputs_, bytesPageBits);
  bytes_ = fst_->getBytes();
  assert(bytes_ != nullptr);

  NO_OUTPUT_ = &outputs_->getNoOutput();

  if (doShareSuffix) {
    dedupHash_ = std::make_unique<NodeHash>(fst_,
        fst_->getBytes()->getReverseReader(false));
  }

  // Initialize frontier with 10 nodes
  frontier_.reserve(10);
  for (int i = 0; i < 10; ++i) {
    frontier_.push_back(std::make_unique<UnCompiledNode>(this, i));
  }

  // Initialize lastInput_ as empty
  lastInput_.ints.clear();
  lastInput_.offset = 0;
  lastInput_.length = 0;
}

// =============================================================================
// validOutput
// =============================================================================

bool FSTCompiler::validOutput(const lucene::BytesRef& output) const {
  return &output == NO_OUTPUT_ || !(output == *NO_OUTPUT_);
}

// =============================================================================
// compileNode
// =============================================================================

std::unique_ptr<FSTCompiler::CompiledNode>
FSTCompiler::compileNode(UnCompiledNode* nodeIn, int tailLength) {
  int64_t node;
  int64_t bytesPosStart = bytes_->getPosition();

  if (dedupHash_ != nullptr
      && (doShareNonSingletonNodes_ || nodeIn->numArcs <= 1)
      && tailLength <= shareMaxTailLength_) {
    if (nodeIn->numArcs == 0) {
      node = FSTCompiler::addNodeImpl(*fst_, *this, *nodeIn);
      lastFrozenNode = node;
    } else {
      node = dedupHash_->add(*this, *nodeIn);
    }
  } else {
    node = FSTCompiler::addNodeImpl(*fst_, *this, *nodeIn);
  }

  int64_t bytesPosEnd = bytes_->getPosition();
  if (bytesPosEnd != bytesPosStart) {
    assert(bytesPosEnd > bytesPosStart);
    lastFrozenNode = node;
  }

  nodeIn->clear();

  auto fn = std::make_unique<CompiledNode>();
  fn->node = node;
  return fn;
}

// =============================================================================
// freezeTail
// =============================================================================

void FSTCompiler::freezeTail(int prefixLenPlus1) {
  const int downTo = std::max(1, prefixLenPlus1);
  const int lastLen = lastInput_.length;

  for (int idx = lastLen; idx >= downTo; idx--) {
    bool doPrune = false;
    bool doCompile = false;

    UnCompiledNode* node = frontier_[static_cast<size_t>(idx)].get();
    UnCompiledNode* parent = frontier_[static_cast<size_t>(idx - 1)].get();

    if (node->inputCount < minSuffixCount1_) {
      doPrune = true;
      doCompile = true;
    } else if (idx > prefixLenPlus1) {
      if (parent->inputCount < minSuffixCount2_
          || (minSuffixCount2_ == 1 && parent->inputCount == 1 && idx > 1)) {
        doPrune = true;
      } else {
        doPrune = false;
      }
      doCompile = true;
    } else {
      doCompile = (minSuffixCount2_ == 0);
    }

    if (node->inputCount < minSuffixCount2_
        || (minSuffixCount2_ == 1 && node->inputCount == 1 && idx > 1)) {
      // Drop all arcs
      for (int arcIdx = 0; arcIdx < node->numArcs; arcIdx++) {
        Arc& arc = node->arcs[static_cast<size_t>(arcIdx)];
        if (!arc.targetCompiled) {
          arc.uncompTarget->clear();
        }
      }
      node->numArcs = 0;
    }

    if (doPrune) {
      node->clear();
      int labelForParent = lastInput_.ints[static_cast<size_t>(
          lastInput_.offset + idx - 1)];
      parent->deleteLast(labelForParent, node);
    } else {
      if (minSuffixCount2_ != 0) {
        compileAllTargets(node, lastLen - idx);
      }
      const lucene::BytesRef nextFinalOutput = node->output;
      const bool isFinal = node->isFinal || node->numArcs == 0;

      if (doCompile) {
        int labelForParent = lastInput_.ints[static_cast<size_t>(
            lastInput_.offset + idx - 1)];
        auto compiledNode = compileNode(node, 1 + lastLen - idx);
        parent->replaceLast(labelForParent, compiledNode.get(), nextFinalOutput, isFinal);
        // Transfer ownership of compiled node to the parent arc
        // We need to keep it alive; store in the arc itself via a side vector.
        // We'll use a pool stored in the compiler.
        compiledNodes_.push_back(std::move(compiledNode));
      } else {
        int labelForParent = lastInput_.ints[static_cast<size_t>(
            lastInput_.offset + idx - 1)];
        parent->replaceLast(labelForParent, node, nextFinalOutput, isFinal);
        // Allocate a fresh UnCompiledNode for this slot
        frontier_[static_cast<size_t>(idx)] =
            std::make_unique<UnCompiledNode>(this, idx);
      }
    }
  }
}

// =============================================================================
// compileAllTargets
// =============================================================================

void FSTCompiler::compileAllTargets(UnCompiledNode* node, int tailLength) {
  for (int arcIdx = 0; arcIdx < node->numArcs; arcIdx++) {
    Arc& arc = node->arcs[static_cast<size_t>(arcIdx)];
    if (!arc.targetCompiled) {
      UnCompiledNode* n = arc.uncompTarget;
      if (n->numArcs == 0) {
        arc.isFinal = n->isFinal = true;
      }
      auto compiled = compileNode(n, tailLength - 1);
      arc.targetCompiled = true;
      arc.compiledTarget = compiled.get();
      arc.uncompTarget = nullptr;
      compiledNodes_.push_back(std::move(compiled));
    }
  }
}

// =============================================================================
// add
// =============================================================================

void FSTCompiler::add(const lucene::IntsRef& input, const lucene::BytesRef& output) {
  const lucene::BytesRef& NO_OUTPUT = *NO_OUTPUT_;

  // De-dup NO_OUTPUT
  lucene::BytesRef outCopy = output;
  if (outCopy == NO_OUTPUT) {
    outCopy = NO_OUTPUT;
  }

  assert(lastInput_.length == 0 || input.compareTo(lastInput_) >= 0);

  if (input.length == 0) {
    // Empty input: only allowed as first input.
    frontier_[0]->inputCount++;
    frontier_[0]->isFinal = true;
    fst_->setEmptyOutput(outCopy);
    return;
  }

  // Find shared prefix length
  int pos1 = 0;
  int pos2 = input.offset;
  const int pos1Stop = std::min(lastInput_.length, input.length);
  while (true) {
    frontier_[static_cast<size_t>(pos1)]->inputCount++;
    if (pos1 >= pos1Stop ||
        lastInput_.ints[static_cast<size_t>(pos1)] != input.ints[static_cast<size_t>(pos2)]) {
      break;
    }
    pos1++;
    pos2++;
  }
  const int prefixLenPlus1 = pos1 + 1;

  // Ensure frontier is large enough
  if (static_cast<int>(frontier_.size()) < input.length + 1) {
    int oldSize = static_cast<int>(frontier_.size());
    frontier_.resize(static_cast<size_t>(input.length + 1));
    for (int i = oldSize; i <= input.length; ++i) {
      frontier_[static_cast<size_t>(i)] = std::make_unique<UnCompiledNode>(this, i);
    }
  }

  // Minimize/compile orphaned suffix from previous input
  freezeTail(prefixLenPlus1);

  // Init tail states for current input
  for (int idx = prefixLenPlus1; idx <= input.length; idx++) {
    frontier_[static_cast<size_t>(idx - 1)]->addArc(
        input.ints[static_cast<size_t>(input.offset + idx - 1)],
        frontier_[static_cast<size_t>(idx)].get());
    frontier_[static_cast<size_t>(idx)]->inputCount++;
  }

  UnCompiledNode* lastNode = frontier_[static_cast<size_t>(input.length)].get();
  if (lastInput_.length != input.length || prefixLenPlus1 != input.length + 1) {
    lastNode->isFinal = true;
    lastNode->output = NO_OUTPUT;
  }

  // Push conflicting outputs forward
  for (int idx = 1; idx < prefixLenPlus1; idx++) {
    UnCompiledNode* node = frontier_[static_cast<size_t>(idx)].get();
    UnCompiledNode* parentNode = frontier_[static_cast<size_t>(idx - 1)].get();

    const lucene::BytesRef& lastOutput = parentNode->getLastOutput(
        input.ints[static_cast<size_t>(input.offset + idx - 1)]);

    lucene::BytesRef commonOutputPrefix;
    lucene::BytesRef wordSuffix;

    if (lastOutput.length != 0 || &lastOutput != &NO_OUTPUT) {
      // lastOutput != NO_OUTPUT
      commonOutputPrefix = outputs_->common(outCopy, lastOutput);
      wordSuffix = outputs_->subtract(lastOutput, commonOutputPrefix);
      parentNode->setLastOutput(
          input.ints[static_cast<size_t>(input.offset + idx - 1)], commonOutputPrefix);
      node->prependOutput(wordSuffix);
    } else {
      commonOutputPrefix = NO_OUTPUT;
      wordSuffix = NO_OUTPUT;
    }

    outCopy = outputs_->subtract(outCopy, commonOutputPrefix);
  }

  if (lastInput_.length == input.length && prefixLenPlus1 == 1 + input.length) {
    // Same input more than once: merge outputs
    lastNode->output = outputs_->add(lastNode->output, outCopy);
  } else {
    frontier_[static_cast<size_t>(prefixLenPlus1 - 1)]->setLastOutput(
        input.ints[static_cast<size_t>(input.offset + prefixLenPlus1 - 1)], outCopy);
  }

  // Save last input
  lastInput_.ints.resize(static_cast<size_t>(input.length));
  lastInput_.offset = 0;
  lastInput_.length = input.length;
  for (int i = 0; i < input.length; ++i) {
    lastInput_.ints[static_cast<size_t>(i)] = input.ints[static_cast<size_t>(input.offset + i)];
  }
}

// =============================================================================
// compile
// =============================================================================

std::shared_ptr<FST> FSTCompiler::compile() {
  UnCompiledNode* root = frontier_[0].get();

  freezeTail(0);

  if (root->inputCount < minSuffixCount1_
      || root->inputCount < minSuffixCount2_
      || root->numArcs == 0) {
    if (!fst_->hasEmptyOutput()) {
      return nullptr;
    } else if (minSuffixCount1_ > 0 || minSuffixCount2_ > 0) {
      return nullptr;
    }
  } else {
    if (minSuffixCount2_ != 0) {
      compileAllTargets(root, lastInput_.length);
    }
  }

  auto rootCompiled = compileNode(root, lastInput_.length);
  fst_->finish(rootCompiled->node);

  return fst_;
}

int64_t FSTCompiler::addNodeToFST(UnCompiledNode& nodeIn) {
  return FSTCompiler::addNodeImpl(*fst_, *this, nodeIn);
}

// =============================================================================
// FST writer helpers — implemented here (FSTCompiler is friend of FST)
// =============================================================================

namespace {
// Constants matching Java FST
constexpr int FIXED_LENGTH_ARC_SHALLOW_DEPTH   = 3;
constexpr int FIXED_LENGTH_ARC_SHALLOW_NUM_ARCS = 5;
constexpr int FIXED_LENGTH_ARC_DEEP_NUM_ARCS    = 10;
constexpr float DIRECT_ADDRESSING_MAX_OVERSIZE_WITH_CREDIT_FACTOR = 1.66f;
}

static void fst_writeLabelImpl(BytesStore& bytes, FST::InputType inputType, int v) {
  assert(v >= 0);
  if (inputType == FST::InputType::BYTE1) {
    assert(v <= 255);
    bytes.writeByte(static_cast<uint8_t>(v));
  } else if (inputType == FST::InputType::BYTE2) {
    assert(v <= 65535);
    bytes.writeShort(static_cast<int16_t>(v));
  } else {
    bytes.writeVInt(v);
  }
}

static bool fst_shouldExpandFixedLength(FSTCompiler& c, FSTCompiler::UnCompiledNode& node) {
  return c.allowFixedLengthArcs_
      && ((node.depth <= FIXED_LENGTH_ARC_SHALLOW_DEPTH
              && node.numArcs >= FIXED_LENGTH_ARC_SHALLOW_NUM_ARCS)
          || node.numArcs >= FIXED_LENGTH_ARC_DEEP_NUM_ARCS);
}

static bool fst_shouldExpandDirectAddressing(FSTCompiler& c,
                                              FSTCompiler::UnCompiledNode& nodeIn,
                                              int maxBytesPerArc,
                                              int maxBytesPerArcWithoutLabel,
                                              int labelRange) {
  int sizeForBinarySearch = maxBytesPerArc * nodeIn.numArcs;
  int numPresenceBytes = FST::getNumPresenceBytes(labelRange);
  int sizeForDirectAddressing = numPresenceBytes
      + c.numLabelBytesPerArc[0]
      + maxBytesPerArcWithoutLabel * nodeIn.numArcs;
  int allowedOversize = static_cast<int>(
      sizeForBinarySearch * c.getDirectAddressingMaxOversizingFactor());
  int expansionCost = sizeForDirectAddressing - allowedOversize;
  if (expansionCost <= 0
      || (c.directAddressingExpansionCredit_ >= expansionCost
          && sizeForDirectAddressing
              <= allowedOversize * DIRECT_ADDRESSING_MAX_OVERSIZE_WITH_CREDIT_FACTOR)) {
    c.directAddressingExpansionCredit_ -= expansionCost;
    return true;
  }
  return false;
}

static void fst_writeNodeForBinarySearch(FSTCompiler& c,
                                          FSTCompiler::UnCompiledNode& nodeIn,
                                          int64_t startAddress,
                                          int maxBytesPerArc,
                                          BytesStore& bytes) {
  c.fixedLengthArcsBuffer
      .resetPosition()
      .writeByte(FST::ARCS_FOR_BINARY_SEARCH)
      .writeVInt(nodeIn.numArcs)
      .writeVInt(maxBytesPerArc);
  int headerLen = c.fixedLengthArcsBuffer.getPosition();

  int64_t srcPos = bytes.getPosition();
  int64_t destPos = startAddress + headerLen
      + static_cast<int64_t>(nodeIn.numArcs) * maxBytesPerArc;
  assert(destPos >= srcPos);
  if (destPos > srcPos) {
    bytes.skipBytes(static_cast<int>(destPos - srcPos));
    for (int arcIdx = nodeIn.numArcs - 1; arcIdx >= 0; arcIdx--) {
      destPos -= maxBytesPerArc;
      int arcLen = c.numBytesPerArc[static_cast<size_t>(arcIdx)];
      srcPos -= arcLen;
      if (srcPos != destPos) {
        bytes.copyBytes(srcPos, destPos, arcLen);
      }
    }
  }
  bytes.writeBytes(startAddress,
                   c.fixedLengthArcsBuffer.getBytes(),
                   static_cast<size_t>(headerLen));
}

static void fst_writePresenceBits(FSTCompiler::UnCompiledNode& nodeIn,
                                   int64_t dest,
                                   int numPresenceBytes,
                                   BytesStore& bytes) {
  int64_t bytePos = dest;
  uint8_t presenceBits = 1;
  int presenceIndex = 0;
  int previousLabel = nodeIn.arcs[0].label;
  for (int arcIdx = 1; arcIdx < nodeIn.numArcs; arcIdx++) {
    int label = nodeIn.arcs[static_cast<size_t>(arcIdx)].label;
    presenceIndex += label - previousLabel;
    while (presenceIndex >= 8) {
      bytes.writeByte(bytePos++, presenceBits);
      presenceBits = 0;
      presenceIndex -= 8;
    }
    presenceBits |= static_cast<uint8_t>(1 << presenceIndex);
    previousLabel = label;
  }
  bytes.writeByte(bytePos++, presenceBits);
  assert(bytePos - dest == numPresenceBytes);
}

static void fst_writeNodeForDirectAddressing(FSTCompiler& c,
                                              FSTCompiler::UnCompiledNode& nodeIn,
                                              int64_t startAddress,
                                              int maxBytesPerArcWithoutLabel,
                                              int labelRange,
                                              BytesStore& bytes) {
  const int headerMaxLen = 11;
  int numPresenceBytes = FST::getNumPresenceBytes(labelRange);
  int64_t srcPos = bytes.getPosition();
  int totalArcBytes = c.numLabelBytesPerArc[0]
      + nodeIn.numArcs * maxBytesPerArcWithoutLabel;
  int bufferOffset = headerMaxLen + numPresenceBytes + totalArcBytes;
  c.fixedLengthArcsBuffer.ensureCapacity(bufferOffset);
  uint8_t* buffer = c.fixedLengthArcsBuffer.getBytes();

  for (int arcIdx = nodeIn.numArcs - 1; arcIdx >= 0; arcIdx--) {
    bufferOffset -= maxBytesPerArcWithoutLabel;
    int srcArcLen = c.numBytesPerArc[static_cast<size_t>(arcIdx)];
    srcPos -= srcArcLen;
    int labelLen = c.numLabelBytesPerArc[static_cast<size_t>(arcIdx)];
    bytes.copyBytes(srcPos, buffer, bufferOffset, 1);
    int remainingArcLen = srcArcLen - 1 - labelLen;
    if (remainingArcLen != 0) {
      bytes.copyBytes(srcPos + 1 + labelLen, buffer, bufferOffset + 1, remainingArcLen);
    }
    if (arcIdx == 0) {
      bufferOffset -= labelLen;
      bytes.copyBytes(srcPos + 1, buffer, bufferOffset, labelLen);
    }
  }
  assert(bufferOffset == headerMaxLen + numPresenceBytes);

  c.fixedLengthArcsBuffer
      .resetPosition()
      .writeByte(FST::ARCS_FOR_DIRECT_ADDRESSING)
      .writeVInt(labelRange)
      .writeVInt(maxBytesPerArcWithoutLabel);
  int headerLen = c.fixedLengthArcsBuffer.getPosition();

  int64_t nodeEnd = startAddress + headerLen + numPresenceBytes + totalArcBytes;
  int64_t currentPosition = bytes.getPosition();
  if (nodeEnd >= currentPosition) {
    bytes.skipBytes(static_cast<int>(nodeEnd - currentPosition));
  } else {
    bytes.truncate(nodeEnd);
  }

  int64_t writeOffset = startAddress;
  bytes.writeBytes(writeOffset,
                   c.fixedLengthArcsBuffer.getBytes(),
                   static_cast<size_t>(headerLen));
  writeOffset += headerLen;
  fst_writePresenceBits(nodeIn, writeOffset, numPresenceBytes, bytes);
  writeOffset += numPresenceBytes;
  int bufOff = headerMaxLen + numPresenceBytes;
  bytes.writeBytes(writeOffset, buffer + bufOff, static_cast<size_t>(totalArcBytes));
}

// ---------------------------------------------------------------------------
// FSTCompiler::addNodeImpl — static method (FSTCompiler is friend of FST)
// ---------------------------------------------------------------------------

/*static*/ int64_t FSTCompiler::addNodeImpl(FST& fst, FSTCompiler& fstCompiler,
                                             FSTCompiler::UnCompiledNode& nodeIn) {
  const lucene::BytesRef& NO_OUTPUT = fst.outputs_->getNoOutput();
  constexpr int64_t FINAL_END_NODE_VAL = -1;
  constexpr int64_t NON_FINAL_END_NODE_VAL = 0;

  BytesStore& bytes = *fst.bytes_;

  if (nodeIn.numArcs == 0) {
    return nodeIn.isFinal ? FINAL_END_NODE_VAL : NON_FINAL_END_NODE_VAL;
  }

  const int64_t startAddress = bytes.getPosition();
  const bool doFixedLengthArcs = fst_shouldExpandFixedLength(fstCompiler, nodeIn);
  if (doFixedLengthArcs) {
    if (static_cast<int>(fstCompiler.numBytesPerArc.size()) < nodeIn.numArcs) {
      int newSize = nodeIn.numArcs + nodeIn.numArcs / 2 + 4;
      fstCompiler.numBytesPerArc.resize(static_cast<size_t>(newSize));
      fstCompiler.numLabelBytesPerArc.resize(static_cast<size_t>(newSize));
    }
  }

  fstCompiler.arcCount_ += nodeIn.numArcs;

  const int lastArcIdx = nodeIn.numArcs - 1;
  int64_t lastArcStart = bytes.getPosition();
  int maxBytesPerArc = 0;
  int maxBytesPerArcWithoutLabel = 0;

  for (int arcIdx = 0; arcIdx < nodeIn.numArcs; arcIdx++) {
    const FSTCompiler::Arc& arc = nodeIn.arcs[static_cast<size_t>(arcIdx)];
    assert(arc.targetCompiled);
    const int64_t targetNode = arc.compiledTarget->node;
    int flags = 0;

    if (arcIdx == lastArcIdx) flags |= FST::BIT_LAST_ARC;
    if (fstCompiler.lastFrozenNode == targetNode && !doFixedLengthArcs) flags |= FST::BIT_TARGET_NEXT;

    if (arc.isFinal) {
      flags |= FST::BIT_FINAL_ARC;
      if (!(arc.nextFinalOutput == NO_OUTPUT)) flags |= FST::BIT_ARC_HAS_FINAL_OUTPUT;
    }

    bool targetHasArcs = targetNode > 0;
    if (!targetHasArcs) flags |= FST::BIT_STOP_NODE;
    if (!(arc.output == NO_OUTPUT)) flags |= FST::BIT_ARC_HAS_OUTPUT;

    bytes.writeByte(static_cast<uint8_t>(flags));
    int64_t labelStart = bytes.getPosition();
    fst_writeLabelImpl(bytes, fst.inputType_, arc.label);
    int numLabelBytes = static_cast<int>(bytes.getPosition() - labelStart);

    if (flags & FST::BIT_ARC_HAS_OUTPUT) fst.outputs_->write(arc.output, bytes);
    if (flags & FST::BIT_ARC_HAS_FINAL_OUTPUT) fst.outputs_->writeFinalOutput(arc.nextFinalOutput, bytes);
    if (targetHasArcs && !(flags & FST::BIT_TARGET_NEXT)) bytes.writeVLong(targetNode);

    if (doFixedLengthArcs) {
      int numArcBytes = static_cast<int>(bytes.getPosition() - lastArcStart);
      fstCompiler.numBytesPerArc[static_cast<size_t>(arcIdx)] = numArcBytes;
      fstCompiler.numLabelBytesPerArc[static_cast<size_t>(arcIdx)] = numLabelBytes;
      lastArcStart = bytes.getPosition();
      maxBytesPerArc = std::max(maxBytesPerArc, numArcBytes);
      maxBytesPerArcWithoutLabel = std::max(maxBytesPerArcWithoutLabel, numArcBytes - numLabelBytes);
    }
  }

  if (doFixedLengthArcs) {
    assert(maxBytesPerArc > 0);
    int labelRange = nodeIn.arcs[static_cast<size_t>(nodeIn.numArcs - 1)].label
                   - nodeIn.arcs[0].label + 1;
    assert(labelRange > 0);
    if (fst_shouldExpandDirectAddressing(fstCompiler, nodeIn, maxBytesPerArc,
                                          maxBytesPerArcWithoutLabel, labelRange)) {
      fst_writeNodeForDirectAddressing(fstCompiler, nodeIn, startAddress,
                                        maxBytesPerArcWithoutLabel, labelRange, bytes);
      fstCompiler.directAddressingNodeCount_++;
    } else {
      fst_writeNodeForBinarySearch(fstCompiler, nodeIn, startAddress, maxBytesPerArc, bytes);
      fstCompiler.binarySearchNodeCount_++;
    }
  }

  const int64_t thisNodeAddress = bytes.getPosition() - 1;
  bytes.reverse(startAddress, thisNodeAddress);
  fstCompiler.nodeCount_++;
  return thisNodeAddress;
}

}  // namespace lucene::util::fst

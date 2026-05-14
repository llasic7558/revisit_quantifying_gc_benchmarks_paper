// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.Lucene90BlockTreeTermsWriter
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Phase 4 Task 8.

#include "Lucene90BlockTreeTermsWriter.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

#include "../../BytesRef.hpp"
#include "../../IntsRef.hpp"
#include "../../IOException.hpp"
#include "../../util/BytesArena.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/FieldInfos.hpp"
#include "../../index/Fields.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../index/Terms.hpp"
#include "../../index/TermsEnum.hpp"
#include "../../store/DataOutput.hpp"
#include "../../store/IndexOutput.hpp"
#include "../../util/FixedBitSet.hpp"
#include "../../util/fst/ByteSequenceOutputs.hpp"
#include "../../util/fst/BytesRefFSTEnum.hpp"
#include "../../util/fst/FST.hpp"
#include "../../util/fst/FSTCompiler.hpp"
#include "../BlockTermState.hpp"
#include "../CodecUtil.hpp"
#include "../NormsProducer.hpp"
#include "../PostingsWriterBase.hpp"
#include "BlockTreeTermsReader.hpp"
#include "CompressionAlgorithm.hpp"

// IntsRef utility: convert BytesRef to IntsRef (each byte → one int32).
// Goes through BytesRef::data() so slice-mode and owned-mode both work.
static lucene::IntsRef toIntsRef(const lucene::BytesRef& br,
                                  lucene::IntsRef& scratch) {
  scratch.ints.resize(static_cast<std::size_t>(br.length));
  const uint8_t* p = br.data();
  for (int i = 0; i < br.length; ++i) {
    scratch.ints[static_cast<std::size_t>(i)] =
        static_cast<int32_t>(p[i] & 0xFF);
  }
  scratch.offset = 0;
  scratch.length = br.length;
  return scratch;
}

// ---------------------------------------------------------------------------
// VectorDataOutput — a DataOutput backed by a growable std::vector<uint8_t>.
// Replaces Java's ByteBuffersDataOutput for in-memory staging.
// ---------------------------------------------------------------------------
namespace {

class VectorDataOutput : public lucene::store::DataOutput {
 public:
  VectorDataOutput() { buf_.reserve(64); }

  void writeByte(uint8_t b) override { buf_.push_back(b); }

  void writeBytes(const uint8_t* src, size_t len) override {
    buf_.insert(buf_.end(), src, src + len);
  }

  /** Return current size in bytes. */
  int64_t size() const { return static_cast<int64_t>(buf_.size()); }

  /** Return the raw buffer. */
  const std::vector<uint8_t>& data() const { return buf_; }

  /** Copy contents to another DataOutput. */
  void copyTo(lucene::store::DataOutput& out) const {
    if (!buf_.empty()) {
      out.writeBytes(buf_.data(), buf_.size());
    }
  }

  /** Copy contents to an IndexOutput. */
  void copyTo(lucene::store::IndexOutput& out) const {
    if (!buf_.empty()) {
      out.writeBytes(buf_.data(), buf_.size());
    }
  }

  /** Reset to empty. */
  void reset() { buf_.clear(); }

  /** Snapshot into a std::vector<uint8_t>. */
  std::vector<uint8_t> toVector() const { return buf_; }

 private:
  std::vector<uint8_t> buf_;
};

}  // namespace

namespace lucene::codecs::blocktree {

// ---------------------------------------------------------------------------
// StatsWriter — run-length encodes (docFreq, totalTermFreq) pairs.
// Directly mirrors the inner static class in Java.
// ---------------------------------------------------------------------------
class Lucene90BlockTreeTermsWriter::StatsWriter {
 public:
  StatsWriter(lucene::store::DataOutput& out, bool hasFreqs)
      : out_(out), hasFreqs_(hasFreqs) {}

  void add(int32_t df, int64_t ttf) {
    // Singletons (df==1 and either no freqs or ttf==1) are run-length encoded.
    if (df == 1 && (!hasFreqs_ || ttf == 1)) {
      ++singletonCount_;
    } else {
      flush();
      out_.writeVInt(df << 1);
      if (hasFreqs_) {
        out_.writeVLong(ttf - df);
      }
    }
  }

  void flush() {
    if (singletonCount_ > 0) {
      out_.writeVInt(((singletonCount_ - 1) << 1) | 1);
      singletonCount_ = 0;
    }
  }

 private:
  lucene::store::DataOutput& out_;
  bool hasFreqs_;
  int32_t singletonCount_{0};
};

// ---------------------------------------------------------------------------
// PendingEntry
// ---------------------------------------------------------------------------
class Lucene90BlockTreeTermsWriter::PendingEntry {
 public:
  const bool isTerm;
  explicit PendingEntry(bool isTerm) : isTerm(isTerm) {}
  virtual ~PendingEntry() = default;
};

// ---------------------------------------------------------------------------
// PendingTerm
//
// `termBytes` is an arena slice (BytesRef in slice mode). Lifetime is
// bounded by the owning `TermsWriter::pendingArena_` — i.e. the segment-flush
// scope. Storing a slice avoids a per-term std::vector allocation+copy.
// ---------------------------------------------------------------------------
class Lucene90BlockTreeTermsWriter::PendingTerm : public PendingEntry {
 public:
  lucene::BytesRef termBytes;  // arena slice (slice_ptr-mode)
  std::shared_ptr<lucene::codecs::BlockTermState> state;

  PendingTerm(lucene::BytesRef term,
              std::shared_ptr<lucene::codecs::BlockTermState> s)
      : PendingEntry(true), termBytes(std::move(term)), state(std::move(s)) {}
};

// ---------------------------------------------------------------------------
// PendingBlock
// ---------------------------------------------------------------------------
class Lucene90BlockTreeTermsWriter::PendingBlock : public PendingEntry {
 public:
  lucene::BytesRef prefix;
  int64_t fp{0};
  std::shared_ptr<lucene::util::fst::FST> index;
  std::vector<std::shared_ptr<lucene::util::fst::FST>> subIndices;
  bool hasTerms{false};
  bool isFloor{false};
  int floorLeadByte{-1};

  PendingBlock(lucene::BytesRef prefix_,
               int64_t fp_,
               bool hasTerms_,
               bool isFloor_,
               int floorLeadByte_,
               std::vector<std::shared_ptr<lucene::util::fst::FST>> subIndices_)
      : PendingEntry(false),
        prefix(std::move(prefix_)),
        fp(fp_),
        hasTerms(hasTerms_),
        isFloor(isFloor_),
        floorLeadByte(floorLeadByte_),
        subIndices(std::move(subIndices_)) {}

  // Mirrors Java PendingBlock::compileIndex.
  // Builds an FST for this block (and all floor siblings in `blocks`).
  void compileIndex(const std::vector<PendingBlock*>& blocks,
                    VectorDataOutput& scratchBytes,
                    lucene::IntsRef& scratchIntsRef) {
    assert((!isFloor && blocks.size() == 1) ||
           (isFloor && blocks.size() > 1));
    assert(blocks[0] == this);
    assert(scratchBytes.size() == 0);

    // Encode: vLong(fp | flags) [+ floor sub-block list]
    scratchBytes.writeVLong(encodeOutput(fp, hasTerms, isFloor));
    if (isFloor) {
      scratchBytes.writeVInt(static_cast<int32_t>(blocks.size()) - 1);
      for (std::size_t i = 1; i < blocks.size(); ++i) {
        PendingBlock* sub = blocks[i];
        assert(sub->floorLeadByte != -1);
        scratchBytes.writeByte(static_cast<uint8_t>(sub->floorLeadByte));
        assert(sub->fp > fp);
        scratchBytes.writeVLong(((sub->fp - fp) << 1) | (sub->hasTerms ? 1 : 0));
      }
    }

    auto& outputs = lucene::util::fst::ByteSequenceOutputs::getSingleton();
    auto fstCompiler =
        lucene::util::fst::FSTCompiler::Builder(
            lucene::util::fst::FST::InputType::BYTE1,
            std::shared_ptr<lucene::util::fst::Outputs>(&outputs, [](auto*) {}))
            .shouldShareNonSingletonNodes(false)
            .build();

    // Add (prefix → scratchBytes) to the FST.
    const std::vector<uint8_t> encoded = scratchBytes.toVector();
    scratchBytes.reset();

    lucene::BytesRef encodedRef;
    encodedRef.bytes.assign(encoded.begin(), encoded.end());
    encodedRef.length = static_cast<int32_t>(encoded.size());
    encodedRef.offset = 0;

    fstCompiler->add(toIntsRef(prefix, scratchIntsRef), encodedRef);

    // Append sub-block FST entries from each floor block.
    for (PendingBlock* block : blocks) {
      if (!block->subIndices.empty()) {
        for (auto& subIndex : block->subIndices) {
          appendFST(*fstCompiler, *subIndex, scratchIntsRef);
        }
        block->subIndices.clear();
      }
    }

    index = fstCompiler->compile();
  }

 private:
  static void appendFST(lucene::util::fst::FSTCompiler& fstCompiler,
                         lucene::util::fst::FST& subIndex,
                         lucene::IntsRef& scratchIntsRef) {
    lucene::util::fst::BytesRefFSTEnum subEnum(subIndex);
    lucene::util::fst::BytesRefFSTEnum::InputOutput* ent;
    while ((ent = subEnum.next()) != nullptr) {
      fstCompiler.add(toIntsRef(ent->input, scratchIntsRef), ent->output);
    }
  }
};

// ---------------------------------------------------------------------------
// TermsWriter — per-field term accumulation and block flushing.
// ---------------------------------------------------------------------------
class Lucene90BlockTreeTermsWriter::TermsWriter {
 public:
  TermsWriter(Lucene90BlockTreeTermsWriter& owner,
              const lucene::index::FieldInfo& fi)
      : owner_(owner), fieldInfo_(fi),
        docsSeen_(owner.maxDoc_) {
    owner_.postingsWriter_->setField(fi);
  }

  /** Write one term. Returns false if no postings (term skipped). */
  void write(const lucene::BytesRef& text,
             lucene::index::TermsEnum& termsEnum,
             lucene::codecs::NormsProducer* norms) {
    auto state = owner_.postingsWriter_->writeTerm(
        text, termsEnum, docsSeen_, norms);
    if (state == nullptr) return;  // no docs → skip

    assert(state->docFreq != 0);

    pushTerm(text);

    // Copy term bytes once into the per-flush arena; PendingTerm holds a
    // slice into that arena. Slice stays valid for the arena's lifetime
    // (= TermsWriter scope), which strictly outlives any consumer.
    lucene::BytesRef termSlice = pendingArena_.allocate(
        text.data(), static_cast<std::size_t>(text.length));
    pending_.push_back(std::make_unique<PendingTerm>(termSlice, state));

    sumDocFreq_ += state->docFreq;
    sumTotalTermFreq_ += state->totalTermFreq;
    ++numTerms_;
    if (!haveFirstPendingTerm_) {
      firstPendingTermBytes_ = termSlice;
      haveFirstPendingTerm_ = true;
    }
    lastPendingTermBytes_ = termSlice;
  }

  /** Flush all remaining terms and write the FST to .tip + metadata to .tmd. */
  void finish() {
    if (numTerms_ == 0) return;

    // Force-close all open blocks by pushing two empty-string terms.
    {
      lucene::BytesRef empty;
      pushTerm(empty);
      pushTerm(empty);
    }
    writeBlocks(0, static_cast<int32_t>(pending_.size()));

    assert(pending_.size() == 1 && !pending_[0]->isTerm);
    PendingBlock* root = static_cast<PendingBlock*>(pending_[0].get());
    assert(root->prefix.length == 0);

    assert(root->index->hasEmptyOutput());
    const lucene::BytesRef& rootCode = root->index->getEmptyOutput();

    // Serialize per-field metadata into a VectorDataOutput, which is then
    // appended to owner_.fieldMetaBlobs_.
    VectorDataOutput fieldBuf;

    fieldBuf.writeVInt(fieldInfo_.getFieldNumber());
    fieldBuf.writeVLong(numTerms_);
    fieldBuf.writeVInt(rootCode.length);
    fieldBuf.writeBytes(rootCode.data(),
                        static_cast<std::size_t>(rootCode.length));

    if (fieldInfo_.getIndexOptions() != lucene::index::IndexOptions::DOCS) {
      fieldBuf.writeVLong(sumTotalTermFreq_);
    }
    fieldBuf.writeVLong(sumDocFreq_);
    fieldBuf.writeVInt(docsSeen_.cardinality());

    writeBytesRef(fieldBuf, firstPendingTermBytes_);
    writeBytesRef(fieldBuf, lastPendingTermBytes_);

    // Write the FST index start FP and then the actual FST.
    int64_t indexStartFP = owner_.indexOut_->getFilePointer();
    fieldBuf.writeVLong(indexStartFP);

    // Write FST to .tip, then FST metadata to fieldBuf.
    root->index->save(fieldBuf, *owner_.indexOut_);

    owner_.fieldMetaBlobs_.push_back(fieldBuf.toVector());
  }

 private:
  // -------------------------------------------------------------------------
  // pushTerm: compute common-prefix length with lastTerm_, flush blocks where
  // the prefix-top is large enough, then update prefixStarts_ for the new term.
  // -------------------------------------------------------------------------
  void pushTerm(const lucene::BytesRef& text) {
    // Find the length of the common prefix between lastTerm_ and text.
    int prefixLength = 0;
    {
      int minLen = std::min(lastTerm_.length, text.length);
      while (prefixLength < minLen) {
        const uint8_t a =
            lastTerm_.bytes[static_cast<std::size_t>(lastTerm_.offset + prefixLength)];
        const uint8_t b =
            text.bytes[static_cast<std::size_t>(text.offset + prefixLength)];
        if (a != b) break;
        ++prefixLength;
      }
    }

    // Close "abandoned" suffixes: for each position from lastTerm_.length-1
    // down to prefixLength, flush a block if enough terms have accumulated.
    for (int i = lastTerm_.length - 1; i >= prefixLength; --i) {
      int32_t prefixTopSize =
          static_cast<int32_t>(pending_.size()) - prefixStarts_[static_cast<std::size_t>(i)];
      if (prefixTopSize >= owner_.minItemsInBlock_) {
        writeBlocks(i + 1, prefixTopSize);
        prefixStarts_[static_cast<std::size_t>(i)] -=
            prefixTopSize - 1;
      }
    }

    // Grow prefixStarts_ to accommodate the new term.
    if (static_cast<int32_t>(prefixStarts_.size()) < text.length) {
      prefixStarts_.resize(static_cast<std::size_t>(text.length), 0);
    }

    // Init new tail: for each position from prefixLength to text.length-1,
    // record the current pending stack size as the start of that prefix.
    for (int i = prefixLength; i < text.length; ++i) {
      prefixStarts_[static_cast<std::size_t>(i)] =
          static_cast<int32_t>(pending_.size());
    }

    // Update lastTerm_.
    lastTerm_.bytes.resize(static_cast<std::size_t>(text.length));
    lastTerm_.offset = 0;
    lastTerm_.length = text.length;
    if (text.length > 0) {
      std::memcpy(lastTerm_.bytes.data(),
                  text.bytes.data() + text.offset,
                  static_cast<std::size_t>(text.length));
    }
  }

  // -------------------------------------------------------------------------
  // writeBlocks: flush the top `count` entries in pending_ as one or more
  // blocks rooted at `prefixLength`.
  // -------------------------------------------------------------------------
  void writeBlocks(int32_t prefixLength, int32_t count) {
    assert(count > 0);
    assert(prefixLength > 0 ||
           count == static_cast<int32_t>(pending_.size()));

    int lastSuffixLeadLabel = -1;
    bool hasTerms = false;
    bool hasSubBlocks = false;

    int32_t start = static_cast<int32_t>(pending_.size()) - count;
    int32_t end   = static_cast<int32_t>(pending_.size());
    int32_t nextBlockStart = start;
    int nextFloorLeadLabel = -1;

    std::vector<PendingBlock*> newBlocks;

    for (int32_t i = start; i < end; ++i) {
      PendingEntry* ent = pending_[static_cast<std::size_t>(i)].get();
      int suffixLeadLabel;
      if (ent->isTerm) {
        PendingTerm* t = static_cast<PendingTerm*>(ent);
        if (t->termBytes.length == prefixLength) {
          suffixLeadLabel = -1;
        } else {
          suffixLeadLabel =
              static_cast<int32_t>(t->termBytes.data()[prefixLength] & 0xFF);
        }
      } else {
        PendingBlock* b = static_cast<PendingBlock*>(ent);
        assert(b->prefix.length > prefixLength);
        suffixLeadLabel =
            static_cast<int32_t>(b->prefix.data()[prefixLength] & 0xFF);
      }

      if (suffixLeadLabel != lastSuffixLeadLabel) {
        int32_t itemsInBlock = i - nextBlockStart;
        if (itemsInBlock >= owner_.minItemsInBlock_ &&
            end - nextBlockStart > owner_.maxItemsInBlock_) {
          bool isFloor = itemsInBlock < count;
          newBlocks.push_back(
              writeBlock(prefixLength, isFloor, nextFloorLeadLabel,
                         nextBlockStart, i, hasTerms, hasSubBlocks));
          hasTerms = false;
          hasSubBlocks = false;
          nextFloorLeadLabel = suffixLeadLabel;
          nextBlockStart = i;
        }
        lastSuffixLeadLabel = suffixLeadLabel;
      }

      if (ent->isTerm) {
        hasTerms = true;
      } else {
        hasSubBlocks = true;
      }
    }

    // Write the last (possibly only) block.
    if (nextBlockStart < end) {
      bool isFloor = (end - nextBlockStart) < count;
      newBlocks.push_back(
          writeBlock(prefixLength, isFloor, nextFloorLeadLabel,
                     nextBlockStart, end, hasTerms, hasSubBlocks));
    }

    assert(!newBlocks.empty());

    PendingBlock* firstBlock = newBlocks[0];
    assert(!firstBlock->isFloor || newBlocks.size() > 1);

    firstBlock->compileIndex(newBlocks, scratchBytes_, scratchIntsRef_);

    // Remove the slice from pending_.
    pending_.erase(
        pending_.begin() + static_cast<std::ptrdiff_t>(start),
        pending_.end());

    // Transfer ownership of the compiled first block from pendingBlockStorage_
    // back into pending_. The other floor blocks (if any) stay owned by
    // pendingBlockStorage_ for the duration of the flush — they're referenced
    // only via the FST built in compileIndex(), which has already been built.
    for (auto it = pendingBlockStorage_.begin();
         it != pendingBlockStorage_.end(); ++it) {
      if (it->get() == firstBlock) {
        pending_.push_back(std::move(*it));
        pendingBlockStorage_.erase(it);
        break;
      }
    }

    newBlocks.clear();
  }

  // -------------------------------------------------------------------------
  // writeBlock: write one block of entries [start, end) to .tim,
  // return a PendingBlock* (owned by pendingBlockStorage_).
  // -------------------------------------------------------------------------
  PendingBlock* writeBlock(int32_t prefixLength,
                           bool isFloor,
                           int floorLeadLabel,
                           int32_t start,
                           int32_t end,
                           bool hasTerms,
                           bool hasSubBlocks) {
    assert(end > start);

    int64_t startFP = owner_.termsOut_->getFilePointer();
    bool hasFloorLeadLabel = isFloor && floorLeadLabel != -1;

    // Build prefix BytesRef as an arena slice (lifetime = TermsWriter scope).
    const int32_t prefixTotalLen = prefixLength + (hasFloorLeadLabel ? 1 : 0);
    lucene::BytesRef prefix = pendingArena_.reserve(
        static_cast<std::size_t>(prefixTotalLen));
    if (prefixLength > 0) {
      std::memcpy(pendingArena_.mutableData(prefix),
                  lastTerm_.bytes.data() + lastTerm_.offset,
                  static_cast<std::size_t>(prefixLength));
    }
    // We write floorLeadLabel into the slice at the end below (after block).

    // Write block header: (numEntries << 1) | isLastBlock.
    int32_t numEntries = end - start;
    int32_t code = numEntries << 1;
    if (end == static_cast<int32_t>(pending_.size())) {
      code |= 1;
    }
    owner_.termsOut_->writeVInt(code);

    // Reset per-block scratch writers.
    suffixLengthsWriter_.reset();
    suffixWriter_.clear();
    statsWriterBuf_.reset();
    metaWriter_.reset();

    bool isLeafBlock = !hasSubBlocks;

    std::vector<std::shared_ptr<lucene::util::fst::FST>> subIndices;
    bool absolute = true;

    if (isLeafBlock) {
      // Leaf block: only ordinary terms.
      StatsWriter sw(statsWriterBuf_,
                     fieldInfo_.getIndexOptions() != lucene::index::IndexOptions::DOCS);
      for (int32_t i = start; i < end; ++i) {
        PendingEntry* ent = pending_[static_cast<std::size_t>(i)].get();
        assert(ent->isTerm);
        PendingTerm* term = static_cast<PendingTerm*>(ent);
        const int32_t suffix = term->termBytes.length - prefixLength;
        suffixLengthsWriter_.writeVInt(suffix);
        appendSuffix(term->termBytes.data(), prefixLength, suffix);
        sw.add(term->state->docFreq, term->state->totalTermFreq);
        owner_.postingsWriter_->encodeTerm(metaWriter_, fieldInfo_,
                                           *term->state, absolute);
        absolute = false;
      }
      sw.flush();
    } else {
      // Non-leaf block: mix of terms and sub-blocks.
      StatsWriter sw(statsWriterBuf_,
                     fieldInfo_.getIndexOptions() != lucene::index::IndexOptions::DOCS);
      for (int32_t i = start; i < end; ++i) {
        PendingEntry* ent = pending_[static_cast<std::size_t>(i)].get();
        if (ent->isTerm) {
          PendingTerm* term = static_cast<PendingTerm*>(ent);
          const int32_t suffix = term->termBytes.length - prefixLength;
          // suffix bit 0 == 0 means "term"
          suffixLengthsWriter_.writeVInt(suffix << 1);
          appendSuffix(term->termBytes.data(), prefixLength, suffix);
          sw.add(term->state->docFreq, term->state->totalTermFreq);
          owner_.postingsWriter_->encodeTerm(metaWriter_, fieldInfo_,
                                              *term->state, absolute);
          absolute = false;
        } else {
          PendingBlock* block = static_cast<PendingBlock*>(ent);
          const int32_t suffix = block->prefix.length - prefixLength;
          assert(suffix > 0);
          // suffix bit 0 == 1 means "sub-block"
          suffixLengthsWriter_.writeVInt((suffix << 1) | 1);
          appendSuffix(block->prefix.data(), prefixLength, suffix);
          assert(block->fp < startFP);
          suffixLengthsWriter_.writeVLong(startFP - block->fp);
          subIndices.push_back(block->index);
        }
      }
      sw.flush();
      assert(!subIndices.empty());
    }

    // -------------------------------------------------------------------------
    // Write suffixes byte blob — always NO_COMPRESSION for simplicity.
    // (Java tries LZ4 / LowercaseAscii only when beneficial; skip for now.)
    // -------------------------------------------------------------------------
    {
      int32_t suffixLen = static_cast<int32_t>(suffixWriter_.size());
      int64_t token = (static_cast<int64_t>(suffixLen) << 3);
      if (isLeafBlock) {
        token |= 0x04;
      }
      // code 0 = NO_COMPRESSION
      owner_.termsOut_->writeVLong(token);
      if (!suffixWriter_.empty()) {
        owner_.termsOut_->writeBytes(suffixWriter_.data(), suffixWriter_.size());
      }
    }

    // -------------------------------------------------------------------------
    // Write suffix lengths.
    // -------------------------------------------------------------------------
    {
      int32_t numSuffixBytes = static_cast<int32_t>(suffixLengthsWriter_.size());
      const std::vector<uint8_t>& slData = suffixLengthsWriter_.data();

      // Check if all bytes in [1..numSuffixBytes-1] equal slData[0].
      // Mirrors Java: allEqual(spareBytes, 1, numSuffixBytes, spareBytes[0])
      bool allEqual = (numSuffixBytes > 1);
      if (allEqual && numSuffixBytes > 0) {
        uint8_t first = slData[0];
        for (int32_t k = 1; k < numSuffixBytes; ++k) {
          if (slData[static_cast<std::size_t>(k)] != first) {
            allEqual = false;
            break;
          }
        }
      }

      if (allEqual && numSuffixBytes > 1) {
        owner_.termsOut_->writeVInt((numSuffixBytes << 1) | 1);
        owner_.termsOut_->writeByte(slData[0]);
      } else {
        owner_.termsOut_->writeVInt(numSuffixBytes << 1);
        if (numSuffixBytes > 0) {
          owner_.termsOut_->writeBytes(slData.data(),
                                        static_cast<std::size_t>(numSuffixBytes));
        }
      }
    }

    // -------------------------------------------------------------------------
    // Write stats.
    // -------------------------------------------------------------------------
    {
      int32_t numStatsBytes = static_cast<int32_t>(statsWriterBuf_.size());
      owner_.termsOut_->writeVInt(numStatsBytes);
      statsWriterBuf_.copyTo(*owner_.termsOut_);
    }

    // -------------------------------------------------------------------------
    // Write per-term metadata.
    // -------------------------------------------------------------------------
    {
      int32_t numMetaBytes = static_cast<int32_t>(metaWriter_.size());
      owner_.termsOut_->writeVInt(numMetaBytes);
      metaWriter_.copyTo(*owner_.termsOut_);
    }

    // Finalise prefix (append floorLeadLabel if needed).
    if (hasFloorLeadLabel) {
      pendingArena_.mutableData(prefix)[prefixLength] =
          static_cast<uint8_t>(floorLeadLabel);
    }

    auto pb = std::make_unique<PendingBlock>(
        std::move(prefix), startFP, hasTerms, isFloor,
        floorLeadLabel, std::move(subIndices));

    PendingBlock* rawPtr = pb.get();
    pendingBlockStorage_.push_back(std::move(pb));
    return rawPtr;
  }

  // -------------------------------------------------------------------------
  // Helpers
  // -------------------------------------------------------------------------

  void appendSuffix(const uint8_t* src, int32_t offset, int32_t len) {
    suffixWriter_.insert(suffixWriter_.end(), src + offset, src + offset + len);
  }

  static void writeBytesRef(VectorDataOutput& out, const lucene::BytesRef& br) {
    out.writeVInt(br.length);
    if (br.length > 0) {
      out.writeBytes(br.data(), static_cast<std::size_t>(br.length));
    }
  }

  // -------------------------------------------------------------------------
  // Per-field state
  // -------------------------------------------------------------------------

  Lucene90BlockTreeTermsWriter& owner_;
  const lucene::index::FieldInfo& fieldInfo_;
  lucene::util::FixedBitSet docsSeen_;

  int64_t numTerms_{0};
  int64_t sumTotalTermFreq_{0};
  int64_t sumDocFreq_{0};

  lucene::BytesRef lastTerm_;

  // prefixStarts_[i] = index into pending_ where the current prefix of
  // length (i+1) started.
  std::vector<int32_t> prefixStarts_;

  // The pending stack. unique_ptr ownership avoids the per-push atomic
  // refcount bump that shared_ptr would impose; observer access is via .get().
  std::vector<std::unique_ptr<PendingEntry>> pending_;

  // Storage keeping non-first PendingBlock instances alive after writeBlock
  // returns. These are the floor blocks whose only live reference is via the
  // FST built by compileIndex(); they get moved here so writeBlock() can hand
  // back a stable raw pointer without the caller having to manage ownership.
  std::vector<std::unique_ptr<PendingBlock>> pendingBlockStorage_;

  // Scratch buffers used per-block write.
  VectorDataOutput suffixLengthsWriter_;
  std::vector<uint8_t> suffixWriter_;
  VectorDataOutput statsWriterBuf_;
  VectorDataOutput metaWriter_;

  // Scratch for FST building (reused across compileIndex calls).
  VectorDataOutput scratchBytes_;
  lucene::IntsRef scratchIntsRef_;

  // First and last pending term bytes (for minTerm/maxTerm metadata).
  // Captured as arena slices at write() time — lifetime tied to
  // `pendingArena_`, which outlives this whole TermsWriter. No need to keep
  // the PendingTerm itself alive after pending_.erase().
  lucene::BytesRef firstPendingTermBytes_;
  lucene::BytesRef lastPendingTermBytes_;
  bool haveFirstPendingTerm_{false};

  // Per-flush bump arena holding term bytes + block prefixes. Slices into
  // this arena remain valid until the TermsWriter is destroyed.
  lucene::BytesArena pendingArena_;
};

// =============================================================================
// Lucene90BlockTreeTermsWriter implementation
// =============================================================================

void Lucene90BlockTreeTermsWriter::validateSettings(int minItemsInBlock,
                                                     int maxItemsInBlock) {
  if (minItemsInBlock <= 1) {
    throw std::invalid_argument(
        "minItemsInBlock must be >= 2; got " + std::to_string(minItemsInBlock));
  }
  if (minItemsInBlock > maxItemsInBlock) {
    throw std::invalid_argument(
        "maxItemsInBlock must be >= minItemsInBlock; got maxItemsInBlock=" +
        std::to_string(maxItemsInBlock) +
        " minItemsInBlock=" + std::to_string(minItemsInBlock));
  }
  if (2 * (minItemsInBlock - 1) > maxItemsInBlock) {
    throw std::invalid_argument(
        "maxItemsInBlock must be at least 2*(minItemsInBlock-1); got "
        "maxItemsInBlock=" + std::to_string(maxItemsInBlock) +
        " minItemsInBlock=" + std::to_string(minItemsInBlock));
  }
}

int64_t Lucene90BlockTreeTermsWriter::encodeOutput(int64_t fp,
                                                    bool hasTerms,
                                                    bool isFloor) {
  assert(fp < (1LL << 62));
  return (fp << 2) |
         (hasTerms ? BlockTreeTermsReader::OUTPUT_FLAG_HAS_TERMS : 0) |
         (isFloor  ? BlockTreeTermsReader::OUTPUT_FLAG_IS_FLOOR  : 0);
}

Lucene90BlockTreeTermsWriter::Lucene90BlockTreeTermsWriter(
    const lucene::codecs::SegmentWriteState& state,
    std::shared_ptr<lucene::codecs::PostingsWriterBase> postingsWriter,
    int minItemsInBlock,
    int maxItemsInBlock)
    : maxDoc_(state.segmentInfo->maxDoc()),
      minItemsInBlock_(minItemsInBlock),
      maxItemsInBlock_(maxItemsInBlock),
      postingsWriter_(std::move(postingsWriter)),
      fieldInfos_(state.fieldInfos) {

  validateSettings(minItemsInBlock_, maxItemsInBlock_);

  bool success = false;
  std::shared_ptr<lucene::store::IndexOutput> metaOut;
  std::shared_ptr<lucene::store::IndexOutput> indexOut;

  // Open .tim (terms dict).
  const std::string termsName = lucene::index::IndexFileNames::segmentFileName(
      state.segmentInfo->getName(),
      state.segmentSuffix,
      BlockTreeTermsReader::TERMS_EXTENSION);
  termsOut_ = state.directory->createOutput(termsName, state.context);

  try {
    CodecUtil::writeIndexHeader(
        *termsOut_,
        BlockTreeTermsReader::TERMS_CODEC_NAME,
        BlockTreeTermsReader::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // Open .tip (terms index FST).
    const std::string indexName = lucene::index::IndexFileNames::segmentFileName(
        state.segmentInfo->getName(),
        state.segmentSuffix,
        BlockTreeTermsReader::TERMS_INDEX_EXTENSION);
    indexOut = state.directory->createOutput(indexName, state.context);
    CodecUtil::writeIndexHeader(
        *indexOut,
        BlockTreeTermsReader::TERMS_INDEX_CODEC_NAME,
        BlockTreeTermsReader::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // Open .tmd (terms metadata).
    const std::string metaName = lucene::index::IndexFileNames::segmentFileName(
        state.segmentInfo->getName(),
        state.segmentSuffix,
        BlockTreeTermsReader::TERMS_META_EXTENSION);
    metaOut = state.directory->createOutput(metaName, state.context);
    CodecUtil::writeIndexHeader(
        *metaOut,
        BlockTreeTermsReader::TERMS_META_CODEC_NAME,
        BlockTreeTermsReader::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // Let the postings writer write its header into .tmd.
    postingsWriter_->init(*metaOut, state);

    metaOut_ = metaOut;
    indexOut_ = indexOut;
    success = true;
  } catch (...) {
    if (!success) {
      try { if (metaOut)  metaOut->close();  } catch (...) {}
      try { if (indexOut) indexOut->close(); } catch (...) {}
      try { termsOut_->close(); } catch (...) {}
    }
    throw;
  }
}

Lucene90BlockTreeTermsWriter::~Lucene90BlockTreeTermsWriter() {
  if (!closed_) {
    try { close(); } catch (...) {}
  }
}

void Lucene90BlockTreeTermsWriter::write(
    std::shared_ptr<lucene::index::Fields> fields,
    std::shared_ptr<lucene::codecs::NormsProducer> norms) {

  NormsProducer* normsRaw = norms.get();
  std::string lastField;

  for (const std::string& field : fields->names()) {
    assert(lastField.empty() || lastField < field);
    lastField = field;

    auto terms = fields->terms(field);
    if (terms == nullptr) continue;

    const lucene::index::FieldInfo* fi = fieldInfos_->fieldInfo(field);
    if (fi == nullptr) continue;

    auto termsEnum = terms->iterator();
    TermsWriter tw(*this, *fi);

    while (true) {
      const lucene::BytesRef* term = termsEnum->next();
      if (term == nullptr) break;
      tw.write(*term, *termsEnum, normsRaw);
    }

    tw.finish();
  }
}

void Lucene90BlockTreeTermsWriter::close() {
  if (closed_) return;
  closed_ = true;

  bool success = false;
  try {
    // Write the number of fields, then each field's metadata blob.
    metaOut_->writeVInt(static_cast<int32_t>(fieldMetaBlobs_.size()));
    for (const auto& blob : fieldMetaBlobs_) {
      if (!blob.empty()) {
        metaOut_->writeBytes(blob.data(), blob.size());
      }
    }

    // Write .tip footer; record .tip length in .tmd.
    CodecUtil::writeFooter(*indexOut_);
    metaOut_->writeLong(indexOut_->getFilePointer());

    // Write .tim footer; record .tim length in .tmd.
    CodecUtil::writeFooter(*termsOut_);
    metaOut_->writeLong(termsOut_->getFilePointer());

    // Write .tmd footer.
    CodecUtil::writeFooter(*metaOut_);

    success = true;
  } catch (...) {
    if (!success) {
      try { metaOut_->close();  } catch (...) {}
      try { termsOut_->close(); } catch (...) {}
      try { indexOut_->close(); } catch (...) {}
      try { postingsWriter_->close(); } catch (...) {}
    }
    throw;
  }

  metaOut_->close();
  termsOut_->close();
  indexOut_->close();
  postingsWriter_->close();
}

}  // namespace lucene::codecs::blocktree

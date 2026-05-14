// Mirrors Apache Lucene 9.7.0 Lucene90PostingsReader.BlockDocsEnum.
// Phase 2 Task 15.

#include "BlockDocsEnum.hpp"

#include <cassert>
#include <stdexcept>
#include <memory>
#include <utility>

#include "../../index/FieldInfo.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../store/IndexInput.hpp"
#include "IntBlockTermState.hpp"
#include "Lucene90PostingsFormat.hpp"
#include "Lucene90PostingsReader.hpp"  // readVIntBlock / prefixSum / findFirstGreater
#include "Lucene90SkipReader.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

BlockDocsEnum::BlockDocsEnum(const ::lucene::index::FieldInfo& fieldInfo,
                             std::shared_ptr<::lucene::store::IndexInput> startDocIn)
    : forUtil_(),
      pforUtil_(forUtil_),
      startDocIn_(std::move(startDocIn)) {

  indexHasFreq_ = fieldInfo.getIndexOptions() >=
                  ::lucene::index::IndexOptions::DOCS_AND_FREQS;
  indexHasPos_  = fieldInfo.getIndexOptions() >=
                  ::lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;
  indexHasOffsets_ = fieldInfo.getIndexOptions() >=
                     ::lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
  indexHasPayloads_ = fieldInfo.hasPayloads();

  // Sentinel: last element = NO_MORE_DOCS, saves a branch in advance().
  docBuffer_[Lucene90PostingsFormat::BLOCK_SIZE] = NO_MORE_DOCS;
}

// ---------------------------------------------------------------------------
// canReuse
// ---------------------------------------------------------------------------

bool BlockDocsEnum::canReuse(const ::lucene::store::IndexInput* docIn,
                             const ::lucene::index::FieldInfo& fieldInfo) const {
  return docIn == startDocIn_.get() &&
         indexHasFreq_ ==
             (fieldInfo.getIndexOptions() >=
              ::lucene::index::IndexOptions::DOCS_AND_FREQS) &&
         indexHasPos_ ==
             (fieldInfo.getIndexOptions() >=
              ::lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS) &&
         indexHasPayloads_ == fieldInfo.hasPayloads();
}

// ---------------------------------------------------------------------------
// reset
// ---------------------------------------------------------------------------

BlockDocsEnum* BlockDocsEnum::reset(const IntBlockTermState& termState, int flags) {
  docFreq_       = termState.docFreq;
  totalTermFreq_ = indexHasFreq_ ? termState.totalTermFreq : docFreq_;
  docTermStartFP_ = termState.docStartFP;
  skipOffset_    = termState.skipOffset;
  singletonDocID_ = termState.singletonDocID;

  if (docFreq_ > 1) {
    if (!docIn_) {
      // lazy init: clone the shared IndexInput
      docIn_ = std::dynamic_pointer_cast<::lucene::store::IndexInput>(
          startDocIn_->clone());
    }
    docIn_->seek(docTermStartFP_);
  }

  doc_           = -1;
  needsFreq_     = ::lucene::index::PostingsEnum::featureRequested(flags,
                       ::lucene::index::PostingsEnum::FREQS);
  isFreqsRead_   = true;

  if (!indexHasFreq_ || !needsFreq_) {
    for (int i = 0; i < Lucene90PostingsFormat::BLOCK_SIZE; ++i) {
      freqBuffer_[i] = 1;
    }
  }

  accum_          = 0;
  blockUpto_      = 0;
  nextSkipDoc_    = Lucene90PostingsFormat::BLOCK_SIZE - 1;  // skip only if beyond first block
  docBufferUpto_  = Lucene90PostingsFormat::BLOCK_SIZE;      // force refill on first nextDoc
  skipped_        = false;
  return this;
}

// ---------------------------------------------------------------------------
// DocIdSetIterator interface
// ---------------------------------------------------------------------------

int BlockDocsEnum::docID() const {
  return doc_;
}

int64_t BlockDocsEnum::cost() const {
  return docFreq_;
}

// ---------------------------------------------------------------------------
// refillDocs (private)
// ---------------------------------------------------------------------------

void BlockDocsEnum::refillDocs() {
  // If we skipped reading the previous block of freqs, skip past them now.
  if (!isFreqsRead_) {
    pforUtil_.skip(*docIn_);
    isFreqsRead_ = true;
  }

  const int left = docFreq_ - blockUpto_;
  assert(left >= 0);

  if (left >= Lucene90PostingsFormat::BLOCK_SIZE) {
    pforUtil_.decodeAndPrefixSum(*docIn_, accum_, docBuffer_);

    if (indexHasFreq_) {
      if (needsFreq_) {
        isFreqsRead_ = false;  // lazy: read freqs when freq() is called
      } else {
        pforUtil_.skip(*docIn_);  // skip freq block entirely
      }
    }
    blockUpto_ += Lucene90PostingsFormat::BLOCK_SIZE;

  } else if (docFreq_ == 1) {
    docBuffer_[0]  = singletonDocID_;
    freqBuffer_[0] = totalTermFreq_;
    docBuffer_[1]  = NO_MORE_DOCS;
    blockUpto_++;

  } else {
    // Partial last block: VInt-encoded.
    Lucene90PostingsReader::readVIntBlock(*docIn_, docBuffer_, freqBuffer_,
                                          left, indexHasFreq_);
    Lucene90PostingsReader::prefixSum(docBuffer_, left, accum_);
    docBuffer_[left] = NO_MORE_DOCS;
    blockUpto_ += left;
  }

  accum_        = docBuffer_[Lucene90PostingsFormat::BLOCK_SIZE - 1];
  docBufferUpto_ = 0;
  assert(docBuffer_[Lucene90PostingsFormat::BLOCK_SIZE] == NO_MORE_DOCS);
}

// ---------------------------------------------------------------------------
// nextDoc
// ---------------------------------------------------------------------------

int BlockDocsEnum::nextDoc() {
  if (docBufferUpto_ == Lucene90PostingsFormat::BLOCK_SIZE) {
    refillDocs();
  }
  doc_ = static_cast<int>(docBuffer_[docBufferUpto_]);
  ++docBufferUpto_;
  return doc_;
}

// ---------------------------------------------------------------------------
// advance
// ---------------------------------------------------------------------------

int BlockDocsEnum::advance(int target) {
  if (docFreq_ > Lucene90PostingsFormat::BLOCK_SIZE && target > nextSkipDoc_) {
    if (!skipper_) {
      skipper_ = std::make_unique<Lucene90SkipReader>(
          std::dynamic_pointer_cast<::lucene::store::IndexInput>(docIn_->clone()),
          Lucene90PostingsFormat::MAX_SKIP_LEVELS,
          indexHasPos_,
          indexHasOffsets_,
          indexHasPayloads_);
    }

    if (!skipped_) {
      assert(skipOffset_ != -1);
      skipper_->init(docTermStartFP_ + skipOffset_, docTermStartFP_,
                     /*posBase=*/0, /*payBase=*/0, docFreq_);
      skipped_ = true;
    }

    // skipTo returns the last skip doc index; +1 gives blockUpto.
    const int newDocUpto = skipper_->skipTo(target) + 1;

    if (newDocUpto >= blockUpto_) {
      assert(newDocUpto % Lucene90PostingsFormat::BLOCK_SIZE == 0);
      blockUpto_      = newDocUpto;
      docBufferUpto_  = Lucene90PostingsFormat::BLOCK_SIZE;
      accum_          = skipper_->getDoc();
      docIn_->seek(skipper_->getDocPointer());
      isFreqsRead_    = true;
    }
    nextSkipDoc_ = skipper_->getNextSkipDoc();
  }

  if (docBufferUpto_ == Lucene90PostingsFormat::BLOCK_SIZE) {
    refillDocs();
  }

  // Linear scan within the current buffer.
  int64_t doc;
  while (true) {
    doc = docBuffer_[docBufferUpto_];
    if (doc >= target) break;
    ++docBufferUpto_;
  }
  ++docBufferUpto_;
  return doc_ = static_cast<int>(doc);
}

// ---------------------------------------------------------------------------
// freq
// ---------------------------------------------------------------------------

int BlockDocsEnum::freq() const {
  if (!isFreqsRead_) {
    // Lazy decode the freq block for the current group of docs.
    // Note: docIn_ is positioned right after the doc block.
    // We need a mutable 'this' — cast away const for the lazy decode.
    auto* self = const_cast<BlockDocsEnum*>(this);
    self->pforUtil_.decode(*self->docIn_, self->freqBuffer_);
    self->isFreqsRead_ = true;
  }
  return static_cast<int>(freqBuffer_[docBufferUpto_ - 1]);
}

// ---------------------------------------------------------------------------
// Unimplemented position/offset/payload stubs
// ---------------------------------------------------------------------------

int BlockDocsEnum::nextPosition() { return -1; }
int BlockDocsEnum::startOffset() const { return -1; }
int BlockDocsEnum::endOffset() const { return -1; }
const ::lucene::BytesRef* BlockDocsEnum::getPayload() const { return nullptr; }

}  // namespace lucene::codecs::lucene90

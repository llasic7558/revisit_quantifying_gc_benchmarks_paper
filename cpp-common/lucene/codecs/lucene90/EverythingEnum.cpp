// Mirrors Apache Lucene 9.7.0 Lucene90PostingsReader.EverythingEnum.
// Phase 2 Task 15.

#include "EverythingEnum.hpp"

#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>
#include <utility>

#include "../../index/FieldInfo.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../store/IndexInput.hpp"
#include "IntBlockTermState.hpp"
#include "Lucene90PostingsFormat.hpp"
#include "Lucene90PostingsReader.hpp"  // readVIntBlock / prefixSum
#include "Lucene90SkipReader.hpp"

namespace lucene::codecs::lucene90 {

static constexpr int BLOCK_SIZE = Lucene90PostingsFormat::BLOCK_SIZE;

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

EverythingEnum::EverythingEnum(
    const ::lucene::index::FieldInfo& fieldInfo,
    std::shared_ptr<::lucene::store::IndexInput> startDocIn,
    std::shared_ptr<::lucene::store::IndexInput> posInShared,
    std::shared_ptr<::lucene::store::IndexInput> payInShared)
    : forUtil_(),
      pforUtil_(forUtil_),
      startDocIn_(std::move(startDocIn)) {

  indexHasOffsets_ = fieldInfo.getIndexOptions() >=
                     ::lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
  indexHasPayloads_ = fieldInfo.hasPayloads();

  // Clone .pos input eagerly (always needed by EverythingEnum).
  posIn_ = std::dynamic_pointer_cast<::lucene::store::IndexInput>(
      posInShared->clone());

  // Clone .pay input if offsets or payloads are present.
  if ((indexHasOffsets_ || indexHasPayloads_) && payInShared) {
    payIn_ = std::dynamic_pointer_cast<::lucene::store::IndexInput>(
        payInShared->clone());
  }

  if (indexHasOffsets_) {
    offsetStartDeltaBuffer_.resize(BLOCK_SIZE);
    offsetLengthBuffer_.resize(BLOCK_SIZE);
  } else {
    startOffset_ = -1;
    endOffset_   = -1;
  }

  if (indexHasPayloads_) {
    payloadLengthBuffer_.resize(BLOCK_SIZE);
    payloadBytes_.resize(128);
  }

  // Sentinel: last element = NO_MORE_DOCS.
  docBuffer_[BLOCK_SIZE] = NO_MORE_DOCS;
}

// ---------------------------------------------------------------------------
// canReuse
// ---------------------------------------------------------------------------

bool EverythingEnum::canReuse(const ::lucene::store::IndexInput* docIn,
                               const ::lucene::index::FieldInfo& fieldInfo) const {
  return docIn == startDocIn_.get() &&
         indexHasOffsets_ ==
             (fieldInfo.getIndexOptions() >=
              ::lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS) &&
         indexHasPayloads_ == fieldInfo.hasPayloads();
}

// ---------------------------------------------------------------------------
// reset
// ---------------------------------------------------------------------------

EverythingEnum* EverythingEnum::reset(const IntBlockTermState& termState, int flags) {
  docFreq_       = termState.docFreq;
  docTermStartFP_ = termState.docStartFP;
  posTermStartFP_ = termState.posStartFP;
  payTermStartFP_ = termState.payStartFP;
  skipOffset_    = termState.skipOffset;
  totalTermFreq_ = termState.totalTermFreq;
  singletonDocID_ = termState.singletonDocID;

  if (docFreq_ > 1) {
    if (!docIn_) {
      docIn_ = std::dynamic_pointer_cast<::lucene::store::IndexInput>(
          startDocIn_->clone());
    }
    docIn_->seek(docTermStartFP_);
  }

  posPendingFP_   = posTermStartFP_;
  payPendingFP_   = payTermStartFP_;
  posPendingCount_ = 0;

  if (termState.totalTermFreq < BLOCK_SIZE) {
    lastPosBlockFP_ = posTermStartFP_;
  } else if (termState.totalTermFreq == BLOCK_SIZE) {
    lastPosBlockFP_ = -1;
  } else {
    lastPosBlockFP_ = posTermStartFP_ + termState.lastPosBlockOffset;
  }

  needsOffsets_  = ::lucene::index::PostingsEnum::featureRequested(
                       flags, ::lucene::index::PostingsEnum::OFFSETS);
  needsPayloads_ = ::lucene::index::PostingsEnum::featureRequested(
                       flags, ::lucene::index::PostingsEnum::PAYLOADS);

  doc_           = -1;
  accum_         = 0;
  blockUpto_     = 0;

  if (docFreq_ > BLOCK_SIZE) {
    nextSkipDoc_ = BLOCK_SIZE - 1;
  } else {
    nextSkipDoc_ = NO_MORE_DOCS;
  }

  docBufferUpto_ = BLOCK_SIZE;  // force refill on first nextDoc
  skipped_       = false;
  return this;
}

// ---------------------------------------------------------------------------
// DocIdSetIterator
// ---------------------------------------------------------------------------

int EverythingEnum::docID() const { return doc_; }
int64_t EverythingEnum::cost() const { return docFreq_; }

// ---------------------------------------------------------------------------
// refillDocs (private)
// ---------------------------------------------------------------------------

void EverythingEnum::refillDocs() {
  const int left = docFreq_ - blockUpto_;
  assert(left >= 0);

  if (left >= BLOCK_SIZE) {
    pforUtil_.decodeAndPrefixSum(*docIn_, accum_, docBuffer_);
    pforUtil_.decode(*docIn_, freqBuffer_);
    blockUpto_ += BLOCK_SIZE;
  } else if (docFreq_ == 1) {
    docBuffer_[0]  = singletonDocID_;
    freqBuffer_[0] = totalTermFreq_;
    docBuffer_[1]  = NO_MORE_DOCS;
    blockUpto_++;
  } else {
    Lucene90PostingsReader::readVIntBlock(*docIn_, docBuffer_, freqBuffer_,
                                          left, /*indexHasFreq=*/true);
    Lucene90PostingsReader::prefixSum(docBuffer_, left, accum_);
    docBuffer_[left] = NO_MORE_DOCS;
    blockUpto_ += left;
  }

  accum_        = docBuffer_[BLOCK_SIZE - 1];
  docBufferUpto_ = 0;
  assert(docBuffer_[BLOCK_SIZE] == NO_MORE_DOCS);
}

// ---------------------------------------------------------------------------
// nextDoc
// ---------------------------------------------------------------------------

int EverythingEnum::nextDoc() {
  if (docBufferUpto_ == BLOCK_SIZE) {
    refillDocs();
  }

  doc_  = static_cast<int>(docBuffer_[docBufferUpto_]);
  freq_ = static_cast<int>(freqBuffer_[docBufferUpto_]);
  posPendingCount_ += freq_;
  ++docBufferUpto_;

  position_      = 0;
  lastStartOffset_ = 0;
  return doc_;
}

// ---------------------------------------------------------------------------
// advance
// ---------------------------------------------------------------------------

int EverythingEnum::advance(int target) {
  if (target > nextSkipDoc_) {
    if (!skipper_) {
      skipper_ = std::make_unique<Lucene90SkipReader>(
          std::dynamic_pointer_cast<::lucene::store::IndexInput>(docIn_->clone()),
          Lucene90PostingsFormat::MAX_SKIP_LEVELS,
          /*hasPos=*/true,
          indexHasOffsets_,
          indexHasPayloads_);
    }

    if (!skipped_) {
      assert(skipOffset_ != -1);
      skipper_->init(docTermStartFP_ + skipOffset_,
                     docTermStartFP_,
                     posTermStartFP_,
                     payTermStartFP_,
                     docFreq_);
      skipped_ = true;
    }

    const int newDocUpto = skipper_->skipTo(target) + 1;

    if (newDocUpto > blockUpto_ - BLOCK_SIZE + docBufferUpto_) {
      assert(newDocUpto % BLOCK_SIZE == 0);
      blockUpto_       = newDocUpto;
      docBufferUpto_   = BLOCK_SIZE;
      accum_           = skipper_->getDoc();
      docIn_->seek(skipper_->getDocPointer());
      posPendingFP_    = skipper_->getPosPointer();
      payPendingFP_    = skipper_->getPayPointer();
      posPendingCount_ = skipper_->getPosBufferUpto();
      lastStartOffset_ = 0;
      payloadByteUpto_ = skipper_->getPayloadByteUpto();
    }
    nextSkipDoc_ = skipper_->getNextSkipDoc();
  }

  if (docBufferUpto_ == BLOCK_SIZE) {
    refillDocs();
  }

  // Scan within block.
  int64_t doc;
  while (true) {
    doc  = docBuffer_[docBufferUpto_];
    freq_ = static_cast<int>(freqBuffer_[docBufferUpto_]);
    posPendingCount_ += freq_;
    ++docBufferUpto_;

    if (doc >= target) break;
  }

  position_      = 0;
  lastStartOffset_ = 0;
  return doc_ = static_cast<int>(doc);
}

// ---------------------------------------------------------------------------
// freq
// ---------------------------------------------------------------------------

int EverythingEnum::freq() const { return freq_; }

// ---------------------------------------------------------------------------
// refillPositions (private)
// ---------------------------------------------------------------------------

void EverythingEnum::refillPositions() {
  if (posIn_->getFilePointer() == lastPosBlockFP_) {
    // Last (partial) block: VInt-encoded.
    const int count = static_cast<int>(totalTermFreq_ % BLOCK_SIZE);
    int payloadLength  = 0;
    int offsetLength   = 0;
    payloadByteUpto_   = 0;

    for (int i = 0; i < count; ++i) {
      int code = posIn_->readVInt();

      if (indexHasPayloads_) {
        if ((code & 1) != 0) {
          payloadLength = posIn_->readVInt();
        }
        payloadLengthBuffer_[i] = payloadLength;
        posDeltaBuffer_[i]      = static_cast<int64_t>(static_cast<unsigned>(code) >> 1);

        if (payloadLength != 0) {
          const int needed = payloadByteUpto_ + payloadLength;
          if (needed > static_cast<int>(payloadBytes_.size())) {
            payloadBytes_.resize(needed * 2);
          }
          posIn_->readBytes(payloadBytes_.data() + payloadByteUpto_, payloadLength);
          payloadByteUpto_ += payloadLength;
        }
      } else {
        posDeltaBuffer_[i] = code;
      }

      if (indexHasOffsets_) {
        int deltaCode = posIn_->readVInt();
        if ((deltaCode & 1) != 0) {
          offsetLength = posIn_->readVInt();
        }
        offsetStartDeltaBuffer_[i] =
            static_cast<int64_t>(static_cast<unsigned>(deltaCode) >> 1);
        offsetLengthBuffer_[i] = offsetLength;
      }
    }
    payloadByteUpto_ = 0;

  } else {
    // Full block: PFor-encoded.
    pforUtil_.decode(*posIn_, posDeltaBuffer_);

    if (indexHasPayloads_) {
      if (needsPayloads_) {
        pforUtil_.decode(*payIn_, payloadLengthBuffer_.data());
        int numBytes = payIn_->readVInt();
        if (numBytes > static_cast<int>(payloadBytes_.size())) {
          payloadBytes_.resize(numBytes);
        }
        payIn_->readBytes(payloadBytes_.data(), numBytes);
      } else {
        pforUtil_.skip(*payIn_);         // skip lengths
        int numBytes = payIn_->readVInt();
        payIn_->seek(payIn_->getFilePointer() + numBytes);  // skip bytes
      }
      payloadByteUpto_ = 0;
    }

    if (indexHasOffsets_) {
      if (needsOffsets_) {
        pforUtil_.decode(*payIn_, offsetStartDeltaBuffer_.data());
        pforUtil_.decode(*payIn_, offsetLengthBuffer_.data());
      } else {
        pforUtil_.skip(*payIn_);   // skip starts
        pforUtil_.skip(*payIn_);   // skip lengths
      }
    }
  }
}

// ---------------------------------------------------------------------------
// skipPositions (private)
// ---------------------------------------------------------------------------

void EverythingEnum::skipPositions() {
  int toSkip = posPendingCount_ - freq_;

  const int leftInBlock = BLOCK_SIZE - posBufferUpto_;
  if (toSkip < leftInBlock) {
    int end = posBufferUpto_ + toSkip;
    while (posBufferUpto_ < end) {
      if (indexHasPayloads_) {
        payloadByteUpto_ +=
            static_cast<int>(payloadLengthBuffer_[posBufferUpto_]);
      }
      ++posBufferUpto_;
    }
  } else {
    toSkip -= leftInBlock;

    while (toSkip >= BLOCK_SIZE) {
      assert(posIn_->getFilePointer() != lastPosBlockFP_);
      pforUtil_.skip(*posIn_);

      if (indexHasPayloads_) {
        pforUtil_.skip(*payIn_);
        int numBytes = payIn_->readVInt();
        payIn_->seek(payIn_->getFilePointer() + numBytes);
      }
      if (indexHasOffsets_) {
        pforUtil_.skip(*payIn_);
        pforUtil_.skip(*payIn_);
      }
      toSkip -= BLOCK_SIZE;
    }

    refillPositions();
    payloadByteUpto_ = 0;
    posBufferUpto_   = 0;

    while (posBufferUpto_ < toSkip) {
      if (indexHasPayloads_) {
        payloadByteUpto_ +=
            static_cast<int>(payloadLengthBuffer_[posBufferUpto_]);
      }
      ++posBufferUpto_;
    }
  }

  position_      = 0;
  lastStartOffset_ = 0;
}

// ---------------------------------------------------------------------------
// nextPosition
// ---------------------------------------------------------------------------

int EverythingEnum::nextPosition() {
  assert(posPendingCount_ > 0);

  if (posPendingFP_ != -1) {
    posIn_->seek(posPendingFP_);
    posPendingFP_ = -1;

    if (payPendingFP_ != -1 && payIn_) {
      payIn_->seek(payPendingFP_);
      payPendingFP_ = -1;
    }

    posBufferUpto_ = BLOCK_SIZE;  // force refill
  }

  if (posPendingCount_ > freq_) {
    skipPositions();
    posPendingCount_ = freq_;
  }

  if (posBufferUpto_ == BLOCK_SIZE) {
    refillPositions();
    posBufferUpto_ = 0;
  }

  position_ += static_cast<int>(posDeltaBuffer_[posBufferUpto_]);

  if (indexHasPayloads_) {
    payloadLength_ = static_cast<int>(payloadLengthBuffer_[posBufferUpto_]);
    payload_.bytes.assign(payloadBytes_.begin() + payloadByteUpto_,
                          payloadBytes_.begin() + payloadByteUpto_ + payloadLength_);
    payload_.offset = 0;
    payload_.length = payloadLength_;
    payloadByteUpto_ += payloadLength_;
  }

  if (indexHasOffsets_) {
    startOffset_ = lastStartOffset_ +
                   static_cast<int>(offsetStartDeltaBuffer_[posBufferUpto_]);
    endOffset_   = startOffset_ +
                   static_cast<int>(offsetLengthBuffer_[posBufferUpto_]);
    lastStartOffset_ = startOffset_;
  }

  ++posBufferUpto_;
  --posPendingCount_;
  return position_;
}

// ---------------------------------------------------------------------------
// startOffset / endOffset / getPayload
// ---------------------------------------------------------------------------

int EverythingEnum::startOffset() const { return startOffset_; }
int EverythingEnum::endOffset()   const { return endOffset_; }

const ::lucene::BytesRef* EverythingEnum::getPayload() const {
  if (payloadLength_ == 0) return nullptr;
  return &payload_;
}

}  // namespace lucene::codecs::lucene90

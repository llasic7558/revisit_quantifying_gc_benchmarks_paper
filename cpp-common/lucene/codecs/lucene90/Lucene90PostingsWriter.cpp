// Mirrors Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.Lucene90PostingsWriter
//
// Phase 4 Task 6.

#include "Lucene90PostingsWriter.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <memory>
#include <utility>

#include "../../BytesRef.hpp"
#include "../../CorruptIndexException.hpp"
#include "../../IOException.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/FieldInfos.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../index/NumericDocValues.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/DataOutput.hpp"
#include "../../store/IndexOutput.hpp"
#include "../BlockTermState.hpp"
#include "../CodecUtil.hpp"
#include "../SegmentWriteState.hpp"
#include "IntBlockTermState.hpp"
#include "Lucene90PostingsFormat.hpp"
#include "Lucene90SkipWriter.hpp"

// MAX_POSITION from IndexWriter: Integer.MAX_VALUE - 128 = 2_147_483_519
// Java: IndexWriter.MAX_POSITION = Integer.MAX_VALUE - 128
static constexpr int32_t MAX_POSITION = 2147483519;

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Lucene90PostingsWriter::Lucene90PostingsWriter(
    lucene::codecs::SegmentWriteState& state)
    : forUtil_(),
      pforUtil_(forUtil_) {

  // Pre-size payload buffer to 128 bytes (Java default: new byte[128]).
  payloadBytes_.resize(128);

  bool success = false;

  // .doc file — always present.
  const std::string docFileName =
      lucene::index::IndexFileNames::segmentFileName(
          state.segmentInfo->getName(),
          state.segmentSuffix,
          Lucene90PostingsFormat::DOC_EXTENSION);

  docOut_ = state.directory->createOutput(docFileName, state.context);

  std::shared_ptr<lucene::store::IndexOutput> posOut = nullptr;
  std::shared_ptr<lucene::store::IndexOutput> payOut = nullptr;

  try {
    CodecUtil::writeIndexHeader(
        *docOut_,
        Lucene90PostingsFormat::DOC_CODEC,
        Lucene90PostingsFormat::VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    if (state.fieldInfos->hasProx()) {
      // .pos file
      const std::string posFileName =
          lucene::index::IndexFileNames::segmentFileName(
              state.segmentInfo->getName(),
              state.segmentSuffix,
              Lucene90PostingsFormat::POS_EXTENSION);
      posOut = state.directory->createOutput(posFileName, state.context);
      CodecUtil::writeIndexHeader(
          *posOut,
          Lucene90PostingsFormat::POS_CODEC,
          Lucene90PostingsFormat::VERSION_CURRENT,
          state.segmentInfo->getId().data(),
          state.segmentSuffix);

      if (state.fieldInfos->hasPayloads() || state.fieldInfos->hasOffsets()) {
        // .pay file
        const std::string payFileName =
            lucene::index::IndexFileNames::segmentFileName(
                state.segmentInfo->getName(),
                state.segmentSuffix,
                Lucene90PostingsFormat::PAY_EXTENSION);
        payOut = state.directory->createOutput(payFileName, state.context);
        CodecUtil::writeIndexHeader(
            *payOut,
            Lucene90PostingsFormat::PAY_CODEC,
            Lucene90PostingsFormat::VERSION_CURRENT,
            state.segmentInfo->getId().data(),
            state.segmentSuffix);
      }
    }

    posOut_ = std::move(posOut);
    payOut_ = std::move(payOut);
    success = true;
  } catch (...) {
    if (!success) {
      try { if (docOut_) docOut_->close(); } catch (...) {}
      try { if (posOut)  posOut->close();  } catch (...) {}
      try { if (payOut)  payOut->close();  } catch (...) {}
    }
    throw;
  }

  // Build the skip writer.
  skipWriter_ = std::make_unique<Lucene90SkipWriter>(
      Lucene90PostingsFormat::MAX_SKIP_LEVELS,
      Lucene90PostingsFormat::BLOCK_SIZE,
      state.segmentInfo->maxDoc(),
      docOut_.get(),
      posOut_.get(),
      payOut_.get());
}

// ---------------------------------------------------------------------------
// Destructor — ensure files are closed even on abnormal exit.
// ---------------------------------------------------------------------------

Lucene90PostingsWriter::~Lucene90PostingsWriter() {
  try { close(); } catch (...) {}
}

// ---------------------------------------------------------------------------
// newTermState
// ---------------------------------------------------------------------------

std::shared_ptr<lucene::codecs::BlockTermState>
Lucene90PostingsWriter::newTermState() {
  return std::make_shared<IntBlockTermState>();
}

// ---------------------------------------------------------------------------
// init — write TERMS_CODEC header + BLOCK_SIZE to the terms-dict file
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::init(
    lucene::store::IndexOutput& termsOut,
    const lucene::codecs::SegmentWriteState& state) {

  CodecUtil::writeIndexHeader(
      termsOut,
      Lucene90PostingsFormat::TERMS_CODEC,
      Lucene90PostingsFormat::VERSION_CURRENT,
      state.segmentInfo->getId().data(),
      state.segmentSuffix);

  termsOut.writeVInt(
      static_cast<int32_t>(Lucene90PostingsFormat::BLOCK_SIZE));
}

// ---------------------------------------------------------------------------
// setField
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::setField(
    const lucene::index::FieldInfo& fieldInfo) {

  // Let the base class update writeFreqs_/writePositions_/writeOffsets_/
  // writePayloads_.
  PushPostingsWriterBase::setField(fieldInfo);

  skipWriter_->setField(writePositions_, writeOffsets_, writePayloads_);

  // Reset per-field delta-coding state.
  lastDocStartFP_   = 0;
  lastPosStartFP_   = 0;
  lastPayStartFP_   = 0;
  lastSingletonDocID_ = -1;

  fieldHasNorms_ = fieldInfo.hasNorms();
}

// ---------------------------------------------------------------------------
// startTerm
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::startTerm(
    lucene::index::NumericDocValues* norms) {

  docStartFP_ = docOut_->getFilePointer();
  if (writePositions_) {
    posStartFP_ = posOut_->getFilePointer();
    if (writePayloads_ || writeOffsets_) {
      payStartFP_ = payOut_->getFilePointer();
    }
  }

  lastDocID_      = 0;
  lastBlockDocID_ = -1;
  skipWriter_.get()->resetSkip();
  norms_          = norms;
  // Note: CompetitiveImpactAccumulator is stubbed (see TODO below).
}

// ---------------------------------------------------------------------------
// startDoc
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::startDoc(int docID, int termDocFreq) {
  // When the previous block just filled (docBufferUpto was reset to 0 at
  // the end of finishDoc), and there's at least one full block already
  // written (lastBlockDocID != -1), buffer the skip entry.
  if (lastBlockDocID_ != -1 && docBufferUpto_ == 0) {
    // TODO Phase 5+ impacts: pass a real CompetitiveImpactAccumulator here.
    // For now we pass zero impacts (empty accumulator) which makes
    // Lucene90SkipWriter emit vint(0) for impactsLen — compatible with
    // the existing reader (see Lucene90ScoreSkipReader).
    skipWriter_->bufferSkip(
        lastBlockDocID_,
        docCount_,
        0,                       // docFP unused — Lucene90SkipWriter reads docOut_ directly
        lastBlockPosFP_,         // pos file pointer at end of last full block
        lastBlockPosBufferUpto_,
        lastBlockPayloadByteUpto_,
        lastBlockPayFP_);        // pay file pointer at end of last full block
    // Note: competitiveFreqNormAccumulator.clear() omitted (stubbed).
  }

  const int32_t docDelta = docID - lastDocID_;

  if (docID < 0 || (docCount_ > 0 && docDelta <= 0)) {
    throw lucene::CorruptIndexException(
        "docs out of order (" + std::to_string(docID) +
        " <= " + std::to_string(lastDocID_) + " ) in " + docOut_->getName());
  }

  docDeltaBuffer_[docBufferUpto_] = static_cast<int64_t>(docDelta);
  if (writeFreqs_) {
    freqBuffer_[docBufferUpto_] = static_cast<int64_t>(termDocFreq);
  }

  ++docBufferUpto_;
  ++docCount_;

  if (docBufferUpto_ == Lucene90PostingsFormat::BLOCK_SIZE) {
    pforUtil_.encode(docDeltaBuffer_, *docOut_);
    if (writeFreqs_) {
      pforUtil_.encode(freqBuffer_, *docOut_);
    }
    // NOTE: don't reset docBufferUpto_ here; finishDoc() will do so
    // (it needs to see that the block was filled to save skip data).
  }

  lastDocID_      = docID;
  lastPosition_   = 0;
  lastStartOffset_ = 0;

  // TODO Phase 5+ impacts: accumulate freq/norm for competitive impacts.
  // competitiveFreqNormAccumulator_.add(writeFreqs_ ? termDocFreq : 1, norm);
}

// ---------------------------------------------------------------------------
// addPosition
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::addPosition(
    int position,
    const lucene::BytesRef* payload,
    int startOffset,
    int endOffset) {

  if (position > MAX_POSITION) {
    throw lucene::CorruptIndexException(
        "position=" + std::to_string(position) +
        " is too large (> MAX_POSITION=" + std::to_string(MAX_POSITION) +
        ") in " + docOut_->getName());
  }
  if (position < 0) {
    throw lucene::CorruptIndexException(
        "position=" + std::to_string(position) + " is < 0 in " + docOut_->getName());
  }

  posDeltaBuffer_[posBufferUpto_] =
      static_cast<int64_t>(position - lastPosition_);

  if (writePayloads_) {
    const bool hasPayload = (payload != nullptr && payload->length > 0);
    payloadLengthBuffer_[posBufferUpto_] =
        static_cast<int64_t>(hasPayload ? payload->length : 0);

    if (hasPayload) {
      const int32_t plen = payload->length;
      if (payloadByteUpto_ + plen > static_cast<int32_t>(payloadBytes_.size())) {
        payloadBytes_.resize(static_cast<size_t>(payloadByteUpto_ + plen) * 2);
      }
      // BytesRef::bytes is std::vector<uint8_t>; access via .data() + offset.
      std::memcpy(payloadBytes_.data() + payloadByteUpto_,
                  payload->bytes.data() + static_cast<size_t>(payload->offset),
                  static_cast<size_t>(plen));
      payloadByteUpto_ += plen;
    }
  }

  if (writeOffsets_) {
    offsetStartDeltaBuffer_[posBufferUpto_] =
        static_cast<int64_t>(startOffset - lastStartOffset_);
    offsetLengthBuffer_[posBufferUpto_] =
        static_cast<int64_t>(endOffset - startOffset);
    lastStartOffset_ = startOffset;
  }

  ++posBufferUpto_;
  lastPosition_ = position;

  if (posBufferUpto_ == Lucene90PostingsFormat::BLOCK_SIZE) {
    pforUtil_.encode(posDeltaBuffer_, *posOut_);

    if (writePayloads_) {
      pforUtil_.encode(payloadLengthBuffer_, *payOut_);
      payOut_->writeVInt(payloadByteUpto_);
      payOut_->writeBytes(payloadBytes_.data(), static_cast<size_t>(payloadByteUpto_));
      payloadByteUpto_ = 0;
    }
    if (writeOffsets_) {
      pforUtil_.encode(offsetStartDeltaBuffer_, *payOut_);
      pforUtil_.encode(offsetLengthBuffer_,     *payOut_);
    }
    posBufferUpto_ = 0;
  }
}

// ---------------------------------------------------------------------------
// finishDoc
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::finishDoc() {
  // A full doc block was just written; save skip data for next bufferSkip.
  if (docBufferUpto_ == Lucene90PostingsFormat::BLOCK_SIZE) {
    lastBlockDocID_ = lastDocID_;
    if (posOut_) {
      if (payOut_) {
        lastBlockPayFP_ = payOut_->getFilePointer();
      }
      lastBlockPosFP_          = posOut_->getFilePointer();
      lastBlockPosBufferUpto_  = posBufferUpto_;
      lastBlockPayloadByteUpto_ = payloadByteUpto_;
    }
    docBufferUpto_ = 0;
  }
}

// ---------------------------------------------------------------------------
// finishTerm
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::finishTerm(
    lucene::codecs::BlockTermState& _state) {

  auto& state = static_cast<IntBlockTermState&>(_state);

  // docFreq must already be filled by PushPostingsWriterBase::writeTerm().
  // docCount_ must equal state.docFreq.
  // (Java assertion: assert state.docFreq == docCount_)

  // ---- singleton optimisation ----
  int32_t singletonDocID;
  if (state.docFreq == 1) {
    // Pulse the single doc id into the term dictionary; freq is implicitly
    // totalTermFreq.
    singletonDocID = static_cast<int32_t>(docDeltaBuffer_[0]);
  } else {
    singletonDocID = -1;
    // vInt-encode the tail (docs that didn't fill a full block).
    for (int32_t i = 0; i < docBufferUpto_; ++i) {
      const int32_t docDelta = static_cast<int32_t>(docDeltaBuffer_[i]);
      const int32_t freq     = static_cast<int32_t>(freqBuffer_[i]);
      if (!writeFreqs_) {
        docOut_->writeVInt(docDelta);
      } else if (freq == 1) {
        docOut_->writeVInt((docDelta << 1) | 1);
      } else {
        docOut_->writeVInt(docDelta << 1);
        docOut_->writeVInt(freq);
      }
    }
  }

  // ---- position tail ----
  int64_t lastPosBlockOffset;
  if (writePositions_) {
    if (state.totalTermFreq > Lucene90PostingsFormat::BLOCK_SIZE) {
      // Record file offset for last pos in last full block.
      lastPosBlockOffset = posOut_->getFilePointer() - posStartFP_;
    } else {
      lastPosBlockOffset = -1;
    }

    if (posBufferUpto_ > 0) {
      // vInt-encode the tail positions / payloads / offsets.
      int32_t lastPayloadLength   = -1;  // force first payload length to be written
      int32_t lastOffsetLength    = -1;  // force first offset length to be written
      int32_t payloadBytesReadUpto = 0;

      for (int32_t i = 0; i < posBufferUpto_; ++i) {
        const int32_t posDelta = static_cast<int32_t>(posDeltaBuffer_[i]);

        if (writePayloads_) {
          const int32_t payloadLength =
              static_cast<int32_t>(payloadLengthBuffer_[i]);
          if (payloadLength != lastPayloadLength) {
            lastPayloadLength = payloadLength;
            posOut_->writeVInt((posDelta << 1) | 1);
            posOut_->writeVInt(payloadLength);
          } else {
            posOut_->writeVInt(posDelta << 1);
          }
          if (payloadLength != 0) {
            posOut_->writeBytes(
                payloadBytes_.data() + payloadBytesReadUpto,
                static_cast<size_t>(payloadLength));
            payloadBytesReadUpto += payloadLength;
          }
        } else {
          posOut_->writeVInt(posDelta);
        }

        if (writeOffsets_) {
          const int32_t delta =
              static_cast<int32_t>(offsetStartDeltaBuffer_[i]);
          const int32_t length =
              static_cast<int32_t>(offsetLengthBuffer_[i]);
          if (length == lastOffsetLength) {
            posOut_->writeVInt(delta << 1);
          } else {
            posOut_->writeVInt((delta << 1) | 1);
            posOut_->writeVInt(length);
            lastOffsetLength = length;
          }
        }
      }

      if (writePayloads_) {
        // All payload bytes in the tail should have been consumed.
        payloadByteUpto_ = 0;
      }
    }
  } else {
    lastPosBlockOffset = -1;
  }

  // ---- skip data ----
  int64_t skipOffset;
  if (docCount_ > Lucene90PostingsFormat::BLOCK_SIZE) {
    skipOffset = skipWriter_->writeSkip(*docOut_) - docStartFP_;
  } else {
    skipOffset = -1;
  }

  // ---- populate state ----
  state.docStartFP       = docStartFP_;
  state.posStartFP       = posStartFP_;
  state.payStartFP       = payStartFP_;
  state.singletonDocID   = singletonDocID;
  state.skipOffset       = skipOffset;
  state.lastPosBlockOffset = lastPosBlockOffset;

  // ---- reset for next term ----
  docBufferUpto_ = 0;
  posBufferUpto_ = 0;
  lastDocID_     = 0;
  docCount_      = 0;
}

// ---------------------------------------------------------------------------
// encodeTerm — write delta-coded per-term metadata to the terms dict
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::encodeTerm(
    lucene::store::DataOutput& out,
    const lucene::index::FieldInfo& /*fieldInfo*/,
    const lucene::codecs::BlockTermState& _state,
    bool absolute) {

  const auto& state = static_cast<const IntBlockTermState&>(_state);

  if (absolute) {
    // Reset deltas to empty-state values.
    lastDocStartFP_    = 0;
    lastPosStartFP_    = 0;
    lastPayStartFP_    = 0;
    lastSingletonDocID_ = -1;
  }

  // Encode docStartFP delta or singleton-doc-id delta.
  if (lastSingletonDocID_ != -1
      && state.singletonDocID != -1
      && state.docStartFP == lastDocStartFP_) {
    // Both terms are singletons that share the same .doc file position.
    // Encode the doc-id delta (zig-zag) rather than a file pointer delta.
    // Java: (BitUtil.zigZagEncode(delta) << 1) | 0x01
    const int64_t delta =
        static_cast<int64_t>(state.singletonDocID) -
        static_cast<int64_t>(lastSingletonDocID_);
    // BitUtil.zigZagEncode(n) = (n << 1) ^ (n >> 63)
    const int64_t encoded =
        (delta << 1LL) ^ (delta >> 63LL);
    out.writeVLong((encoded << 1LL) | 0x01LL);
  } else {
    const int64_t fpDelta = state.docStartFP - lastDocStartFP_;
    out.writeVLong(fpDelta << 1LL);
    if (state.singletonDocID != -1) {
      out.writeVInt(state.singletonDocID);
    }
  }

  if (writePositions_) {
    out.writeVLong(state.posStartFP - lastPosStartFP_);
    if (writePayloads_ || writeOffsets_) {
      out.writeVLong(state.payStartFP - lastPayStartFP_);
    }
    if (state.lastPosBlockOffset != -1) {
      out.writeVLong(state.lastPosBlockOffset);
    }
  }

  if (state.skipOffset != -1) {
    out.writeVLong(state.skipOffset);
  }

  // Update delta-coding baseline.
  lastDocStartFP_    = state.docStartFP;
  lastPosStartFP_    = state.posStartFP;
  lastPayStartFP_    = state.payStartFP;
  lastSingletonDocID_ = state.singletonDocID;
}

// ---------------------------------------------------------------------------
// close
// ---------------------------------------------------------------------------

void Lucene90PostingsWriter::close() {
  if (!docOut_) {
    return;  // already closed
  }

  bool success = false;
  try {
    if (docOut_) CodecUtil::writeFooter(*docOut_);
    if (posOut_) CodecUtil::writeFooter(*posOut_);
    if (payOut_) CodecUtil::writeFooter(*payOut_);
    success = true;
  } catch (...) {
    // Close even on error to avoid resource leaks.
    try { if (docOut_) { docOut_->close(); docOut_.reset(); } } catch (...) {}
    try { if (posOut_) { posOut_->close(); posOut_.reset(); } } catch (...) {}
    try { if (payOut_) { payOut_->close(); payOut_.reset(); } } catch (...) {}
    throw;
  }

  if (success) {
    try { docOut_->close(); } catch (...) {}
    try { if (posOut_) posOut_->close(); } catch (...) {}
    try { if (payOut_) payOut_->close(); } catch (...) {}
    docOut_.reset();
    posOut_.reset();
    payOut_.reset();
  }
}

}  // namespace lucene::codecs::lucene90

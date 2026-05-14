// Mirrors Apache Lucene 9.7.0 org.apache.lucene.codecs.lucene90.Lucene90PostingsReader.
// Phase 2 Task 14: ctor, init, newTermState, decodeTerm, checkIntegrity, close.
// Phase 2 Task 15: postings() + impacts() wired to BlockDocsEnum / EverythingEnum.

#include "Lucene90PostingsReader.hpp"

#include <stdexcept>
#include <string>
#include <memory>

#include "../../CorruptIndexException.hpp"
#include "../../IOException.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/FieldInfos.hpp"
#include "../../index/IndexFileNames.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../index/PostingsEnum.hpp"
#include "../../index/SegmentInfo.hpp"
#include "../../store/IndexInput.hpp"
#include "../../store/DataInput.hpp"
#include "../BlockTermState.hpp"
#include "../CodecUtil.hpp"
#include "../SegmentReadState.hpp"
#include "BlockDocsEnum.hpp"
#include "EverythingEnum.hpp"
#include "ForUtil.hpp"
#include "IntBlockTermState.hpp"
#include "Lucene90PostingsFormat.hpp"

namespace lucene::codecs::lucene90 {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

Lucene90PostingsReader::Lucene90PostingsReader(
    const lucene::codecs::SegmentReadState& state) {

  bool success = false;

  // .doc file — always present.
  const std::string docName =
      lucene::index::IndexFileNames::segmentFileName(
          state.segmentInfo->getName(),
          state.segmentSuffix,
          Lucene90PostingsFormat::DOC_EXTENSION);

  try {
    docIn_ = state.directory->openInput(docName, state.context);

    version_ = CodecUtil::checkIndexHeader(
        *docIn_,
        Lucene90PostingsFormat::DOC_CODEC,
        VERSION_START,
        VERSION_CURRENT,
        state.segmentInfo->getId().data(),
        state.segmentSuffix);

    // Cheap footer structure check (not full checksum — too expensive on open).
    CodecUtil::retrieveChecksum(*docIn_);

    // .pos file — only when at least one field has positions.
    if (state.fieldInfos->hasProx()) {
      const std::string posName =
          lucene::index::IndexFileNames::segmentFileName(
              state.segmentInfo->getName(),
              state.segmentSuffix,
              Lucene90PostingsFormat::POS_EXTENSION);

      posIn_ = state.directory->openInput(posName, state.context);
      CodecUtil::checkIndexHeader(
          *posIn_,
          Lucene90PostingsFormat::POS_CODEC,
          version_, version_,
          state.segmentInfo->getId().data(),
          state.segmentSuffix);
      CodecUtil::retrieveChecksum(*posIn_);

      // .pay file — only when at least one field has payloads or offsets.
      if (state.fieldInfos->hasPayloads() || state.fieldInfos->hasOffsets()) {
        const std::string payName =
            lucene::index::IndexFileNames::segmentFileName(
                state.segmentInfo->getName(),
                state.segmentSuffix,
                Lucene90PostingsFormat::PAY_EXTENSION);

        payIn_ = state.directory->openInput(payName, state.context);
        CodecUtil::checkIndexHeader(
            *payIn_,
            Lucene90PostingsFormat::PAY_CODEC,
            version_, version_,
            state.segmentInfo->getId().data(),
            state.segmentSuffix);
        CodecUtil::retrieveChecksum(*payIn_);
      }
    }

    success = true;
  } catch (...) {
    if (!success) {
      // Close any handles that were successfully opened.
      try { if (docIn_) docIn_->close(); } catch (...) {}
      try { if (posIn_) posIn_->close(); } catch (...) {}
      try { if (payIn_) payIn_->close(); } catch (...) {}
    }
    throw;
  }
}

// ---------------------------------------------------------------------------
// Destructor
// ---------------------------------------------------------------------------

Lucene90PostingsReader::~Lucene90PostingsReader() {
  try { close(); } catch (...) {}
}

// ---------------------------------------------------------------------------
// init — verify the terms-dict postings header
// ---------------------------------------------------------------------------

void Lucene90PostingsReader::init(lucene::store::IndexInput& termsIn,
                                  const lucene::codecs::SegmentReadState& state) {
  // Verify codec + version match what we opened in the ctor.
  CodecUtil::checkIndexHeader(
      termsIn,
      Lucene90PostingsFormat::TERMS_CODEC,
      VERSION_START,
      VERSION_CURRENT,
      state.segmentInfo->getId().data(),
      state.segmentSuffix);

  const int32_t indexBlockSize = termsIn.readVInt();
  if (indexBlockSize != Lucene90PostingsFormat::BLOCK_SIZE) {
    throw std::runtime_error(
        "index-time BLOCK_SIZE (" + std::to_string(indexBlockSize) +
        ") != read-time BLOCK_SIZE (" +
        std::to_string(Lucene90PostingsFormat::BLOCK_SIZE) + ")");
  }
}

// ---------------------------------------------------------------------------
// newTermState
// ---------------------------------------------------------------------------

std::unique_ptr<lucene::codecs::BlockTermState>
Lucene90PostingsReader::newTermState() {
  return std::make_unique<IntBlockTermState>();
}

// ---------------------------------------------------------------------------
// decodeTerm — populate IntBlockTermState from the terms-dict byte stream
// ---------------------------------------------------------------------------

void Lucene90PostingsReader::decodeTerm(
    lucene::store::DataInput& in,
    const lucene::index::FieldInfo& fieldInfo,
    lucene::codecs::BlockTermState& _state,
    bool absolute) {

  auto& termState = static_cast<IntBlockTermState&>(_state);

  const bool fieldHasPositions =
      fieldInfo.getIndexOptions() >=
      lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;
  const bool fieldHasOffsets =
      fieldInfo.getIndexOptions() >=
      lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
  const bool fieldHasPayloads = fieldInfo.hasPayloads();

  if (absolute) {
    termState.docStartFP = 0;
    termState.posStartFP = 0;
    termState.payStartFP = 0;
  }

  // Read delta-coded docStartFP / singletonDocID.
  // Low bit distinguishes docFP-delta (0) from singletonDocID-delta (1).
  const int64_t l = in.readVLong();
  if ((l & 0x01) == 0) {
    // Packed FP delta.
    termState.docStartFP += static_cast<int64_t>(static_cast<uint64_t>(l) >> 1);
    if (termState.docFreq == 1) {
      termState.singletonDocID = in.readVInt();
    } else {
      termState.singletonDocID = -1;
    }
  } else {
    // Singleton doc ID delta (zig-zag encoded).
    // Java: termState.singletonDocID += BitUtil.zigZagDecode(l >>> 1)
    // BitUtil.zigZagDecode(n) = (n >>> 1) ^ -(n & 1)
    // So: zigZagDecode(l >>> 1) = ((l >>> 2) ^ -((l >>> 1) & 1))
    const uint64_t ul = static_cast<uint64_t>(l);
    const int64_t n   = static_cast<int64_t>(ul >> 1);  // l >>> 1
    const int64_t decoded = static_cast<int64_t>(
        (static_cast<uint64_t>(n) >> 1) ^ static_cast<uint64_t>(-(n & 1LL)));
    termState.singletonDocID += static_cast<int32_t>(decoded);
  }

  if (fieldHasPositions) {
    termState.posStartFP += in.readVLong();
    if (fieldHasOffsets || fieldHasPayloads) {
      termState.payStartFP += in.readVLong();
    }
    if (termState.totalTermFreq > Lucene90PostingsFormat::BLOCK_SIZE) {
      termState.lastPosBlockOffset = in.readVLong();
    } else {
      termState.lastPosBlockOffset = -1;
    }
  }

  if (termState.docFreq > Lucene90PostingsFormat::BLOCK_SIZE) {
    termState.skipOffset = in.readVLong();
  } else {
    termState.skipOffset = -1;
  }
}

// ---------------------------------------------------------------------------
// checkIntegrity — full checksum validation of .doc / .pos / .pay
// ---------------------------------------------------------------------------

void Lucene90PostingsReader::checkIntegrity() {
  if (docIn_) {
    CodecUtil::retrieveChecksum(*docIn_);
  }
  if (posIn_) {
    CodecUtil::retrieveChecksum(*posIn_);
  }
  if (payIn_) {
    CodecUtil::retrieveChecksum(*payIn_);
  }
}

// ---------------------------------------------------------------------------
// close
// ---------------------------------------------------------------------------

void Lucene90PostingsReader::close() {
  try {
    if (docIn_) { docIn_->close(); docIn_.reset(); }
  } catch (...) {}
  try {
    if (posIn_) { posIn_->close(); posIn_.reset(); }
  } catch (...) {}
  try {
    if (payIn_) { payIn_->close(); payIn_.reset(); }
  } catch (...) {}
}

// ---------------------------------------------------------------------------
// postings
// ---------------------------------------------------------------------------

std::unique_ptr<::lucene::index::PostingsEnum>
Lucene90PostingsReader::postings(
    const lucene::index::FieldInfo& fieldInfo,
    lucene::codecs::BlockTermState& state,
    ::lucene::index::PostingsEnum* reuse,
    int flags) {

  const auto& termState = static_cast<const IntBlockTermState&>(state);

  const bool indexHasPositions =
      fieldInfo.getIndexOptions() >=
      lucene::index::IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;

  (void)reuse;  // reuse optimisation not implemented; always allocate fresh.

  if (!indexHasPositions ||
      !::lucene::index::PostingsEnum::featureRequested(
          flags, ::lucene::index::PostingsEnum::POSITIONS)) {

    auto docsEnum = std::make_unique<BlockDocsEnum>(fieldInfo, docIn_);
    docsEnum->reset(termState, flags);
    return docsEnum;

  } else {

    auto evEnum = std::make_unique<EverythingEnum>(fieldInfo, docIn_, posIn_, payIn_);
    evEnum->reset(termState, flags);
    return evEnum;
  }
}

// ---------------------------------------------------------------------------
// impacts — Phase 2: delegate to postings() (no BlockMaxWAND)
// ---------------------------------------------------------------------------

std::unique_ptr<::lucene::index::PostingsEnum>
Lucene90PostingsReader::impacts(
    const lucene::index::FieldInfo& fieldInfo,
    lucene::codecs::BlockTermState& state,
    int flags) {
  // TODO(Task 24 / BlockMaxWAND): implement BlockImpacts* variants.
  return postings(fieldInfo, state, /*reuse=*/nullptr, flags);
}

// ---------------------------------------------------------------------------
// Static utilities
// ---------------------------------------------------------------------------

// static
void Lucene90PostingsReader::readVIntBlock(lucene::store::IndexInput& docIn,
                                           int64_t* docBuffer,
                                           int64_t* freqBuffer,
                                           int num,
                                           bool indexHasFreq) {
  if (indexHasFreq) {
    for (int i = 0; i < num; ++i) {
      const int32_t code = docIn.readVInt();
      docBuffer[i] = static_cast<uint32_t>(code) >> 1;
      if ((code & 1) != 0) {
        freqBuffer[i] = 1;
      } else {
        freqBuffer[i] = docIn.readVInt();
      }
    }
  } else {
    for (int i = 0; i < num; ++i) {
      docBuffer[i] = docIn.readVInt();
    }
  }
}

// static
void Lucene90PostingsReader::prefixSum(int64_t* buffer, int count, int64_t base) {
  buffer[0] += base;
  for (int i = 1; i < count; ++i) {
    buffer[i] += buffer[i - 1];
  }
}

// static
int Lucene90PostingsReader::findFirstGreater(const int64_t* buffer, int target,
                                              int from) {
  for (int i = from; i < Lucene90PostingsFormat::BLOCK_SIZE; ++i) {
    if (buffer[i] >= target) return i;
  }
  return Lucene90PostingsFormat::BLOCK_SIZE;
}

}  // namespace lucene::codecs::lucene90

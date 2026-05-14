// Translation-unit anchor + writeTerm orchestration for PushPostingsWriterBase.
// Phase 4 Task 4.

#include "PushPostingsWriterBase.hpp"

#include "../BytesRef.hpp"
#include "../DocIdSetIterator.hpp"
#include "../index/FieldInfo.hpp"
#include "../index/IndexOptions.hpp"
#include "../index/NumericDocValues.hpp"
#include "../index/PostingsEnum.hpp"
#include "../index/TermsEnum.hpp"
#include "../util/FixedBitSet.hpp"
#include "BlockTermState.hpp"
#include "NormsProducer.hpp"
#include <memory>

namespace lucene::codecs {

PushPostingsWriterBase::PushPostingsWriterBase() = default;
PushPostingsWriterBase::~PushPostingsWriterBase() = default;

// ---------------------------------------------------------------------------
// setField — non-pure override
// ---------------------------------------------------------------------------

void PushPostingsWriterBase::setField(
    const lucene::index::FieldInfo& fi) {
  fieldInfo_    = &fi;
  indexOptions_ = fi.getIndexOptions();

  using IO = lucene::index::IndexOptions;
  writeFreqs_     = (indexOptions_ >= IO::DOCS_AND_FREQS);
  writePositions_ = (indexOptions_ >= IO::DOCS_AND_FREQS_AND_POSITIONS);
  writeOffsets_   =
      (indexOptions_ >= IO::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS);
  writePayloads_ = fi.hasPayloads();

  if (!writeFreqs_) {
    enumFlags_ = 0;
  } else if (!writePositions_) {
    enumFlags_ = lucene::index::PostingsEnum::FREQS;
  } else if (!writeOffsets_) {
    enumFlags_ = writePayloads_ ? lucene::index::PostingsEnum::PAYLOADS
                                : lucene::index::PostingsEnum::POSITIONS;
  } else {
    enumFlags_ = writePayloads_
                     ? (lucene::index::PostingsEnum::PAYLOADS |
                        lucene::index::PostingsEnum::OFFSETS)
                     : lucene::index::PostingsEnum::OFFSETS;
  }
}

// ---------------------------------------------------------------------------
// writeTerm — final template method
// ---------------------------------------------------------------------------

std::shared_ptr<BlockTermState> PushPostingsWriterBase::writeTerm(
    const lucene::BytesRef& /*term*/,
    lucene::index::TermsEnum& termsEnum,
    lucene::util::FixedBitSet& docsSeen,
    NormsProducer* norms) {
  // Resolve norms for this field (null if norms not present).
  lucene::index::NumericDocValues* normValues = nullptr;
  if (fieldInfo_ != nullptr && fieldInfo_->hasNorms() && norms != nullptr) {
    normValues = norms->getNorms(*fieldInfo_).get();
  }

  startTerm(normValues);

  // Pull a PostingsEnum from the TermsEnum; may reuse postingsEnum_.
  std::unique_ptr<lucene::index::PostingsEnum> ownedEnum =
      termsEnum.postings(postingsEnum_, enumFlags_);
  lucene::index::PostingsEnum* pe = ownedEnum.get();

  int docFreq         = 0;
  int64_t totalTermFreq = 0;

  while (true) {
    int docID = pe->nextDoc();
    if (docID == lucene::DocIdSetIterator::NO_MORE_DOCS) {
      break;
    }
    ++docFreq;
    docsSeen.set(docID);

    int freq;
    if (writeFreqs_) {
      freq          = pe->freq();
      totalTermFreq += freq;
    } else {
      freq = -1;
    }
    startDoc(docID, freq);

    if (writePositions_) {
      for (int i = 0; i < freq; ++i) {
        int pos = pe->nextPosition();
        const lucene::BytesRef* payload =
            writePayloads_ ? pe->getPayload() : nullptr;
        int startOff, endOff;
        if (writeOffsets_) {
          startOff = pe->startOffset();
          endOff   = pe->endOffset();
        } else {
          startOff = -1;
          endOff   = -1;
        }
        addPosition(pos, payload, startOff, endOff);
      }
    }
    finishDoc();
  }

  // Transfer ownership so the raw pointer stays valid across writeTerm calls.
  postingsEnum_ = ownedEnum.release();

  if (docFreq == 0) {
    return nullptr;
  }

  std::shared_ptr<BlockTermState> state = newTermState();
  state->docFreq       = docFreq;
  state->totalTermFreq = writeFreqs_ ? totalTermFreq : int64_t{-1};
  finishTerm(*state);
  return state;
}

}  // namespace lucene::codecs

#include "FreqProxTermsWriterPerField.hpp"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <memory>
#include <utility>

namespace lucene::index {

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

FreqProxTermsWriterPerField::FreqProxTermsWriterPerField(
    std::shared_ptr<FieldInvertState> invertState,
    std::shared_ptr<TermsHash> termsHash,
    FieldInfo& fieldInfo,
    std::shared_ptr<TermsHashPerField> nextPerField)
    : TermsHashPerField(
          // streamCount: 2 streams when positions indexed (doc+freq and prox),
          // otherwise 1 stream (doc+freq only).
          fieldInfo.getIndexOptions() >= IndexOptions::DOCS_AND_FREQS_AND_POSITIONS ? 2 : 1,
          termsHash->intPool(),
          termsHash->bytePool(),
          termsHash->termBytePool(),
          termsHash->bytesUsed(),
          std::move(nextPerField),
          fieldInfo.getName(),
          fieldInfo.getIndexOptions()),
      fieldState_(std::move(invertState)),
      fieldInfo_(fieldInfo) {
  hasFreq    = fieldInfo_.getIndexOptions() >= IndexOptions::DOCS_AND_FREQS;
  hasProx    = fieldInfo_.getIndexOptions() >= IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;
  hasOffsets = fieldInfo_.getIndexOptions() >= IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
}

// ---------------------------------------------------------------------------
// newTerm — first time this term appears anywhere in the segment
// ---------------------------------------------------------------------------

void FreqProxTermsWriterPerField::newTerm(int32_t termID, int32_t docID) {
  FreqProxPostingsArray& postings = *freqProxPostingsArray_;

  postings.lastDocIDs[termID] = docID;

  if (!hasFreq) {
    // DOCS only: no frequency stored.
    assert(postings.termFreqs.empty());
    postings.lastDocCodes[termID] = docID;
    fieldState_->maxTermFrequency = std::max(1, fieldState_->maxTermFrequency);
  } else {
    // Has freq: encode docID as delta<<1 (will be OR'd with 1 when freq==1 on flush).
    postings.lastDocCodes[termID] = docID << 1;
    postings.termFreqs[termID]    = getTermFreq();

    if (hasProx) {
      // Write proxCode = fieldState_.position (first position in this segment
      // for this term; delta from 0).
      writeProx(termID, fieldState_->position);
      if (hasOffsets) {
        // Phase 5 does not have an offset attribute; skip offset writing.
        // If needed: writeOffsets(termID, 0, 0);
      }
    } else {
      assert(!hasOffsets);
    }
    fieldState_->maxTermFrequency =
        std::max(postings.termFreqs[termID], fieldState_->maxTermFrequency);
  }

  fieldState_->uniqueTermCount++;
}

// ---------------------------------------------------------------------------
// addTerm — term seen again (same or new doc)
// ---------------------------------------------------------------------------

void FreqProxTermsWriterPerField::addTerm(int32_t termID, int32_t docID) {
  FreqProxPostingsArray& postings = *freqProxPostingsArray_;
  assert(!hasFreq || postings.termFreqs[termID] > 0);

  if (!hasFreq) {
    // DOCS only mode.
    assert(postings.termFreqs.empty());
    if (docID != postings.lastDocIDs[termID]) {
      assert(docID > postings.lastDocIDs[termID]);
      // New document: flush previous doc code to stream 0.
      writeVInt(0, postings.lastDocCodes[termID]);
      postings.lastDocCodes[termID] = docID - postings.lastDocIDs[termID];
      postings.lastDocIDs[termID]   = docID;
      fieldState_->uniqueTermCount++;
    }
  } else if (docID != postings.lastDocIDs[termID]) {
    // New document for this term.
    assert(docID > postings.lastDocIDs[termID]);

    // Write the previous (doc, freq) pair.
    if (postings.termFreqs[termID] == 1) {
      // Freq==1: encode as lastDocCodes | 1 (single vint).
      writeVInt(0, postings.lastDocCodes[termID] | 1);
    } else {
      writeVInt(0, postings.lastDocCodes[termID]);
      writeVInt(0, postings.termFreqs[termID]);
    }

    // Reset for new document.
    postings.termFreqs[termID]    = getTermFreq();
    fieldState_->maxTermFrequency =
        std::max(postings.termFreqs[termID], fieldState_->maxTermFrequency);
    postings.lastDocCodes[termID] = (docID - postings.lastDocIDs[termID]) << 1;
    postings.lastDocIDs[termID]   = docID;

    if (hasProx) {
      writeProx(termID, fieldState_->position);
      if (hasOffsets) {
        postings.lastOffsets[termID] = 0;
        // writeOffsets(termID, 0, 0);
      }
    } else {
      assert(!hasOffsets);
    }
    fieldState_->uniqueTermCount++;
  } else {
    // Same document: increment frequency.
    postings.termFreqs[termID] = postings.termFreqs[termID] + getTermFreq();
    fieldState_->maxTermFrequency =
        std::max(fieldState_->maxTermFrequency, postings.termFreqs[termID]);
    if (hasProx) {
      writeProx(termID, fieldState_->position - postings.lastPositions[termID]);
      if (hasOffsets) {
        // writeOffsets(termID, ...);
      }
    }
  }
}

// ---------------------------------------------------------------------------
// newPostingsArray — update typed alias after create/grow
// ---------------------------------------------------------------------------

void FreqProxTermsWriterPerField::newPostingsArray() {
  freqProxPostingsArray_ =
      std::static_pointer_cast<FreqProxPostingsArray>(postingsArray_);
}

// ---------------------------------------------------------------------------
// createPostingsArray — factory
// ---------------------------------------------------------------------------

std::shared_ptr<ParallelPostingsArray>
FreqProxTermsWriterPerField::createPostingsArray(int32_t size) {
  return std::make_shared<FreqProxPostingsArray>(size, hasFreq, hasProx, hasOffsets);
}

// ---------------------------------------------------------------------------
// writeProx — write one prox entry to stream 1
// ---------------------------------------------------------------------------

void FreqProxTermsWriterPerField::writeProx(int32_t termID, int32_t proxCode) {
  // No payload support in Phase 5: always write proxCode << 1.
  writeVInt(1, proxCode << 1);
  freqProxPostingsArray_->lastPositions[termID] = fieldState_->position;
}

// ---------------------------------------------------------------------------
// writeOffsets — write offset deltas to stream 1 (unused in Phase 5)
// ---------------------------------------------------------------------------

void FreqProxTermsWriterPerField::writeOffsets(int32_t termID,
                                                int32_t startOffset,
                                                int32_t endOffset) {
  assert(startOffset - freqProxPostingsArray_->lastOffsets[termID] >= 0);
  writeVInt(1, startOffset - freqProxPostingsArray_->lastOffsets[termID]);
  writeVInt(1, endOffset - startOffset);
  freqProxPostingsArray_->lastOffsets[termID] = startOffset;
}

}  // namespace lucene::index

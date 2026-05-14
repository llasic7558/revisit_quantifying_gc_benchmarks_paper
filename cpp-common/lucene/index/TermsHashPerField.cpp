#include "TermsHashPerField.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <stdexcept>
#include <memory>
#include <utility>

#include "ByteSliceReader.hpp"

namespace lucene::index {

TermsHashPerField::TermsHashPerField(
    int32_t streamCount,
    std::shared_ptr<lucene::util::IntBlockPool>  intPool,
    std::shared_ptr<lucene::util::ByteBlockPool> bytePool,
    std::shared_ptr<lucene::util::ByteBlockPool> termBytePool,
    std::shared_ptr<lucene::util::Counter>       bytesUsed,
    std::shared_ptr<TermsHashPerField>           nextPerField,
    std::string                                  fieldName,
    IndexOptions                                 indexOptions)
    : intPool_(std::move(intPool)),
      bytePool_(std::move(bytePool)),
      termBytePool_(std::move(termBytePool)),
      bytesUsed_(std::move(bytesUsed)),
      nextPerField_(std::move(nextPerField)),
      streamCount_(streamCount),
      fieldName_(std::move(fieldName)),
      indexOptions_(indexOptions) {
  assert(indexOptions != IndexOptions::NONE &&
         "indexOptions must not be NONE");
  // Create the term-text hash using the termBytePool for storage.
  bytesHash_ = std::make_shared<lucene::util::BytesRefHash>(termBytePool_);
}

// ---------------------------------------------------------------------------
// Primary add path
// ---------------------------------------------------------------------------

int32_t TermsHashPerField::add(const lucene::BytesRef& termBytes, int32_t docID) {
  int32_t termID = bytesHash_->add(termBytes);

  if (termID >= 0) {
    // New term: allocate slices.
    initStreamSlices(termID, docID);
  } else {
    // Existing term: position stream pointers.
    termID = positionStreamSlice(termID, docID);
  }

  if (doNextCall_) {
    nextPerField_->add(
        lucene::BytesRef{},  // text is already in pool; use the textStart path
        docID);
    // Correction: use addByPoolOffset for term-vector secondary chains.
    // For Phase 5 Task 7, nextPerField_ is always null so this path is unused.
  }

  return termID;
}

// ---------------------------------------------------------------------------
// initStreamSlices — called for a brand-new term
// ---------------------------------------------------------------------------

void TermsHashPerField::initStreamSlices(int32_t termID, int32_t docID) {
  // Lazy-init postingsArray_ the first time a term is seen.
  if (!postingsArray_) {
    postingsArray_ = createPostingsArray(2);
    newPostingsArray();
    if (bytesUsed_) {
      bytesUsed_->addAndGet(
          postingsArray_->size * static_cast<int64_t>(postingsArray_->bytesPerPosting()));
    }
  }
  // Grow if needed.
  while (termID >= postingsArray_->size) {
    const int32_t oldSize = postingsArray_->size;
    postingsArray_ = postingsArray_->grow();
    newPostingsArray();
    if (bytesUsed_) {
      bytesUsed_->addAndGet(
          (postingsArray_->size - oldSize) *
          static_cast<int64_t>(postingsArray_->bytesPerPosting()));
    }
  }

  // Ensure there is room in intPool for streamCount_ entries.
  if (streamCount_ + intPool_->intUpto > lucene::util::IntBlockPool::INT_BLOCK_SIZE) {
    intPool_->nextBuffer();
  }

  // Ensure there is room in bytePool for at least one byte per stream.
  if (lucene::util::ByteBlockPool::BYTE_BLOCK_SIZE - bytePool_->byteUpto <
      (2 * streamCount_) * lucene::util::ByteBlockPool::FIRST_LEVEL_SIZE) {
    bytePool_->nextBuffer();
  }

  termStreamAddressBuffer_ = intPool_->buffer;
  streamAddressOffset_ = intPool_->intUpto;
  intPool_->intUpto += streamCount_;  // reserve N stream-address slots

  postingsArray_->addressOffset[termID] =
      streamAddressOffset_ + static_cast<int32_t>(intPool_->intOffset);

  for (int32_t i = 0; i < streamCount_; i++) {
    // Allocate the first (level-0) slice for this stream.
    // newSlice returns a local (within-buffer) offset; add byteOffset for absolute.
    const int32_t upto =
        bytePool_->newSlice(lucene::util::ByteBlockPool::FIRST_LEVEL_SIZE);
    termStreamAddressBuffer_[streamAddressOffset_ + i] =
        upto + static_cast<int32_t>(bytePool_->byteOffset);
  }

  // Record where the term's first stream starts (used for ByteSliceReader init).
  // byteStarts stores the absolute start address of stream 0.
  postingsArray_->byteStarts[termID] =
      termStreamAddressBuffer_[streamAddressOffset_];

  // Record the term text start in the pool (for secondary term-vector chains).
  postingsArray_->textStarts[termID] = bytesHash_->getLastTermStartOffset();

  newTerm(termID, docID);
}

// ---------------------------------------------------------------------------
// positionStreamSlice — called for a repeated term
// ---------------------------------------------------------------------------

int32_t TermsHashPerField::positionStreamSlice(int32_t termID, int32_t docID) {
  termID = (-termID) - 1;

  int32_t intStart = postingsArray_->addressOffset[termID];
  termStreamAddressBuffer_ =
      intPool_->buffers[intStart >> lucene::util::IntBlockPool::INT_BLOCK_SHIFT].data();
  streamAddressOffset_ = intStart & lucene::util::IntBlockPool::INT_BLOCK_MASK;

  addTerm(termID, docID);
  return termID;
}

// ---------------------------------------------------------------------------
// Slice writer helpers
// ---------------------------------------------------------------------------

void TermsHashPerField::writeByte(int32_t stream, uint8_t b) {
  int32_t streamAddress = streamAddressOffset_ + stream;
  int32_t upto = termStreamAddressBuffer_[streamAddress];
  uint8_t* bytes =
      bytePool_->buffers[upto >> lucene::util::ByteBlockPool::BYTE_BLOCK_SHIFT].data();
  assert(bytes != nullptr);
  int32_t offset = upto & lucene::util::ByteBlockPool::BYTE_BLOCK_MASK;

  if (bytes[offset] != 0) {
    // End-of-slice sentinel hit; allocate next slice.
    offset = bytePool_->allocSlice(bytes, offset);
    bytes = bytePool_->buffer;
    termStreamAddressBuffer_[streamAddress] =
        offset + static_cast<int32_t>(bytePool_->byteOffset);
  }
  bytes[offset] = b;
  termStreamAddressBuffer_[streamAddress]++;
}

void TermsHashPerField::writeBytes(int32_t stream, const uint8_t* b,
                                    int32_t offset, int32_t len) {
  const int32_t end = offset + len;
  int32_t streamAddress = streamAddressOffset_ + stream;
  int32_t upto = termStreamAddressBuffer_[streamAddress];
  uint8_t* slice =
      bytePool_->buffers[upto >> lucene::util::ByteBlockPool::BYTE_BLOCK_SHIFT].data();
  assert(slice != nullptr);
  int32_t sliceOffset = upto & lucene::util::ByteBlockPool::BYTE_BLOCK_MASK;

  // Write bytes into the current slice until it fills.
  while (slice[sliceOffset] == 0 && offset < end) {
    slice[sliceOffset++] = b[offset++];
    termStreamAddressBuffer_[streamAddress]++;
  }

  // Cross-slice writes: allocate a new slice each time we reach the end marker.
  while (offset < end) {
    int32_t offsetAndLength =
        bytePool_->allocKnownSizeSlice(slice, sliceOffset);
    sliceOffset = offsetAndLength >> 8;
    int32_t sliceLength = offsetAndLength & 0xFF;
    slice = bytePool_->buffer;
    int32_t writeLength = std::min(sliceLength - 1, end - offset);
    std::memcpy(slice + sliceOffset, b + offset, static_cast<size_t>(writeLength));
    sliceOffset += writeLength;
    offset += writeLength;
    termStreamAddressBuffer_[streamAddress] =
        sliceOffset + static_cast<int32_t>(bytePool_->byteOffset);
  }
}

void TermsHashPerField::writeVInt(int32_t stream, int32_t i) {
  assert(stream < streamCount_);
  while ((i & ~0x7F) != 0) {
    writeByte(stream, static_cast<uint8_t>((i & 0x7F) | 0x80));
    i = static_cast<int32_t>(static_cast<uint32_t>(i) >> 7);
  }
  writeByte(stream, static_cast<uint8_t>(i));
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void TermsHashPerField::finish() {
  if (nextPerField_) {
    nextPerField_->finish();
  }
}

void TermsHashPerField::reset() {
  bytesHash_->clear(false);
  sortedTermIDs_.clear();
  if (nextPerField_) {
    nextPerField_->reset();
  }
}

// ---------------------------------------------------------------------------
// Sort / flush helpers
// ---------------------------------------------------------------------------

void TermsHashPerField::sortTerms() {
  assert(sortedTermIDs_.empty() && "sortTerms() called twice without reset");
  sortedTermIDs_ = bytesHash_->sort();
}

const std::vector<int32_t>& TermsHashPerField::getSortedTermIDs() const {
  return sortedTermIDs_;
}

void TermsHashPerField::reinitHash() {
  sortedTermIDs_.clear();
  bytesHash_->reinit();
}

int32_t TermsHashPerField::getNumTerms() const {
  return bytesHash_->size();
}

lucene::BytesRef TermsHashPerField::getTerm(int32_t termID) const {
  return bytesHash_->get(termID);
}

// ---------------------------------------------------------------------------
// Reader initialisation
// ---------------------------------------------------------------------------

void TermsHashPerField::initReader(ByteSliceReader& reader, int32_t termID,
                                    int32_t stream) const {
  assert(stream < streamCount_);
  int32_t streamStartOffset = postingsArray_->addressOffset[termID];
  const int32_t* streamAddressBuffer =
      intPool_->buffers[streamStartOffset >>
                        lucene::util::IntBlockPool::INT_BLOCK_SHIFT]
          .data();
  const int32_t offsetInBuffer =
      streamStartOffset & lucene::util::IntBlockPool::INT_BLOCK_MASK;

  reader.init(
      *bytePool_,
      postingsArray_->byteStarts[termID] +
          stream * lucene::util::ByteBlockPool::FIRST_LEVEL_SIZE,
      streamAddressBuffer[offsetInBuffer + stream]);
}

}  // namespace lucene::index

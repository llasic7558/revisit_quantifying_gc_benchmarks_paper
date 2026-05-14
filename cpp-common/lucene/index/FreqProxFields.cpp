// Phase 5 Task 9 — FreqProxFields implementation.
//
// Mirrors org.apache.lucene.index.FreqProxFields (Lucene 9.7.0).
// Provides the Fields → Terms → TermsEnum → PostingsEnum chain over the
// in-RAM buffered FreqProxTermsWriterPerField state.

#include "FreqProxFields.hpp"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <memory>
#include <utility>

#include "ByteSliceReader.hpp"
#include "FreqProxPostingsArray.hpp"
#include "IndexOptions.hpp"

namespace lucene::index {

// =============================================================================
// FreqProxFields
// =============================================================================

FreqProxFields::FreqProxFields(
    std::vector<std::shared_ptr<FreqProxTermsWriterPerField>> fieldList) {
  // NOTE: fields are expected to arrive already sorted by field name
  // (FreqProxTermsWriter::flush() sorts before calling this constructor).
  for (auto& f : fieldList) {
    fields_.emplace(f->getFieldName(), f);
  }
}

std::shared_ptr<Terms> FreqProxFields::terms(const std::string& field) {
  auto it = fields_.find(field);
  if (it == fields_.end()) return nullptr;
  return std::make_shared<FreqProxTerms>(it->second);
}

std::vector<std::string> FreqProxFields::names() const {
  std::vector<std::string> result;
  result.reserve(fields_.size());
  for (const auto& kv : fields_) {
    result.push_back(kv.first);
  }
  return result;
}

// =============================================================================
// FreqProxTerms
// =============================================================================

FreqProxTerms::FreqProxTerms(
    std::shared_ptr<FreqProxTermsWriterPerField> terms)
    : terms_(std::move(terms)) {}

std::shared_ptr<TermsEnum> FreqProxTerms::iterator() {
  auto te = std::make_shared<FreqProxTermsEnum>(terms_);
  te->reset();
  return te;
}

bool FreqProxTerms::hasFreqs() {
  return terms_->getIndexOptions() >= IndexOptions::DOCS_AND_FREQS;
}

bool FreqProxTerms::hasOffsets() {
  return terms_->getIndexOptions() >=
         IndexOptions::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
}

bool FreqProxTerms::hasPositions() {
  return terms_->getIndexOptions() >= IndexOptions::DOCS_AND_FREQS_AND_POSITIONS;
}

bool FreqProxTerms::hasPayloads() {
  // Phase 5 does not support payloads.
  return false;
}

// =============================================================================
// FreqProxTermsEnum
// =============================================================================

FreqProxTermsEnum::FreqProxTermsEnum(
    std::shared_ptr<FreqProxTermsWriterPerField> terms)
    : terms_(terms),
      postingsArray_(terms->freqProxPostingsArray_),
      numTerms_(terms->getNumTerms()),
      ord_(-1) {
  // Sort terms lexicographically so we can iterate in order.
  // sortTerms() is idempotent if already sorted; calling it here ensures
  // the sorted IDs are available even if sortTerms() wasn't called by the
  // writer before handing this enum to a codec.
  terms_->sortTerms();
  sortedTermIDs_ = terms_->getSortedTermIDs();
  assert(!sortedTermIDs_.empty() || numTerms_ == 0);
}

void FreqProxTermsEnum::reset() {
  ord_           = -1;
  scratchValid_  = false;
  cachedStatsForOrd_ = -2;
}

const lucene::BytesRef* FreqProxTermsEnum::next() {
  ord_++;
  if (ord_ >= numTerms_) {
    ord_ = numTerms_;  // one past end
    scratchValid_ = false;
    return nullptr;
  }
  scratch_ = terms_->getTerm(sortedTermIDs_[ord_]);
  scratchValid_ = true;
  cachedStatsForOrd_ = -2;  // invalidate stats cache
  return &scratch_;
}

const lucene::BytesRef* FreqProxTermsEnum::term() const {
  if (!scratchValid_) return nullptr;
  return &scratch_;
}

int64_t FreqProxTermsEnum::ord() const {
  return static_cast<int64_t>(ord_);
}

SeekStatus FreqProxTermsEnum::seekCeil(const lucene::BytesRef& target) {
  // Binary search over sorted term IDs.
  int lo = 0;
  int hi = numTerms_ - 1;
  while (lo <= hi) {
    int mid = static_cast<int>(static_cast<unsigned>(lo + hi) >> 1);
    lucene::BytesRef midTerm = terms_->getTerm(sortedTermIDs_[mid]);
    // Compare lexicographically.
    int cmp = 0;
    int minLen = std::min(midTerm.length, target.length);
    for (int i = 0; i < minLen && cmp == 0; i++) {
      cmp = static_cast<int>(static_cast<uint8_t>(midTerm.bytes[midTerm.offset + i])) -
            static_cast<int>(static_cast<uint8_t>(target.bytes[target.offset + i]));
    }
    if (cmp == 0) cmp = midTerm.length - target.length;

    if (cmp < 0) {
      lo = mid + 1;
    } else if (cmp > 0) {
      hi = mid - 1;
    } else {
      // Exact match.
      ord_         = mid;
      scratch_     = midTerm;
      scratchValid_ = true;
      cachedStatsForOrd_ = -2;
      return SeekStatus::FOUND;
    }
  }

  // Not found; lo is the insertion point.
  ord_ = lo;
  if (ord_ >= numTerms_) {
    scratchValid_ = false;
    return SeekStatus::END;
  }
  scratch_      = terms_->getTerm(sortedTermIDs_[ord_]);
  scratchValid_ = true;
  cachedStatsForOrd_ = -2;
  return SeekStatus::NOT_FOUND;
}

void FreqProxTermsEnum::seekExact(int64_t ordinal) {
  ord_          = static_cast<int32_t>(ordinal);
  scratch_      = terms_->getTerm(sortedTermIDs_[ord_]);
  scratchValid_ = true;
  cachedStatsForOrd_ = -2;
}

void FreqProxTermsEnum::computeStats() {
  if (cachedStatsForOrd_ == ord_) return;  // still valid

  int32_t termID = sortedTermIDs_[ord_];

  // Walk the doc stream to count docFreq and totalTermFreq.
  ByteSliceReader reader;
  terms_->initReader(reader, termID, 0);

  int32_t docFreq      = 0;
  int64_t totalTermFreq = 0;
  bool hasFreq = terms_->hasFreq;

  if (!hasFreq) {
    // DOCS only: each vint is a doc delta; count entries.
    while (!reader.eof()) {
      reader.readVInt();
      docFreq++;
    }
    // Last doc (still pending in postingsArray).
    docFreq++;
    totalTermFreq = docFreq;  // undefined for DOCS, but return docFreq
  } else {
    // Doc stream: vint(code) where code = (delta<<1) | (freq==1 ? 1 : 0)
    // If low bit == 0: followed by a separate vint for freq.
    while (!reader.eof()) {
      int32_t code = reader.readVInt();
      docFreq++;
      if ((code & 1) != 0) {
        totalTermFreq += 1;
      } else {
        totalTermFreq += static_cast<int64_t>(reader.readVInt());
      }
    }
    // Last doc entry is still in postingsArray (not yet flushed to stream).
    docFreq++;
    totalTermFreq += static_cast<int64_t>(postingsArray_->termFreqs[termID]);
  }

  cachedDocFreq_      = docFreq;
  cachedTotalTermFreq_ = totalTermFreq;
  cachedStatsForOrd_  = ord_;
}

int32_t FreqProxTermsEnum::docFreq() {
  computeStats();
  return cachedDocFreq_;
}

int64_t FreqProxTermsEnum::totalTermFreq() {
  computeStats();
  return cachedTotalTermFreq_;
}

std::unique_ptr<PostingsEnum> FreqProxTermsEnum::postings(
    PostingsEnum* reuse, int flags) {
  int32_t termID = sortedTermIDs_[ord_];

  if (PostingsEnum::featureRequested(flags, PostingsEnum::POSITIONS)) {
    if (!terms_->hasProx) {
      throw std::invalid_argument("did not index positions");
    }
    if (!terms_->hasOffsets &&
        PostingsEnum::featureRequested(flags, PostingsEnum::OFFSETS)) {
      throw std::invalid_argument("did not index offsets");
    }

    // Always allocate a fresh FreqProxPostingsEnum (reuse is an optimisation
    // only valid when the caller retains ownership; unique_ptr transfer
    // semantics make in-place reuse unsafe here).
    auto posEnum = std::make_unique<FreqProxPostingsEnum>(terms_, postingsArray_);
    posEnum->reset(termID);
    return posEnum;
  }

  if (!terms_->hasFreq &&
      PostingsEnum::featureRequested(flags, PostingsEnum::FREQS)) {
    throw std::invalid_argument("did not index freq");
  }

  auto docsEnum = std::make_unique<FreqProxDocsEnum>(terms_, postingsArray_);
  docsEnum->reset(termID);
  return docsEnum;
}

// =============================================================================
// FreqProxDocsEnum
// =============================================================================

FreqProxDocsEnum::FreqProxDocsEnum(
    std::shared_ptr<FreqProxTermsWriterPerField> terms,
    std::shared_ptr<FreqProxPostingsArray>        postingsArray)
    : terms_(std::move(terms)),
      postingsArray_(std::move(postingsArray)),
      readTermFreq_(terms_->hasFreq) {}

void FreqProxDocsEnum::reset(int32_t termID) {
  termID_ = termID;
  terms_->initReader(reader_, termID, 0);
  ended_ = false;
  docID_ = -1;
  freq_  = 0;
}

int FreqProxDocsEnum::docID() const { return docID_; }

int FreqProxDocsEnum::freq() const {
  if (!readTermFreq_) {
    throw std::logic_error("freq was not indexed");
  }
  return freq_;
}

int FreqProxDocsEnum::nextPosition() { return -1; }
int FreqProxDocsEnum::startOffset() const { return -1; }
int FreqProxDocsEnum::endOffset() const { return -1; }
const lucene::BytesRef* FreqProxDocsEnum::getPayload() const { return nullptr; }

int FreqProxDocsEnum::nextDoc() {
  if (docID_ == -1) docID_ = 0;

  if (reader_.eof()) {
    if (ended_) {
      return NO_MORE_DOCS;
    } else {
      ended_ = true;
      docID_ = postingsArray_->lastDocIDs[termID_];
      if (readTermFreq_) {
        freq_ = postingsArray_->termFreqs[termID_];
      }
    }
  } else {
    int32_t code = reader_.readVInt();
    if (!readTermFreq_) {
      docID_ += code;
    } else {
      docID_ += code >> 1;
      if ((code & 1) != 0) {
        freq_ = 1;
      } else {
        freq_ = reader_.readVInt();
      }
    }
    assert(docID_ != postingsArray_->lastDocIDs[termID_]);
  }

  return docID_;
}

int FreqProxDocsEnum::advance(int /*target*/) {
  throw std::logic_error("FreqProxDocsEnum::advance() not supported");
}

int64_t FreqProxDocsEnum::cost() const {
  throw std::logic_error("FreqProxDocsEnum::cost() not supported");
}

// =============================================================================
// FreqProxPostingsEnum
// =============================================================================

FreqProxPostingsEnum::FreqProxPostingsEnum(
    std::shared_ptr<FreqProxTermsWriterPerField> terms,
    std::shared_ptr<FreqProxPostingsArray>        postingsArray)
    : terms_(std::move(terms)),
      postingsArray_(std::move(postingsArray)),
      readOffsets_(terms_->hasOffsets) {
  assert(terms_->hasProx);
  assert(terms_->hasFreq);
}

void FreqProxPostingsEnum::reset(int32_t termID) {
  termID_ = termID;
  terms_->initReader(reader_,    termID, 0);
  terms_->initReader(posReader_, termID, 1);
  ended_       = false;
  docID_       = -1;
  freq_        = 0;
  posLeft_     = 0;
  pos_         = 0;
  startOffset_ = 0;
  endOffset_   = 0;
  hasPayload_  = false;
}

int FreqProxPostingsEnum::docID() const { return docID_; }
int FreqProxPostingsEnum::freq() const { return freq_; }

int FreqProxPostingsEnum::nextDoc() {
  if (docID_ == -1) docID_ = 0;

  // Drain any unread positions from the previous doc.
  while (posLeft_ != 0) {
    nextPosition();
  }

  if (reader_.eof()) {
    if (ended_) {
      return NO_MORE_DOCS;
    } else {
      ended_ = true;
      docID_ = postingsArray_->lastDocIDs[termID_];
      freq_  = postingsArray_->termFreqs[termID_];
    }
  } else {
    int32_t code = reader_.readVInt();
    docID_ += code >> 1;
    if ((code & 1) != 0) {
      freq_ = 1;
    } else {
      freq_ = reader_.readVInt();
    }
    assert(docID_ != postingsArray_->lastDocIDs[termID_]);
  }

  posLeft_     = freq_;
  pos_         = 0;
  startOffset_ = 0;
  return docID_;
}

int FreqProxPostingsEnum::advance(int /*target*/) {
  throw std::logic_error("FreqProxPostingsEnum::advance() not supported");
}

int64_t FreqProxPostingsEnum::cost() const {
  throw std::logic_error("FreqProxPostingsEnum::cost() not supported");
}

int FreqProxPostingsEnum::nextPosition() {
  assert(posLeft_ > 0);
  posLeft_--;

  int32_t code = posReader_.readVInt();
  pos_ += code >> 1;

  if ((code & 1) != 0) {
    hasPayload_ = true;
    // Read payload length + bytes.
    int32_t payloadLen = posReader_.readVInt();
    payload_.bytes.resize(static_cast<size_t>(payloadLen));
    payload_.length = payloadLen;
    payload_.offset = 0;
    posReader_.readBytes(payload_.bytes.data(), static_cast<size_t>(payloadLen));
  } else {
    hasPayload_ = false;
  }

  if (readOffsets_) {
    startOffset_ += posReader_.readVInt();
    endOffset_   = startOffset_ + posReader_.readVInt();
  }

  return pos_;
}

int FreqProxPostingsEnum::startOffset() const {
  if (!readOffsets_) {
    throw std::logic_error("offsets were not indexed");
  }
  return startOffset_;
}

int FreqProxPostingsEnum::endOffset() const {
  if (!readOffsets_) {
    throw std::logic_error("offsets were not indexed");
  }
  return endOffset_;
}

const lucene::BytesRef* FreqProxPostingsEnum::getPayload() const {
  return hasPayload_ ? &payload_ : nullptr;
}

}  // namespace lucene::index

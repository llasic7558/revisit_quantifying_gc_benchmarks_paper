#pragma once

// Mirrors Apache Lucene 9.7.0 org.apache.lucene.index.FreqProxFields.
//
// Implements the Fields abstract interface over the in-RAM buffered
// FreqProxTermsWriterPerField state, so postings can be flushed via
// any FieldsConsumer (e.g. Lucene90BlockTreeTermsWriter in Task 14).
//
// Phase 5 Task 9.

#include <cstdint>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "../BytesRef.hpp"
#include "ByteSliceReader.hpp"
#include "Fields.hpp"
#include "FreqProxTermsWriterPerField.hpp"
#include "PostingsEnum.hpp"
#include "Terms.hpp"
#include "TermsEnum.hpp"

namespace lucene::index {

// Forward declarations for inner classes.
class FreqProxTerms;
class FreqProxTermsEnum;
class FreqProxPostingsEnum;
class FreqProxDocsEnum;

// ---------------------------------------------------------------------------
// FreqProxFields — top-level Fields adapter
// ---------------------------------------------------------------------------

class FreqProxFields : public Fields {
 public:
  /**
   * Construct from a list of per-field writers.
   * The list must already be sorted by field name (as guaranteed by
   * FreqProxTermsWriter::flush()).
   */
  explicit FreqProxFields(
      std::vector<std::shared_ptr<FreqProxTermsWriterPerField>> fieldList);

  std::shared_ptr<Terms> terms(const std::string& field) override;

  std::vector<std::string> names() const override;

  int size() const override { return static_cast<int>(fields_.size()); }

 private:
  // Insertion-ordered map keyed on field name.
  std::map<std::string, std::shared_ptr<FreqProxTermsWriterPerField>> fields_;
};

// ---------------------------------------------------------------------------
// FreqProxTerms — Terms implementation for one field
// ---------------------------------------------------------------------------

class FreqProxTerms : public Terms {
 public:
  explicit FreqProxTerms(std::shared_ptr<FreqProxTermsWriterPerField> terms);

  std::shared_ptr<TermsEnum> iterator() override;

  int64_t size() override { return -1; }
  int64_t getSumTotalTermFreq() override { return -1; }
  int64_t getSumDocFreq() override { return -1; }
  int getDocCount() override { return -1; }

  bool hasFreqs() override;
  bool hasOffsets() override;
  bool hasPositions() override;
  bool hasPayloads() override;

 private:
  std::shared_ptr<FreqProxTermsWriterPerField> terms_;
};

// ---------------------------------------------------------------------------
// FreqProxTermsEnum — TermsEnum that iterates in sorted order + returns stats
// ---------------------------------------------------------------------------

class FreqProxTermsEnum : public TermsEnum {
 public:
  explicit FreqProxTermsEnum(std::shared_ptr<FreqProxTermsWriterPerField> terms);

  /** Reset the iterator to before the first term. */
  void reset();

  // ------ Seek ------
  SeekStatus seekCeil(const lucene::BytesRef& target) override;
  void seekExact(int64_t ord) override;

  // ------ Iteration ------
  const lucene::BytesRef* next() override;

  // ------ Current-term accessors ------
  const lucene::BytesRef* term() const override;
  int64_t ord() const override;

  /**
   * docFreq and totalTermFreq require walking the postings.
   * We compute them on demand and cache the result for the current term.
   */
  int32_t docFreq() override;
  int64_t totalTermFreq() override;

  // ------ Postings ------
  std::unique_ptr<PostingsEnum> postings(PostingsEnum* reuse, int flags) override;

 private:
  /** Compute docFreq and totalTermFreq for the current term, caching results. */
  void computeStats();

  std::shared_ptr<FreqProxTermsWriterPerField> terms_;
  const std::shared_ptr<FreqProxPostingsArray> postingsArray_;
  std::vector<int32_t> sortedTermIDs_;
  int32_t numTerms_;
  int32_t ord_;

  // Cached current-term text.
  lucene::BytesRef scratch_;
  bool scratchValid_ = false;

  // Cached stats for the current term (-1 means not yet computed).
  int32_t cachedDocFreq_     = -1;
  int64_t cachedTotalTermFreq_ = -1;
  int32_t cachedStatsForOrd_ = -2;  // ord that cached stats correspond to
};

// ---------------------------------------------------------------------------
// FreqProxDocsEnum — PostingsEnum (docs + freqs only, no positions)
// ---------------------------------------------------------------------------

class FreqProxDocsEnum : public PostingsEnum {
 public:
  FreqProxDocsEnum(std::shared_ptr<FreqProxTermsWriterPerField> terms,
                   std::shared_ptr<FreqProxPostingsArray>        postingsArray);

  /** (Re)initialise for a new term identified by termID. */
  void reset(int32_t termID);

  // DocIdSetIterator
  int docID() const override;
  int nextDoc() override;
  int advance(int target) override;
  int64_t cost() const override;

  // PostingsEnum
  int freq() const override;
  int nextPosition() override;
  int startOffset() const override;
  int endOffset() const override;
  const lucene::BytesRef* getPayload() const override;

 private:
  std::shared_ptr<FreqProxTermsWriterPerField> terms_;
  std::shared_ptr<FreqProxPostingsArray>        postingsArray_;
  ByteSliceReader                               reader_;
  bool                                          readTermFreq_;
  int32_t                                       docID_   = -1;
  int32_t                                       freq_    = 0;
  bool                                          ended_   = false;
  int32_t                                       termID_  = -1;
};

// ---------------------------------------------------------------------------
// FreqProxPostingsEnum — PostingsEnum with positions (and optionally offsets)
// ---------------------------------------------------------------------------

class FreqProxPostingsEnum : public PostingsEnum {
 public:
  FreqProxPostingsEnum(std::shared_ptr<FreqProxTermsWriterPerField> terms,
                       std::shared_ptr<FreqProxPostingsArray>        postingsArray);

  /** (Re)initialise for a new term identified by termID. */
  void reset(int32_t termID);

  // DocIdSetIterator
  int docID() const override;
  int nextDoc() override;
  int advance(int target) override;
  int64_t cost() const override;

  // PostingsEnum
  int freq() const override;
  int nextPosition() override;
  int startOffset() const override;
  int endOffset() const override;
  const lucene::BytesRef* getPayload() const override;

 private:
  std::shared_ptr<FreqProxTermsWriterPerField> terms_;
  std::shared_ptr<FreqProxPostingsArray>        postingsArray_;
  ByteSliceReader                               reader_;    // stream 0: doc+freq
  ByteSliceReader                               posReader_; // stream 1: prox+offsets
  bool                                          readOffsets_;
  int32_t                                       docID_    = -1;
  int32_t                                       freq_     = 0;
  int32_t                                       pos_      = 0;
  int32_t                                       startOffset_ = 0;
  int32_t                                       endOffset_   = 0;
  int32_t                                       posLeft_  = 0;
  int32_t                                       termID_   = -1;
  bool                                          ended_    = false;
  bool                                          hasPayload_ = false;
  lucene::BytesRef                              payload_;
};

}  // namespace lucene::index

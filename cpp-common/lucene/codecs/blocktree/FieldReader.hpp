#pragma once

// Mirrors Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.FieldReader
// (Java source is Lucene90BlockTreeTermsReader.java / FieldReader.java)
//
// BlockTree's per-field Terms view.  Holds the FST index, term metadata, and
// exposes the Terms API surface.  iterator() (SegmentTermsEnum) is deferred to
// Task 18; intersect() (IntersectTermsEnum) to Task 19.
//
// Phase 2 Task 17.

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "../../BytesRef.hpp"
#include "../../index/FieldInfo.hpp"
#include "../../index/IndexOptions.hpp"
#include "../../index/Terms.hpp"
#include "../../store/DataInput.hpp"
#include "../../store/IndexInput.hpp"
#include "../../util/fst/FST.hpp"

namespace lucene::codecs::blocktree {

// Forward declaration — circular reference (FieldReader holds a raw pointer
// back to BlockTreeTermsReader which owns it).
class BlockTreeTermsReader;

/**
 * BlockTree's implementation of Terms for a single field.
 *
 * Java equivalent: org.apache.lucene.codecs.lucene90.blocktree.FieldReader
 * (inner of Lucene90BlockTreeTermsReader, but logically separate file).
 */
class FieldReader : public lucene::index::Terms {
 public:
  /**
   * Construct a FieldReader.
   *
   * @param parent        owning BlockTreeTermsReader (non-owning raw pointer)
   * @param fieldInfo     metadata for this field
   * @param numTerms      number of terms
   * @param rootCode      serialised rootCode BytesRef (encodes rootBlockFP)
   * @param sumTotalTermFreq  total sum of all term frequencies
   * @param sumDocFreq        total sum of per-term doc counts
   * @param docCount          number of documents that have this field
   * @param indexStartFP  file-pointer into .tip where the FST starts
   * @param metaIn        DataInput positioned at the per-field FST metadata in .tmd
   * @param indexIn       IndexInput for .tip (seeked to indexStartFP before reading)
   * @param minTerm       smallest term in this field (may be empty if not stored)
   * @param maxTerm       largest term in this field (may be empty if not stored)
   */
  FieldReader(BlockTreeTermsReader* parent,
              const lucene::index::FieldInfo& fieldInfo,
              int64_t numTerms,
              lucene::BytesRef rootCode,
              int64_t sumTotalTermFreq,
              int64_t sumDocFreq,
              int docCount,
              int64_t indexStartFP,
              lucene::store::DataInput& metaIn,
              lucene::store::IndexInput& indexIn,
              std::optional<lucene::BytesRef> minTerm,
              std::optional<lucene::BytesRef> maxTerm);

  // -------------------------------------------------------------------------
  // Terms API
  // -------------------------------------------------------------------------

  /**
   * Returns a SegmentTermsEnum for this field.
   * TODO(Phase 2 Task 18): implement SegmentTermsEnum.
   */
  std::shared_ptr<lucene::index::TermsEnum> iterator() override;

  /**
   * Intersect with a compiled automaton.
   * TODO(Phase 2 Task 19): implement IntersectTermsEnum.
   */
  // intersect() deferred to Task 19 — not declared here yet.

  int64_t size() override { return numTerms_; }
  int64_t getSumTotalTermFreq() override { return sumTotalTermFreq_; }
  int64_t getSumDocFreq() override { return sumDocFreq_; }
  int getDocCount() override { return docCount_; }

  std::optional<lucene::BytesRef> getMin() override;
  std::optional<lucene::BytesRef> getMax() override;

  bool hasFreqs() override;
  bool hasOffsets() override;
  bool hasPositions() override;
  bool hasPayloads() override;

  std::string toString() const;

  // -------------------------------------------------------------------------
  // Package-visible members (accessed by SegmentTermsEnum etc.)
  // -------------------------------------------------------------------------

  /** Owning reader (non-owning raw pointer — lifetime guaranteed by owner). */
  BlockTreeTermsReader* parent_;

  const lucene::index::FieldInfo& fieldInfo_;

  int64_t numTerms_;
  lucene::BytesRef rootCode_;
  int64_t sumTotalTermFreq_;
  int64_t sumDocFreq_;
  int docCount_;

  /** Root block file-pointer decoded from rootCode. */
  int64_t rootBlockFP_;

  std::optional<lucene::BytesRef> minTerm_;
  std::optional<lucene::BytesRef> maxTerm_;

  /** The FST index for this field (loaded off-heap from .tip). */
  std::shared_ptr<lucene::util::fst::FST> index_;
};

}  // namespace lucene::codecs::blocktree

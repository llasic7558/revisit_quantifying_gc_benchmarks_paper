// Algorithm transliterated from Apache Lucene 9.7.0
//   org.apache.lucene.codecs.lucene90.blocktree.FieldReader
// Original: (c) The Apache Software Foundation. Apache License 2.0.
//
// Phase 2 Task 17.

#include "FieldReader.hpp"

#include <sstream>
#include <stdexcept>
#include <memory>
#include <optional>
#include <utility>

#include "BlockTreeTermsReader.hpp"
#include "SegmentTermsEnum.hpp"
#include "../../store/DataInput.hpp"
#include "../../store/IndexInput.hpp"
#include "../../util/fst/ByteSequenceOutputs.hpp"
#include "../../util/fst/OffHeapFSTStore.hpp"
#include "../../util/fst/Outputs.hpp"

namespace lucene::codecs::blocktree {

FieldReader::FieldReader(BlockTreeTermsReader* parent,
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
                         std::optional<lucene::BytesRef> maxTerm)
    : parent_(parent),
      fieldInfo_(fieldInfo),
      numTerms_(numTerms),
      rootCode_(std::move(rootCode)),
      sumTotalTermFreq_(sumTotalTermFreq),
      sumDocFreq_(sumDocFreq),
      docCount_(docCount),
      minTerm_(std::move(minTerm)),
      maxTerm_(std::move(maxTerm)) {
  // Decode rootBlockFP from rootCode: read as VLong then shift off the
  // OUTPUT_FLAGS_NUM_BITS flag bits (lower 2 bits carry is-floor / has-terms).
  {
    // Temporary DataInput-like read using a cursor over rootCode_.bytes.
    // We replicate ByteArrayDataInput.readVLong() inline:
    const uint8_t* buf = rootCode_.bytes.data() + rootCode_.offset;
    int len = rootCode_.length;
    int64_t v = 0;
    int shift = 0;
    for (int i = 0; i < len && i < 9; ++i) {
      uint8_t b = buf[i];
      v |= (static_cast<int64_t>(b & 0x7F)) << shift;
      shift += 7;
      if ((b & 0x80) == 0) break;
    }
    rootBlockFP_ = static_cast<int64_t>(static_cast<uint64_t>(v) >>
                                         BlockTreeTermsReader::OUTPUT_FLAGS_NUM_BITS);
  }

  // Clone indexIn, seek to indexStartFP, and load the FST off-heap.
  // Java: IndexInput clone = indexIn.clone(); clone.seek(indexStartFP);
  //       index = new FST<>(metaIn, clone, ByteSequenceOutputs.getSingleton(),
  //                         new OffHeapFSTStore());
  auto cloned = indexIn.clone();
  auto* clonedIndexInput = dynamic_cast<lucene::store::IndexInput*>(cloned.get());
  if (clonedIndexInput == nullptr) {
    throw std::logic_error("FieldReader: indexIn.clone() did not return an IndexInput");
  }
  clonedIndexInput->seek(indexStartFP);

  // ByteSequenceOutputs is a singleton — wrap in a non-owning shared_ptr.
  auto outputs = std::shared_ptr<lucene::util::fst::Outputs>(
      &lucene::util::fst::ByteSequenceOutputs::getSingleton(),
      [](lucene::util::fst::Outputs*) { /* no-op deleter for singleton */ });

  index_ = std::make_shared<lucene::util::fst::FST>(
      metaIn,
      *clonedIndexInput,
      std::move(outputs),
      std::make_unique<lucene::util::fst::OffHeapFSTStore>());
}

std::shared_ptr<lucene::index::TermsEnum> FieldReader::iterator() {
  return std::make_shared<SegmentTermsEnum>(this);
}

std::optional<lucene::BytesRef> FieldReader::getMin() {
  return minTerm_;  // nullopt means caller should fall back to super (scan)
}

std::optional<lucene::BytesRef> FieldReader::getMax() {
  return maxTerm_;
}

bool FieldReader::hasFreqs() {
  using IO = lucene::index::IndexOptions;
  return fieldInfo_.getIndexOptions() >= IO::DOCS_AND_FREQS;
}

bool FieldReader::hasOffsets() {
  using IO = lucene::index::IndexOptions;
  return fieldInfo_.getIndexOptions() >= IO::DOCS_AND_FREQS_AND_POSITIONS_AND_OFFSETS;
}

bool FieldReader::hasPositions() {
  using IO = lucene::index::IndexOptions;
  return fieldInfo_.getIndexOptions() >= IO::DOCS_AND_FREQS_AND_POSITIONS;
}

bool FieldReader::hasPayloads() {
  return fieldInfo_.hasPayloads();
}

std::string FieldReader::toString() const {
  std::ostringstream oss;
  oss << "BlockTreeTerms(seg=" << (parent_ ? parent_->segment_ : "?")
      << " terms=" << numTerms_
      << ",postings=" << sumDocFreq_
      << ",positions=" << sumTotalTermFreq_
      << ",docs=" << docCount_
      << ")";
  return oss.str();
}

}  // namespace lucene::codecs::blocktree
